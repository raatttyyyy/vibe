#include "parser/parser_internal.h"

#include <algorithm>
#include <utility>

#include "parser/text.h"

namespace vibe {

std::unique_ptr<Node> parse(const std::vector<Token>& tokens, DiagnosticSink& diags) {
    // Не выдаём вторичную SYN-ошибку для потока с ошибками лексера (SYN-7).
    if (diags.hasErrors() || std::any_of(tokens.begin(), tokens.end(), [](const Token& token) {
            return token.type == TokenType::Unknown;
        })) {
        return nullptr;
    }
    return parser_detail::Parser(tokens, diags).parseProgram();
}

namespace parser_detail {

Parser::Parser(const std::vector<Token>& tokens, DiagnosticSink& diags)
    : tokens_(tokens), diags_(diags) {
    if (!tokens.empty()) {
        const auto end = tokens.back().range.end;
        missingEnd_.range = {end, end};
    }
}

const Token& Parser::peek(std::size_t ahead) const {
    // Защита и для вручную составленного вектора без обязательного EOF.
    return ahead < tokens_.size() - pos_ ? tokens_[pos_ + ahead] : missingEnd_;
}

const Token& Parser::take() {
    return tokens_[pos_++];
}

bool Parser::at(TokenType type, std::string_view text) const {
    return peek().type == type && peek().lexeme == text;
}

bool Parser::accept(TokenType type, std::string_view text) {
    if (!at(type, text)) return false;
    take();
    return true;
}

bool Parser::expect(TokenType type, std::string_view text) {
    if (accept(type, text)) return true;
    error("SYN001", "ожидалось '" + std::string(text) + "'");
    return false;
}

Tree Parser::error(std::string_view code, std::string expectation) {
    if (pos_ == tokens_.size()) {
        expectation += ", встретился конец потока без EOF";
    } else if (peek().type == EndOfFile) {
        expectation += ", встретился конец файла";
    } else {
        expectation += ", встретилось '" + singleLine(peek().lexeme) + "'";
    }
    diags_.report(Diagnostic{
        .severity = Severity::Error,
        .stage = Stage::Parser,
        .code = std::string(code),
        .message = std::move(expectation),
        .range = peek().range,
    });
    return nullptr;
}

Tree Parser::nestingError() {
    return error("SYN013", "превышен предел рекурсивного разбора, ожидалось не более " +
                               std::to_string(kMaxNesting) + " уровней вложенности");
}

Tree Parser::start(NodeKind kind) const {
    auto node = std::make_unique<Node>();
    node->kind = kind;
    node->range.begin = peek().range.begin;
    return node;
}

Tree Parser::finish(Tree node) const {
    node->range.end = tokens_[pos_ - 1].range.end;
    return node;
}

Tree Parser::takeNode(NodeKind kind) {
    auto node = start(kind);
    node->token = take();
    node->range.end = node->token.range.end;
    return node;
}

Tree Parser::takeIdentifier(NodeKind kind) {
    if (peek().type != Identifier) return error("SYN002", "ожидался идентификатор");
    return takeNode(kind);
}

Tree Parser::wrap(NodeKind kind, Tree first) const {
    auto node = start(kind);
    node->range.begin = first->range.begin;
    node->children.push_back(std::move(first));
    return node;
}

bool Parser::append(Node& parent, Tree child) {
    if (!child) return false;
    parent.children.push_back(std::move(child));
    return true;
}

Tree Parser::parseProgram() {
    auto program = start(NodeKind::Program);
    while (at(Keyword, "import")) {
        if (!append(*program, parseImport())) return nullptr;
    }
    if (!parseProgramItems(*program)) return nullptr;
    return finish(std::move(program));
}

bool Parser::parseProgramItems(Node& program) {
    while (peek().type != EndOfFile) {
        if (!append(program, startsType() ? parseDeclaration() : parseDefinition())) return false;
    }
    // Альтернатива EOF одновременно завершает начальное правило (SYN-4).
    if (pos_ == tokens_.size()) {
        error("SYN006", "ожидалась лексема EOF");
        return false;
    }
    take();
    if (pos_ != tokens_.size()) {
        error("SYN006", "ожидался конец потока после EOF");
        return false;
    }
    return true;
}

Tree Parser::parseImport() {
    auto node = takeNode(NodeKind::Import);
    if (!append(*node, parseQualifiedName()) || !expect(Delimiter, ";")) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseQualifiedName() {
    auto name = start(NodeKind::QualifiedName);
    do {
        if (!append(*name, takeIdentifier(NodeKind::Name))) return nullptr;
    } while (accept(Delimiter, "."));
    return finish(std::move(name));
}

Tree Parser::parseDefinition() {
    if (at(Keyword, "func")) return parseDefFunc();
    if (at(Keyword, "struct")) return parseDefStruct();
    if (at(Keyword, "enum")) return parseDefEnum();
    if (at(Keyword, "model")) return parseDefModel();
    if (at(Keyword, "agent")) return parseDefAgent();
    if (at(Keyword, "task")) return parseDefTask();
    if (at(Keyword, "on")) return parseDefHandler();
    if (at(Keyword, "void")) return error("SYN003", "ожидался тип переменной");
    return error("SYN005", "ожидалось определение или объявление");
}

Tree Parser::parseDeclaration() {
    return finishStatement(parseVarDecl());
}

bool Parser::startsType() const {
    if (peek().type == Identifier) return true;
    if (peek().type != Keyword) return false;
    const auto& text = peek().lexeme;
    return text == "int" || text == "double" || text == "bool" || text == "char" ||
           text == "string" || text == "list" || text == "map" || text == "future";
}

Tree Parser::parseTypeVoid() {
    if (at(Keyword, "void")) return takeNode(NodeKind::TypeRef);
    return parseType();
}

Tree Parser::parseType() {
    const Nesting level(nesting_);
    if (nesting_ > kMaxNesting) return nestingError();
    if (!startsType()) return error("SYN003", "ожидался тип");
    const bool list = at(Keyword, "list");
    const bool map = at(Keyword, "map");
    const bool future = at(Keyword, "future");
    auto type = takeNode(NodeKind::TypeRef);
    if (!list && !map && !future) return type;

    if (!expect(Operator, "<") || !append(*type, future ? parseTypeVoid() : parseType())) {
        return nullptr;
    }
    if (map && (!expect(Operator, ",") || !append(*type, parseType()))) return nullptr;
    if (!expect(Operator, ">")) return nullptr;
    return finish(std::move(type));
}

Tree Parser::parseDefFunc() {
    return parseCallable(NodeKind::FuncDef);
}

Tree Parser::parseCallable(NodeKind kind) {
    auto node = start(kind);
    take();  // func или task
    if (!append(*node, parseTypeVoid())) return nullptr;
    if (peek().type != Identifier) return error("SYN002", "ожидался идентификатор");
    node->token = take();
    if (!append(*node, parseParams()) || !append(*node, parseBlock())) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseParams() {
    auto params = start(NodeKind::Params);
    if (!expect(Delimiter, "(")) return nullptr;
    if (!at(Delimiter, ")")) {
        do {
            if (!append(*params, parseParam())) return nullptr;
        } while (accept(Operator, ","));
    }
    if (!expect(Delimiter, ")")) return nullptr;
    return finish(std::move(params));
}

Tree Parser::parseParam() {
    return parseTypedName(NodeKind::Param);
}

Tree Parser::parseDefStruct() {
    return parseRecord(NodeKind::StructDef, &Parser::parseField);
}

Tree Parser::parseRecord(NodeKind kind, Rule member) {
    auto node = start(kind);
    take();  // struct, model или agent
    if (peek().type != Identifier) return error("SYN002", "ожидался идентификатор");
    node->token = take();
    if (!expect(Delimiter, "{")) return nullptr;
    while (!at(Delimiter, "}") && peek().type != EndOfFile) {
        if (!append(*node, (this->*member)())) return nullptr;
    }
    if (!expect(Delimiter, "}")) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseField() {
    return finishStatement(parseTypedName(NodeKind::Field));
}

Tree Parser::parseDefEnum() {
    auto node = start(NodeKind::EnumDef);
    take();  // enum
    if (peek().type != Identifier) return error("SYN002", "ожидалось имя перечисления");
    node->token = take();
    if (!expect(Delimiter, "{")) return nullptr;
    do {
        if (!append(*node, takeIdentifier(NodeKind::EnumItem))) return nullptr;
    } while (accept(Operator, ","));
    if (!expect(Delimiter, "}")) return nullptr;
    return finish(std::move(node));
}

Tree Parser::parseTypedName(NodeKind kind) {
    auto node = start(kind);
    if (!append(*node, parseType())) return nullptr;
    if (peek().type != Identifier) return error("SYN002", "ожидался идентификатор");
    node->token = take();
    return finish(std::move(node));
}

Tree Parser::parseVarDecl() {
    auto node = parseTypedName(NodeKind::VarDecl);
    if (!node) return nullptr;
    if (accept(Operator, "=")) {
        if (!append(*node, parseAssign())) return nullptr;
    } else {
        node->children.push_back(nullptr);
    }
    return finish(std::move(node));
}

}  // namespace parser_detail
}  // namespace vibe
