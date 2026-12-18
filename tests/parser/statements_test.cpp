#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "parser_test_util.h"

namespace vibe {
namespace {

using test::expectSyntaxError;
using test::parseSource;
using test::tree;

std::string function(std::string_view body) {
    return "func void main() { " + std::string(body) + " }";
}

std::string statement(std::string_view source) {
    return tree(function(source), {0, 2, 0});
}

// К-7, G-3, G-7. Ключевое слово func обязательно, Params существует даже без параметров.
TEST(ParseStatements, FunctionDefinitions) {
    EXPECT_EQ(tree("func void main() {}"),
              "Program\n  FuncDef(main)\n    TypeRef(void)\n    Params\n    Block\n");
    EXPECT_EQ(tree("func T f(list<T> xs, int n) { return f(xs, n); }", {0}),
              "FuncDef(f)\n"
              "  TypeRef(T)\n"
              "  Params\n"
              "    Param(xs)\n"
              "      TypeRef(list)\n"
              "        TypeRef(T)\n"
              "    Param(n)\n"
              "      TypeRef(int)\n"
              "  Block\n"
              "    Return\n"
              "      Call\n"
              "        Name(f)\n"
              "        Name(xs)\n"
              "        Name(n)\n");
    expectSyntaxError("int f() { return 1; }", "SYN001", "(");
    expectSyntaxError("func void f(int n,) {}", "SYN003", ")");
    expectSyntaxError("func void f(void x) {}", "SYN003", "void");
    expectSyntaxError("func void f(int) {}", "SYN002", ")");
    expectSyntaxError("func void f();", "SYN001", ";");
    expectSyntaxError("func void f() {", "SYN001", "");
}

// К-5, G-7, SYN-3, SYN-8. Эталон с доски, включая ExprStmt и пустую третью позицию.
TEST(ParseStatements, BoardIfWithoutElse) {
    EXPECT_EQ(statement("if (a > b) a = a - b;"),
              "If\n"
              "  Binary(>)\n"
              "    Name(a)\n"
              "    Name(b)\n"
              "  ExprStmt\n"
              "    Assign(=)\n"
              "      Name(a)\n"
              "      Binary(-)\n"
              "        Name(a)\n"
              "        Name(b)\n"
              "  nullptr\n");
}

// К-5, G-6. Правило ближайшего if действует и внутри одиночной инструкции цикла или метки.
TEST(ParseStatements, NearestElseAndBlockBoundary) {
    const auto nested = function("if (a) if (b) x = 1; else x = 2;");
    EXPECT_EQ(tree(nested, {0, 2, 0, 2}), "nullptr\n");
    EXPECT_EQ(tree(nested, {0, 2, 0, 1, 2}), "ExprStmt\n  Assign(=)\n    Name(x)\n    Literal(2)\n");
    const auto blocked = function("if (a) { if (b) x = 1; } else x = 2;");
    EXPECT_EQ(tree(blocked, {0, 2, 0, 1, 0, 2}), "nullptr\n");
    EXPECT_EQ(tree(blocked, {0, 2, 0, 2}), "ExprStmt\n  Assign(=)\n    Name(x)\n    Literal(2)\n");
    const auto loop = function("if (a) while (w) L: if (b) break; else continue;");
    EXPECT_EQ(tree(loop, {0, 2, 0, 2}), "nullptr\n");
    EXPECT_EQ(tree(loop, {0, 2, 0, 1, 1, 0, 2}), "Continue\n");
    expectSyntaxError(function("else return;"), "SYN007", "else");
    expectSyntaxError(function("if (a)"), "SYN007", "}");
    expectSyntaxError(function("if () return;"), "SYN004", ")");
}

// К-6, G-4. Ровно в двух позициях выбор зависит от следующей лексемы.
TEST(ParseStatements, LookaheadDistinguishesNamesLabelsAndMaps) {
    EXPECT_EQ(statement("T x;"), "VarDecl(x)\n  TypeRef(T)\n  nullptr\n");
    EXPECT_EQ(statement("label: x++;"), "Label(label)\n  ExprStmt\n    Unary(postfix ++)\n      Name(x)\n");
    EXPECT_EQ(statement("map<int, int> m;"),
              "VarDecl(m)\n  TypeRef(map)\n    TypeRef(int)\n    TypeRef(int)\n  nullptr\n");
    EXPECT_EQ(statement("map {1: 2};"),
              "ExprStmt\n  MapLiteral\n    MapEntry\n      Literal(1)\n      Literal(2)\n");
    EXPECT_EQ(statement("T {};"), "ExprStmt\n  StructLiteral(T)\n");
    EXPECT_EQ(statement("x < y;"), "ExprStmt\n  Binary(<)\n    Name(x)\n    Name(y)\n");
    expectSyntaxError(function("map ();"), "SYN008", "(");
    expectSyntaxError(function("for (label: x; ; ) {}"), "SYN001", ":");
    expectSyntaxError(function("label:"), "SYN007", "}");
    expectSyntaxError("func void f(){ map", "SYN008", "");
    expectSyntaxError("func void f(){ name", "SYN001", "");
}

// К-6, SYN-3. Все восемь комбинаций пропусков в заголовке for сохраняют четыре позиции.
TEST(ParseStatements, ForSlotsAreStable) {
    for (unsigned mask = 0; mask < 8; ++mask) {
        const auto source = function(std::string("for (") + (mask & 1 ? "i=0" : "") + ";" +
                                     (mask & 2 ? "i<3" : "") + ";" + (mask & 4 ? "i++" : "") + ") {}");
        SCOPED_TRACE(source);
        const auto result = parseSource(source);
        ASSERT_NE(result.root, nullptr);
        const auto& loop = *result.root->children.at(0)->children.at(2)->children.at(0);
        ASSERT_EQ(loop.kind, NodeKind::For);
        ASSERT_EQ(loop.children.size(), 4u);
        for (unsigned i = 0; i < 3; ++i) {
            EXPECT_EQ(loop.children[i] != nullptr, (mask & (1u << i)) != 0u);
        }
        EXPECT_EQ(loop.children[3]->kind, NodeKind::Block);
    }
    EXPECT_EQ(statement("for (;; ) break;"), "For\n  nullptr\n  nullptr\n  nullptr\n  Break\n");
}

// К-6, G-7. В ForInit допускаются объявления и выражения, в том числе запятая.
TEST(ParseStatements, ForInitializersAndDelimiters) {
    for (const auto init : {"T x", "map<int, T> m", "map {}", "i=0, j=0", "T {x: 1}", "int i=0"}) {
        const auto source = function(std::string("for (") + init + "; ok; i++, j--) continue;");
        EXPECT_NE(parseSource(source).root, nullptr) << source;
    }
    EXPECT_EQ(tree(function("for (T x; ; ) {}"), {0, 2, 0, 0}),
              "VarDecl(x)\n  TypeRef(T)\n  nullptr\n");
    expectSyntaxError(function("for (i=0 i<3; i++) {}"), "SYN001", "i");
    expectSyntaxError(function("for (;;;) {}"), "SYN004", ";");
    expectSyntaxError(function("for (map (; ; ) {}"), "SYN008", "(");
}

// К-6, К-7, SYN-6. Циклы, переходы и пустой return, без проверки областей видимости.
TEST(ParseStatements, LoopsJumpsAndReturns) {
    EXPECT_EQ(statement("while (ok) { continue; break; }"),
              "While\n  Name(ok)\n  Block\n    Continue\n    Break\n");
    EXPECT_EQ(statement("do x++; while (ok);"),
              "DoWhile\n  ExprStmt\n    Unary(postfix ++)\n      Name(x)\n  Name(ok)\n");
    EXPECT_EQ(statement("start: goto unknown;"), "Label(start)\n  Goto(unknown)\n");
    EXPECT_EQ(statement("return;"), "Return\n  nullptr\n");
    EXPECT_EQ(statement("return a, b;"), "Return\n  Comma(,)\n    Name(a)\n    Name(b)\n");
    expectSyntaxError(function("do x++; while (ok)"), "SYN001", "}");
    expectSyntaxError(function("while (a) ;"), "SYN007", ";");
    expectSyntaxError(function("goto ;"), "SYN002", ";");
    expectSyntaxError(function("continue 1;"), "SYN001", "1");
}

// G-7, SYN-5, SYN-6. Ошибки этапа SEM остаются допустимыми на этапе SYN.
TEST(ParseStatements, DoesNotCheckTypesOrNames) {
    EXPECT_NE(parseSource(function("(a + b) = 1; if (42) return; break; goto unknown;")).root, nullptr);
    EXPECT_NE(parseSource(function("int x; int x; a < b < c; continue;")).root, nullptr);
    expectSyntaxError(function("a = if : b;"), "SYN004", "if");
    expectSyntaxError(function("int x = ;"), "SYN004", ";");
    expectSyntaxError(function("void x;"), "SYN003", "void");
    expectSyntaxError(function("f(a,);"), "SYN004", ")");
}

// SYN-2. Длина простого блока не определяет глубину рекурсивных вызовов.
TEST(ParseStatements, LargeBlock) {
    std::string source;
    for (int i = 0; i < 4000; ++i) source += "x++;";
    const auto result = parseSource(function(source));
    ASSERT_NE(result.root, nullptr);
    EXPECT_EQ(result.root->children.at(0)->children.at(2)->children.size(), 4000u);
}

}  // namespace
}  // namespace vibe
