#include <gtest/gtest.h>

#include "parser_test_util.h"

namespace vibe {
namespace {

using test::expectSyntaxError;
using test::parseSource;
using test::tree;

// А-2, G-7. Тип ответа, имя агента и один Assign; при желании запятая внутри скобок.
TEST(ParseAgentExpressions, TypedAskAndSuffix) {
    EXPECT_EQ(tree("T x = ask<list<T>>(Judge, (a, b)).ok;", {0, 1}),
              "Member(ok)\n"
              "  Ask\n"
              "    TypeRef(list)\n"
              "      TypeRef(T)\n"
              "    Name(Judge)\n"
              "    Comma(,)\n"
              "      Name(a)\n"
              "      Name(b)\n");
    EXPECT_NE(parseSource("T x = ask<T>(Unknown, 42);").root, nullptr);  // SYN-6.
    expectSyntaxError("T x = ask<Verdict>(Judge, );", "SYN004", ")");
    expectSyntaxError("T x = ask<void>(Judge, x);", "SYN003", "void");
    expectSyntaxError("T x = ask<T>(m.A, x);", "SYN001", ".");
    expectSyntaxError("T x = ask<T>(A, x, y);", "SYN001", ",");
}

// А-6, G-7. spawn требует имя и скобки и сам по себе не является Postfix.
TEST(ParseAgentExpressions, SpawnAndAwaitBindAtUnaryLevel) {
    EXPECT_EQ(tree("T result = await spawn fix(a, (b,c)) + await jobs[i];", {0, 1}),
              "Binary(+)\n"
              "  Await\n"
              "    Spawn\n"
              "      Name(fix)\n"
              "      Name(a)\n"
              "      Comma(,)\n"
              "        Name(b)\n"
              "        Name(c)\n"
              "  Await\n"
              "    Index\n"
              "      Name(jobs)\n"
              "      Name(i)\n");
    EXPECT_EQ(tree("T f = spawn job();", {0, 1}), "Spawn\n  Name(job)\n");
    EXPECT_NE(parseSource("T x = (spawn job()).field;").root, nullptr);
    expectSyntaxError("T x = spawn fix;", "SYN001", ";");
    expectSyntaxError("T x = spawn obj.fix();", "SYN001", ".");
    expectSyntaxError("T x = spawn job().field;", "SYN001", ".");
    expectSyntaxError("T x = spawn job(a,);", "SYN004", ")");
    expectSyntaxError("T x = await ;", "SYN004", ";");
}

// А-3, LEX-10, SYN-8. Все четыре роли фрагментов, в том числе пустые части.
TEST(ParseAgentExpressions, TextAndSubstitutionsAlternate) {
    EXPECT_EQ(tree("T x = ``;", {0, 1}), "Prompt\n  Text(\"\")\n");
    EXPECT_EQ(tree("T x = `Привет!`;", {0, 1}), "Prompt\n  Text(\"Привет!\")\n");
    EXPECT_EQ(tree("T x = `${a}${b, c}`;", {0, 1}),
              "Prompt\n"
              "  Text(\"\")\n"
              "  Name(a)\n"
              "  Text(\"\")\n"
              "  Comma(,)\n"
              "    Name(b)\n"
              "    Name(c)\n"
              "  Text(\"\")\n");
    const auto result = parseSource("T x = `a ${n} b`;");
    ASSERT_NE(result.root, nullptr);
    const auto& prompt = *result.root->children.at(0)->children.at(1);
    ASSERT_EQ(prompt.children.size(), 3u);
    EXPECT_EQ(prompt.children[0]->token.lexeme, "`a ${");
    EXPECT_EQ(prompt.children[2]->token.lexeme, "} b`");
    EXPECT_EQ(prompt.range.begin, prompt.children.front()->range.begin);
    EXPECT_EQ(prompt.range.end, prompt.children.back()->range.end);
}

// А-3. Обычные фигурные скобки не закрывают подстановку, вложенный Prompt имеет свои границы.
TEST(ParseAgentExpressions, NestedPromptsMapsAndStructures) {
    EXPECT_EQ(tree("T x = `a ${P { x: map { 1: `b ${n}` } }.x} c`;", {0, 1}),
              "Prompt\n"
              "  Text(\"a \")\n"
              "  Member(x)\n"
              "    StructLiteral(P)\n"
              "      FieldValue(x)\n"
              "        MapLiteral\n"
              "          MapEntry\n"
              "            Literal(1)\n"
              "            Prompt\n"
              "              Text(\"b \")\n"
              "              Name(n)\n"
              "              Text(\"\")\n"
              "  Text(\" c\")\n");
}

// А-3, SYN-8. Одна строка на узел даже для многострочного промпта с кавычками.
TEST(ParseAgentExpressions, EscapesOnlyForDisplay) {
    EXPECT_EQ(tree("T x = `\"a\"\r\n\t\\${n}`;", {0, 1}),
              "Prompt\n  Text(\"\\\"a\\\"\\r\\n\\t\\\\${n}\")\n");
}

// А-3, SYN-5, SYN-7. Пустая подстановка — синтаксис, незакрытая — лексика.
TEST(ParseAgentExpressions, RejectsOnlySyntacticallyBrokenSubstitutions) {
    expectSyntaxError("T x = `a ${} b`;", "SYN004", "} b`");
    expectSyntaxError("T x = `${x}${}`;", "SYN004", "}`");
    expectSyntaxError("T x = `${x y}`;", "SYN012", "y");
    const auto result = parseSource("T x = `a ${a");
    ASSERT_EQ(result.root, nullptr);
    ASSERT_EQ(result.diags.all().size(), 1u);
    EXPECT_EQ(result.diags.all().front().code, "LEX010");
    EXPECT_EQ(result.diags.all().front().stage, Stage::Lexer);
}

}  // namespace
}  // namespace vibe
