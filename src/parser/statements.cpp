#include "parser/parser_internal.h"

#include <utility>

namespace vibe::parser_detail {

Tree Parser::finishStatement(Tree node) {
    if (!node || !expect(Delimiter, ";")) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseBlock() {
    auto block = start(NodeKind::Block);
    if (!expect(Delimiter, "{")) return nullptr;
    while (!at(Delimiter, "}") && peek().type != EndOfFile) {
        if (!append(*block, parseStmt())) return nullptr;
    }
    if (!expect(Delimiter, "}")) return nullptr;
    return finish(std::move(block));
}

Tree Parser::parseStmt() {
    const Nesting level(nesting_);
    if (nesting_ > kMaxNesting) return nestingError();
    if (at(Delimiter, "{")) return parseBlock();
    if (at(Keyword, "if")) return parseIf();
    if (at(Keyword, "while")) return parseWhile();
    if (at(Keyword, "do")) return parseDoWhile();
    if (at(Keyword, "for")) return parseFor();
    if (at(Keyword, "context")) return parseContext();
    if (at(Keyword, "use")) return parseUse();
    if (at(Keyword, "hide")) return parseHide();
    if (at(Keyword, "attempt")) return parseAttempt();
    if (at(Keyword, "ensure")) return parseEnsure();
    if (at(Keyword, "break")) return finishStatement(takeNode(NodeKind::Break));
    if (at(Keyword, "continue")) return finishStatement(takeNode(NodeKind::Continue));
    if (at(Keyword, "return")) {
        auto node = takeNode(NodeKind::Return);
        if (!parseOptional(*node, &Parser::parseExpr, ";")) return nullptr;
        return finish(std::move(node));
    }
    if (at(Keyword, "goto")) {
        const auto begin = take().range.begin;
        auto node = takeIdentifier(NodeKind::Goto);
        if (!node) return nullptr;
        node->range.begin = begin;
        return finishStatement(std::move(node));
    }
    if (peek().type == Identifier && peek(1).type == Delimiter && peek(1).lexeme == ":") {
        return parseLabel();
    }
    if (peek().type == EndOfFile || at(Delimiter, "}") || at(Delimiter, ";") || at(Keyword, "else")) {
        return error("SYN007", "ожидалась инструкция");
    }

    auto item = parseVariableOrExpression();
    if (!item) return nullptr;
    if (item->kind != NodeKind::VarDecl) item = wrap(NodeKind::ExprStmt, std::move(item));
    return finishStatement(std::move(item));
}

// Только Stmt и ForInit различают ID ID и map < по следующей лексеме (G-4).
Tree Parser::parseVariableOrExpression() {
    if (at(Keyword, "void")) return error("SYN003", "ожидался тип переменной");
    if (peek().type == Identifier) {
        return peek(1).type == Identifier ? parseVarDecl() : parseExpr();
    }
    if (at(Keyword, "map")) {
        const auto& next = peek(1);
        if (next.type == Operator && next.lexeme == "<") return parseVarDecl();
        if (next.type == Delimiter && next.lexeme == "{") return parseExpr();
        take();
        return error("SYN008", "после 'map' ожидалось '<' или '{'");
    }
    return startsType() ? parseVarDecl() : parseExpr();
}

Tree Parser::parseLabel() {
    auto node = takeNode(NodeKind::Label);
    take();  // :
    if (!append(*node, parseStmt())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseCondition() {
    if (!expect(Delimiter, "(")) return nullptr;
    auto condition = parseExpr();
    if (!condition || !expect(Delimiter, ")")) return nullptr;
    return condition;
}

Tree Parser::parseIf() {
    auto node = takeNode(NodeKind::If);
    if (!append(*node, parseCondition()) || !append(*node, parseStmt())) return nullptr;
    // Вложенный parseIf забирает свой else раньше внешнего (G-6).
    if (accept(Keyword, "else")) {
        if (!append(*node, parseStmt())) return nullptr;
    } else {
        node->children.push_back(nullptr);
    }
    return finish(std::move(node));
}

Tree Parser::parseWhile() {
    auto node = takeNode(NodeKind::While);
    if (!append(*node, parseCondition()) || !append(*node, parseStmt())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseDoWhile() {
    auto node = takeNode(NodeKind::DoWhile);
    if (!append(*node, parseStmt()) || !expect(Keyword, "while") ||
        !append(*node, parseCondition())) {
        return nullptr;
    }
    return finishStatement(std::move(node));
}

bool Parser::parseOptional(Node& parent, Rule rule, std::string_view delimiter) {
    if (accept(Delimiter, delimiter)) {
        parent.children.push_back(nullptr);
        return true;
    }
    return append(parent, (this->*rule)()) && expect(Delimiter, delimiter);
}

Tree Parser::parseFor() {
    auto node = takeNode(NodeKind::For);
    if (!expect(Delimiter, "(") ||
        !parseOptional(*node, &Parser::parseForInit, ";") ||
        !parseOptional(*node, &Parser::parseExpr, ";") ||
        !parseOptional(*node, &Parser::parseExpr, ")") ||
        !append(*node, parseStmt())) {
        return nullptr;
    }
    return finish(std::move(node));
}

Tree Parser::parseForInit() {
    return parseVariableOrExpression();
}

}  // namespace vibe::parser_detail
