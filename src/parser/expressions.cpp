#include "parser/parser_internal.h"

#include <algorithm>
#include <utility>

namespace vibe::parser_detail {

// Все левые цепочки разбираются циклом. Правило следующего уровня задаёт приоритет.
Tree Parser::parseLeft(Rule operand, std::initializer_list<std::string_view> ops, NodeKind kind) {
    auto left = (this->*operand)();
    if (!left) return nullptr;
    while (peek().type == Operator &&
           std::find(ops.begin(), ops.end(), peek().lexeme) != ops.end()) {
        auto node = wrap(kind, std::move(left));
        node->token = take();
        if (!append(*node, (this->*operand)())) return nullptr;
        left = finish(std::move(node));
    }
    return left;
}

Tree Parser::parseExpr() {
    return parseLeft(&Parser::parseAssign, {","}, NodeKind::Comma);
}

Tree Parser::parseAssign() {
    const Nesting level(nesting_);
    if (nesting_ > kMaxNesting) return nestingError();
    auto left = parseOr();
    if (!left || !at(Operator, "=")) return left;
    auto node = wrap(NodeKind::Assign, std::move(left));
    node->token = take();
    if (!append(*node, parseAssign())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseOr() {
    return parseLeft(&Parser::parseAnd, {"||"});
}

Tree Parser::parseAnd() {
    return parseLeft(&Parser::parseEquality, {"&&"});
}

Tree Parser::parseEquality() {
    return parseLeft(&Parser::parseCompare, {"==", "!="});
}

Tree Parser::parseCompare() {
    return parseLeft(&Parser::parseAdd, {"<", "<=", ">", ">="});
}

Tree Parser::parseAdd() {
    return parseLeft(&Parser::parseMul, {"+", "-"});
}

Tree Parser::parseMul() {
    return parseLeft(&Parser::parseUnary, {"*", "/", "%"});
}

Tree Parser::parseUnary() {
    if (at(Keyword, "spawn")) return parseSpawn();
    const bool awaiting = at(Keyword, "await");
    if (awaiting || at(Operator, "-") || at(Operator, "!") || at(Operator, "++") || at(Operator, "--")) {
        const Nesting level(nesting_);
        if (nesting_ > kMaxNesting) return nestingError();
        auto node = takeNode(awaiting ? NodeKind::Await : NodeKind::Unary);
        if (!append(*node, parseUnary())) return nullptr;
        return finish(std::move(node));
    }
    return parsePostfix();
}

Tree Parser::parsePostfix() {
    auto base = parsePrimary();
    if (!base) return nullptr;
    while (at(Delimiter, "(") || at(Delimiter, "[") || at(Delimiter, ".")) {
        base = parseSuffix(std::move(base));
        if (!base) return nullptr;
    }
    if (!at(Operator, "++") && !at(Operator, "--")) return base;
    auto node = wrap(NodeKind::Unary, std::move(base));
    node->token = take();
    node->postfix = true;
    return finish(std::move(node));
}

Tree Parser::parseSuffix(Tree base) {
    if (accept(Delimiter, "(")) {
        auto call = wrap(NodeKind::Call, std::move(base));
        if (!at(Delimiter, ")") && !parseArguments(*call)) return nullptr;
        if (!expect(Delimiter, ")")) return nullptr;
        return finish(std::move(call));
    }
    if (accept(Delimiter, "[")) {
        auto index = wrap(NodeKind::Index, std::move(base));
        if (!append(*index, parseExpr()) || !expect(Delimiter, "]")) return nullptr;
        return finish(std::move(index));
    }
    take();  // .
    auto member = wrap(NodeKind::Member, std::move(base));
    if (peek().type != Identifier) return error("SYN002", "ожидалось имя поля");
    member->token = take();
    return finish(std::move(member));
}

bool Parser::parseArguments(Node& parent) {
    do {
        if (!append(parent, parseAssign())) return false;
    } while (accept(Operator, ","));
    return true;
}

Tree Parser::parsePrimary() {
    if (at(Keyword, "ask")) return parseAsk();
    if (peek().type == Literal) {
        switch (peek().literal) {
            case LiteralKind::Int:
            case LiteralKind::Double:
            case LiteralKind::Char:
            case LiteralKind::String:
                return takeNode(NodeKind::Literal);
            case LiteralKind::Prompt:
                return parsePrompt();
            default:
                break;
        }
    }
    if (at(Keyword, "true") || at(Keyword, "false")) return takeNode(NodeKind::Literal);
    if (peek().type == Identifier) {
        auto node = takeNode(NodeKind::Name);
        if (!accept(Delimiter, "{")) return node;
        node->kind = NodeKind::StructLiteral;
        if (!at(Delimiter, "}") && !parseFieldValues(*node)) return nullptr;
        if (!expect(Delimiter, "}")) return nullptr;
        return finish(std::move(node));
    }
    if (at(Delimiter, "(")) {
        const auto begin = take().range.begin;
        auto inner = parseExpr();
        if (!inner || !expect(Delimiter, ")")) return nullptr;
        // Скобки расширяют диапазон выражения, опорная лексема остаётся прежней.
        inner->range.begin = begin;
        return finish(std::move(inner));
    }
    if (at(Keyword, "map")) {
        auto node = takeNode(NodeKind::MapLiteral);
        if (!expect(Delimiter, "{")) return nullptr;
        if (!at(Delimiter, "}") && !parseMapEntries(*node)) return nullptr;
        if (!expect(Delimiter, "}")) return nullptr;
        return finish(std::move(node));
    }
    return error("SYN004", "ожидалось выражение");
}

bool Parser::parseFieldValues(Node& literal) {
    do {
        auto field = takeIdentifier(NodeKind::FieldValue);
        if (!field || !expect(Delimiter, ":") || !append(*field, parseAssign())) return false;
        literal.children.push_back(finish(std::move(field)));
    } while (accept(Operator, ","));
    return true;
}

bool Parser::parseMapEntries(Node& literal) {
    do {
        auto entry = start(NodeKind::MapEntry);
        if (!append(*entry, parseAssign()) || !expect(Delimiter, ":") ||
            !append(*entry, parseAssign())) {
            return false;
        }
        literal.children.push_back(finish(std::move(entry)));
    } while (accept(Operator, ","));
    return true;
}

}  // namespace vibe::parser_detail
