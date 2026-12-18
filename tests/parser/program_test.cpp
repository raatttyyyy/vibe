#include <gtest/gtest.h>

#include <string>

#include "parser_test_util.h"

namespace vibe {
namespace {

using test::expectSyntaxError;
using test::parseSource;
using test::tree;

// SYN-1, SYN-4. Пустая программа разрешена, поиск main относится к семантике.
TEST(ParseProgram, EmptyProgramAtEndOfInput) {
    const auto result = parseSource("// пусто\r\n  ");
    ASSERT_NE(result.root, nullptr);
    EXPECT_FALSE(result.diags.hasErrors());
    EXPECT_EQ(result.root->kind, NodeKind::Program);
    EXPECT_TRUE(result.root->children.empty());
    EXPECT_EQ(result.root->range.begin, result.root->range.end);
    EXPECT_EQ(result.root->range.begin.line, 2u);
    EXPECT_EQ(result.root->range.begin.column, 3u);
    EXPECT_EQ(tree(""), "Program\n");
}

// SYN-4. Проверяется и контракт вручную составленного вектора, без чтения за границей.
TEST(ParseProgram, RequiresExactlyOneFinalEndOfFile) {
    DiagnosticSink lexerDiags;
    const auto valid = tokenize("int a;", lexerDiags);
    ASSERT_EQ(valid.size(), 4u);
    auto missing = valid;
    missing.pop_back();
    auto duplicate = valid;
    duplicate.push_back(valid.back());
    auto trailing = valid;
    trailing.push_back(valid.front());
    for (const auto& tokens : {std::vector<Token>{}, missing, duplicate, trailing}) {
        DiagnosticSink diags;
        EXPECT_EQ(parse(tokens, diags), nullptr);
        ASSERT_EQ(diags.all().size(), 1u);
        EXPECT_EQ(diags.all()[0].code, "SYN006");
        EXPECT_EQ(diags.all()[0].stage, Stage::Parser);
    }
}

// LEX-8, SYN-7, N-5. Лексическая ошибка блокирует даже более раннюю ошибку синтаксиса.
TEST(ParseProgram, NeverAddsSyntaxDiagnosticsForLexicalFailures) {
    for (const auto source : {"if (a > #b)", "3.5.7", "int x = ; #", "/*"}) {
        SCOPED_TRACE(source);
        DiagnosticSink diags;
        const auto tokens = tokenize(source, diags);
        ASSERT_TRUE(diags.hasErrors());
        const auto count = diags.all().size();
        EXPECT_EQ(parse(tokens, diags), nullptr);
        EXPECT_EQ(diags.all().size(), count);
        EXPECT_EQ(diags.all().front().stage, Stage::Lexer);
        DiagnosticSink other;
        EXPECT_EQ(parse(tokens, other), nullptr);
        EXPECT_TRUE(other.all().empty());
    }
}

// SYN-7. Предупреждение не останавливает разбор, ошибка в переданном приёмнике останавливает.
TEST(ParseProgram, HonorsExistingDiagnostics) {
    DiagnosticSink diags;
    const auto tokens = tokenize("int x;", diags);
    diags.report({Severity::Warning, Stage::Lexer, "LEX000", "warning", {}});
    EXPECT_NE(parse(tokens, diags), nullptr);
    diags.report({Severity::Error, Stage::Lexer, "LEX000", "error", {}});
    EXPECT_EQ(parse(tokens, diags), nullptr);
    EXPECT_EQ(diags.all().size(), 2u);
}

// G-3, SYN-2, SYN-8. Импорты допустимы только в начале и сохраняют все компоненты.
TEST(ParseProgram, ImportsPrecedeItems) {
    EXPECT_EQ(tree("import io.fs; import ci; int x;"),
              "Program\n"
              "  Import\n"
              "    QualifiedName\n"
              "      Name(io)\n"
              "      Name(fs)\n"
              "  Import\n"
              "    QualifiedName\n"
              "      Name(ci)\n"
              "  VarDecl(x)\n"
              "    TypeRef(int)\n"
              "    nullptr\n");
    expectSyntaxError("int a; import ci;", "SYN005", "import");
    expectSyntaxError("import io.;", "SYN002", ";");
    expectSyntaxError("import fs", "SYN001", "");
}

// К-1, К-2, SYN-3. Тип void допустим в future, типы карт и списков вкладываются.
TEST(ParseProgram, NestedTypesAndNamedTypes) {
    EXPECT_EQ(tree("map<string, list<future<void>>> pending;"),
              "Program\n"
              "  VarDecl(pending)\n"
              "    TypeRef(map)\n"
              "      TypeRef(string)\n"
              "      TypeRef(list)\n"
              "        TypeRef(future)\n"
              "          TypeRef(void)\n"
              "    nullptr\n");
    EXPECT_NE(parseSource("int a; bool b; char c; double d; string s; T x; list<list<int>> l;").root,
              nullptr);
    expectSyntaxError("void x;", "SYN003", "void");
    expectSyntaxError("list<void> x;", "SYN003", "void");
    expectSyntaxError("map<int> m;", "SYN001", ">");
    expectSyntaxError("list<list<int> x;", "SYN001", "x");
}

// G-3, G-7. Структура может быть пустой, перечисление требует хотя бы один вариант.
TEST(ParseProgram, StructuresAndEnums) {
    EXPECT_EQ(tree("struct P { double x; T y; } enum State { Ready, Done } struct Empty {}"),
              "Program\n"
              "  StructDef(P)\n"
              "    Field(x)\n"
              "      TypeRef(double)\n"
              "    Field(y)\n"
              "      TypeRef(T)\n"
              "  EnumDef(State)\n"
              "    EnumItem(Ready)\n"
              "    EnumItem(Done)\n"
              "  StructDef(Empty)\n");
    expectSyntaxError("struct Point { double x }", "SYN001", "}");
    expectSyntaxError("struct Point { double x;", "SYN001", "");
    expectSyntaxError("enum E {}", "SYN002", "}");
    expectSyntaxError("enum E { A, }", "SYN002", "}");
    expectSyntaxError("struct T { int x = 1; }", "SYN001", "=");
}

// SYN-1, SYN-5, N-6. Строки и столбцы считаются в символах, смещения в байтах UTF-8.
TEST(ParseProgram, KeepsLexerPositionsAndStopsOnFirstError) {
    const auto result = parseSource("int a;\r\n/*я*/ int ; void x;");
    ASSERT_EQ(result.root, nullptr);
    ASSERT_EQ(result.diags.all().size(), 1u);
    const auto& d = result.diags.all()[0];
    EXPECT_EQ(d.range.begin, (SourcePos{2, 11, 19}));
    EXPECT_EQ(d.range.end, (SourcePos{2, 12, 20}));
    EXPECT_EQ(formatDiagnostic("bad.vibe", d),
              "bad.vibe:2:11: ошибка SYN002: ожидался идентификатор, встретилось ';'");
}

// SYN-2. Последовательность элементов программы не расходует стек рекурсии.
TEST(ParseProgram, ManyDeclarationsAreParsedIteratively) {
    std::string source;
    for (int i = 0; i < 5000; ++i) source += "int x;";
    const auto result = parseSource(source);
    ASSERT_NE(result.root, nullptr);
    EXPECT_EQ(result.root->children.size(), 5000u);
}

}  // namespace
}  // namespace vibe
