#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "parser_test_util.h"

namespace vibe {
namespace {

using test::expectSyntaxError;
using test::parseSource;
using test::tree;

std::string initializer(std::string_view expression) {
    return tree("T value = " + std::string(expression) + ";", {0, 1});
}

// К-3, G-5, G-7, SYN-3. Оба дерева с доски сравниваются целиком.
TEST(ParseExpressions, LeftAssociativityAndMultiplicationBeforeAddition) {
    EXPECT_EQ(initializer("5 + 3 + 7"),
              "Binary(+)\n"
              "  Binary(+)\n"
              "    Literal(5)\n"
              "    Literal(3)\n"
              "  Literal(7)\n");
    EXPECT_EQ(initializer("5 + 7 * (4 + 3 * 5)"),
              "Binary(+)\n"
              "  Literal(5)\n"
              "  Binary(*)\n"
              "    Literal(7)\n"
              "    Binary(+)\n"
              "      Literal(4)\n"
              "      Binary(*)\n"
              "        Literal(3)\n"
              "        Literal(5)\n");
    EXPECT_EQ(initializer("a-b+c"), "Binary(+)\n  Binary(-)\n    Name(a)\n    Name(b)\n  Name(c)\n");
    EXPECT_EQ(initializer("a/b%c"), "Binary(%)\n  Binary(/)\n    Name(a)\n    Name(b)\n  Name(c)\n");
}

// К-3, К-4, G-5. Логика, равенство, сравнение и арифметика — разные уровни.
TEST(ParseExpressions, LogicalEqualityComparisonAndArithmetic) {
    EXPECT_EQ(initializer("a = b || c && d != e <= f + g * -h"),
              "Assign(=)\n"
              "  Name(a)\n"
              "  Binary(||)\n"
              "    Name(b)\n"
              "    Binary(&&)\n"
              "      Name(c)\n"
              "      Binary(!=)\n"
              "        Name(d)\n"
              "        Binary(<=)\n"
              "          Name(e)\n"
              "          Binary(+)\n"
              "            Name(f)\n"
              "            Binary(*)\n"
              "              Name(g)\n"
              "              Unary(-)\n"
              "                Name(h)\n");
    for (const std::string op : {"||", "&&", "==", "!=", "<", ">", "<=", ">="}) {
        SCOPED_TRACE(op);
        EXPECT_EQ(initializer("a " + op + " b " + op + " c"),
                  "Binary(" + op + ")\n  Binary(" + op + ")\n    Name(a)\n    Name(b)\n  Name(c)\n");
    }
}

// К-4, G-5, SYN-3, SYN-6. Правоассоциативность без проверки записываемости.
TEST(ParseExpressions, AssignmentOnTheRightAndCommaOnTheLeft) {
    EXPECT_EQ(initializer("(a = b = c, d, e = f)"),
              "Comma(,)\n"
              "  Comma(,)\n"
              "    Assign(=)\n"
              "      Name(a)\n"
              "      Assign(=)\n"
              "        Name(b)\n"
              "        Name(c)\n"
              "    Name(d)\n"
              "  Assign(=)\n"
              "    Name(e)\n"
              "    Name(f)\n");
    EXPECT_EQ(initializer("(a + b) = 1"),
              "Assign(=)\n  Binary(+)\n    Name(a)\n    Name(b)\n  Literal(1)\n");
    expectSyntaxError("int a = 1, b = 2;", "SYN001", ",");
}

// LEX-6, К-3, G-7. Префикс разбирается рекурсивно, постфиксный знак возможен один раз.
TEST(ParseExpressions, PrefixAndPostfix) {
    EXPECT_EQ(initializer("a+++b"), "Binary(+)\n  Unary(postfix ++)\n    Name(a)\n  Name(b)\n");
    EXPECT_EQ(initializer("! -- ++x--"),
              "Unary(!)\n  Unary(--)\n    Unary(++)\n      Unary(postfix --)\n        Name(x)\n");
    expectSyntaxError("int x = i++++;", "SYN001", "++");
    expectSyntaxError("int x = i++.x;", "SYN001", ".");
    expectSyntaxError("int x = +n;", "SYN004", "+");
}

// К-2, К-3, К-8, G-7. Суффиксы оборачивают накопленное поддерево слева направо.
TEST(ParseExpressions, SuffixChainsAndInputOutputCalls) {
    EXPECT_EQ(initializer("a.b()(x)[i, j].c"),
              "Member(c)\n"
              "  Index\n"
              "    Call\n"
              "      Call\n"
              "        Member(b)\n"
              "          Name(a)\n"
              "      Name(x)\n"
              "    Comma(,)\n"
              "      Name(i)\n"
              "      Name(j)\n");
    EXPECT_EQ(initializer("values[0]"), "Index\n  Name(values)\n  Literal(0)\n");
    EXPECT_EQ(initializer("counts[\"ready\"]"), "Index\n  Name(counts)\n  Literal(\"ready\")\n");
    for (const std::string name : {"readInt", "readDouble", "readBool", "readChar", "readLine"}) {
        EXPECT_EQ(initializer("print(" + name + "())"),
                  "Call\n  Name(print)\n  Call\n    Name(" + name + ")\n");
    }
    expectSyntaxError("int x = a.;", "SYN002", ";");
    expectSyntaxError("int x = a[1;", "SYN001", ";");
}

// К-3, G-5, G-7. Запятая в списке отделяет Assign, скобки разрешают вложенный Expr.
TEST(ParseExpressions, CallArgumentBoundaries) {
    EXPECT_EQ(initializer("f(a, b)"), "Call\n  Name(f)\n  Name(a)\n  Name(b)\n");
    EXPECT_EQ(initializer("f((a, b))"), "Call\n  Name(f)\n  Comma(,)\n    Name(a)\n    Name(b)\n");
    EXPECT_EQ(initializer("f((a, b), c)"),
              "Call\n  Name(f)\n  Comma(,)\n    Name(a)\n    Name(b)\n  Name(c)\n");
    expectSyntaxError("int x = f(a,);", "SYN004", ")");
    expectSyntaxError("int x = f(,a);", "SYN004", ",");
}

// К-1, К-2, G-4. Вместо отдельного вида токена у true/false сохраняется Keyword.
TEST(ParseExpressions, LiteralKindsAndAggregateEntries) {
    EXPECT_EQ(initializer("P { x: 1.5, y: map { 'a': true, 'b': false } }"),
              "StructLiteral(P)\n"
              "  FieldValue(x)\n"
              "    Literal(1.5)\n"
              "  FieldValue(y)\n"
              "    MapLiteral\n"
              "      MapEntry\n"
              "        Literal('a')\n"
              "        Literal(true)\n"
              "      MapEntry\n"
              "        Literal('b')\n"
              "        Literal(false)\n");
    EXPECT_EQ(initializer("P {}"), "StructLiteral(P)\n");
    EXPECT_EQ(initializer("map {}"), "MapLiteral\n");
    const auto result = parseSource("bool b = true;");
    ASSERT_NE(result.root, nullptr);
    EXPECT_EQ(result.root->children.at(0)->children.at(1)->token.type, TokenType::Keyword);
    expectSyntaxError("P p = P { x: 1, };", "SYN002", "}");
    expectSyntaxError("T m = map { a: 1, };", "SYN004", "}");
    expectSyntaxError("T m = map { a, b };", "SYN001", ",");
    expectSyntaxError("P p = P { 0: a };", "SYN002", "0");
}

// G-7, SYN-5. Первая ошибочная лексема, без попыток разобрать хвост.
TEST(ParseExpressions, RequiresOperandsAndNonemptyIndices) {
    expectSyntaxError("int x = ;", "SYN004", ";");
    expectSyntaxError("int x = 1 + ;", "SYN004", ";");
    expectSyntaxError("T x = a = if : b;", "SYN004", "if");
    expectSyntaxError("T x = [1, 2];", "SYN004", "[");
    expectSyntaxError("T x = [];", "SYN004", "[");
    expectSyntaxError("T x = values[];", "SYN004", "]");
    expectSyntaxError("T x = 1usd;", "SYN004", "1usd");
    expectSyntaxError("T x = (1;", "SYN001", ";");
    expectSyntaxError("T x = 1 =", "SYN004", "");
}

// SYN-1, SYN-3. Скобки входят в диапазон, но не заменяют опорный токен.
TEST(ParseExpressions, PreservesSpansOfGroupsSuffixesAndTokens) {
    const auto result = parseSource("  T x = (a + b).f(1); ");
    ASSERT_NE(result.root, nullptr);
    const auto& decl = *result.root->children.at(0);
    const auto& call = *decl.children.at(1);
    const auto& member = *call.children.at(0);
    const auto& sum = *member.children.at(0);
    EXPECT_EQ(decl.range, (SourceRange{{1, 3, 2}, {1, 22, 21}}));
    EXPECT_EQ(call.range, (SourceRange{{1, 9, 8}, {1, 21, 20}}));
    EXPECT_EQ(member.range, (SourceRange{{1, 9, 8}, {1, 18, 17}}));
    EXPECT_EQ(sum.range, (SourceRange{{1, 9, 8}, {1, 16, 15}}));
    EXPECT_EQ(sum.token.lexeme, "+");
    EXPECT_EQ(sum.token.range, (SourceRange{{1, 12, 11}, {1, 13, 12}}));
}

}  // namespace
}  // namespace vibe
