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
