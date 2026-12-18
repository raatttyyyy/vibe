#include "parser/parser_internal.h"

#include <utility>

namespace vibe::parser_detail {
namespace {

enum class PromptPart { Full, Head, Mid, Tail, Invalid };

PromptPart promptPart(const Token& token) {
    if (token.type != Literal || token.literal != LiteralKind::Prompt) return PromptPart::Invalid;
    const auto& text = token.lexeme;
    if (text.size() < 2) return PromptPart::Invalid;
    if (text.starts_with('`')) {
        if (text.ends_with('`')) return PromptPart::Full;
        if (text.ends_with("${")) return PromptPart::Head;
    } else if (text.starts_with('}')) {
        if (text.ends_with('`')) return PromptPart::Tail;
        if (text.ends_with("${")) return PromptPart::Mid;
    }
    return PromptPart::Invalid;
}

}  // namespace

Tree Parser::parseDefModel() {
    return parseRecord(NodeKind::ModelDef, &Parser::parseModelProperty);
}

Tree Parser::parseModelProperty() {
    auto property = takeIdentifier(NodeKind::ModelProperty);
    if (!property || !expect(Delimiter, ":") || !append(*property, parseAssign())) return nullptr;
    return finishStatement(std::move(property));
}

Tree Parser::parseDefAgent() {
    return parseRecord(NodeKind::AgentDef, &Parser::parseAgentProperty);
}

Tree Parser::parseAgentProperty() {
    if (!at(Keyword, "model") && !at(Keyword, "tools") && !at(Keyword, "budget") &&
        !at(Keyword, "space") && !at(Keyword, "system")) {
        return error("SYN009", "ожидалось свойство 'model', 'tools', 'budget', 'space' или 'system'");
    }
    auto property = takeNode(NodeKind::AgentProperty);
    if (!expect(Delimiter, ":")) return nullptr;
    const auto& key = property->token.lexeme;
    if (key == "model") {
        do {
            if (!append(*property, takeIdentifier(NodeKind::Name))) return nullptr;
        } while (accept(Keyword, "else"));
    } else if (key == "tools") {
        if (!expect(Delimiter, "(")) return nullptr;
        if (!at(Delimiter, ")") && !parseArguments(*property)) return nullptr;
        if (!expect(Delimiter, ")")) return nullptr;
    } else if (key == "budget") {
        do {
            if (peek().type != Literal || peek().literal != LiteralKind::Unit) {
                return error("SYN010", "ожидалось число с единицей бюджета");
            }
            property->children.push_back(takeNode(NodeKind::Literal));
        } while (accept(Operator, ","));
    } else if (key == "space") {
        if (!at(Keyword, "worktree")) return error("SYN001", "ожидалось 'worktree'");
        property->children.push_back(takeNode(NodeKind::Name));
    } else {
        if (peek().type == Literal && peek().literal == LiteralKind::String) {
            property->children.push_back(takeNode(NodeKind::Literal));
        } else if (peek().type == Literal && peek().literal == LiteralKind::Prompt) {
            if (!append(*property, parsePrompt())) return nullptr;
        } else {
            return error("SYN011", "ожидалась строка или промпт");
        }
    }
    return finishStatement(std::move(property));
}

Tree Parser::parseDefTask() {
    return parseCallable(NodeKind::TaskDef);
}

Tree Parser::parseDefHandler() {
    auto node = takeNode(NodeKind::Handler);
    if (!append(*node, parseQualifiedName()) || !append(*node, parseParams()) ||
        !append(*node, parseBlock())) {
        return nullptr;
    }
    return finish(std::move(node));
}

Tree Parser::parseContext() {
    auto node = takeNode(NodeKind::Context);
    if (!append(*node, parseBlock())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseUse() {
    auto node = takeNode(NodeKind::Use);
    if (!append(*node, parseExpr())) return nullptr;
    return finishStatement(std::move(node));
}

Tree Parser::parseHide() {
    auto node = takeNode(NodeKind::Hide);
    if (!append(*node, parseExpr())) return nullptr;
    return finishStatement(std::move(node));
}

Tree Parser::parseAttempt() {
    auto node = takeNode(NodeKind::Attempt);
    if (!append(*node, parseCondition()) || !append(*node, parseBlock())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseEnsure() {
    auto node = takeNode(NodeKind::Ensure);
    if (!append(*node, parseAssign())) return nullptr;
    if (accept(Delimiter, ":")) {
        if (!append(*node, parseAssign())) return nullptr;
    } else {
        node->children.push_back(nullptr);
    }
    return finishStatement(std::move(node));
}

Tree Parser::parseSpawn() {
    auto node = takeNode(NodeKind::Spawn);
    if (!append(*node, takeIdentifier(NodeKind::Name)) || !expect(Delimiter, "(")) return nullptr;
    if (!at(Delimiter, ")") && !parseArguments(*node)) return nullptr;
    if (!expect(Delimiter, ")")) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseAsk() {
    auto node = takeNode(NodeKind::Ask);
    if (!expect(Operator, "<") || !append(*node, parseType()) || !expect(Operator, ">") ||
        !expect(Delimiter, "(") || !append(*node, takeIdentifier(NodeKind::Name)) ||
        !expect(Operator, ",") || !append(*node, parseAssign()) || !expect(Delimiter, ")")) {
        return nullptr;
    }
    return finish(std::move(node));
}

Tree Parser::parsePrompt() {
    auto part = promptPart(peek());
    if (part != PromptPart::Full && part != PromptPart::Head) {
        return error("SYN004", "ожидалось выражение");
    }
    auto prompt = start(NodeKind::Prompt);
    prompt->children.push_back(takeNode(NodeKind::Text));
    while (part == PromptPart::Head || part == PromptPart::Mid) {
        if (!append(*prompt, parseExpr())) return nullptr;
        part = promptPart(peek());
        if (part != PromptPart::Mid && part != PromptPart::Tail) {
            return error("SYN012", "ожидалось продолжение промпта после подстановки");
        }
        prompt->children.push_back(takeNode(NodeKind::Text));
    }
    return finish(std::move(prompt));
}

}  // namespace vibe::parser_detail
