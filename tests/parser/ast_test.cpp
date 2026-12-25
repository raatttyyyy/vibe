#include <gtest/gtest.h>

#include <memory>
#include <sstream>

#include "parser/ast.h"

namespace vibe {
namespace {

// SYN-3, SYN-8. Узлы владеют детьми, не сдвигают пустые позиции и не требуют семантики.
TEST(Ast, PrintsChildrenAndNullSlotsInOrder) {
    Node loop{.kind = NodeKind::For, .token = {TokenType::Keyword, LiteralKind::None, "for", {}}};
    loop.children.push_back(nullptr);
    auto condition = std::make_unique<Node>();
    condition->kind = NodeKind::Literal;
    condition->token = Token{TokenType::Keyword, LiteralKind::None, "true", {}};
    EXPECT_EQ(condition->type, nullptr);
    EXPECT_EQ(condition->symbol, nullptr);
    loop.children.push_back(std::move(condition));
    loop.children.push_back(nullptr);
    auto body = std::make_unique<Node>();
    body->kind = NodeKind::Block;
    loop.children.push_back(std::move(body));

    std::ostringstream out;
    printAst(out, loop);
    EXPECT_EQ(out.str(), "For\n  nullptr\n  Literal(true)\n  nullptr\n  Block\n");
}

// К-3, SYN-8. Один вид Unary, два разных положения операции.
TEST(Ast, PrintsPrefixAndPostfixDifferently) {
    Node op{.kind = NodeKind::Unary, .token = {TokenType::Operator, LiteralKind::None, "++", {}}};
    std::ostringstream out;
    printAst(out, op);
    op.postfix = true;
    printAst(out, op);
    EXPECT_EQ(out.str(), "Unary(++)\nUnary(postfix ++)\n");
}

}  // namespace
}  // namespace vibe
