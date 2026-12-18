#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "parser/parser.h"

namespace vibe::parser_detail {

using Tree = std::unique_ptr<Node>;
using enum TokenType;

// Все обязательные правила возвращают nullptr или false при первой ошибке.
// Необязательные позиции заполняет вызывающее правило по закрывающей лексеме.
class Parser {
public:
    Parser(const std::vector<Token>& tokens, DiagnosticSink& diags);
    Tree parseProgram();

private:
    const std::vector<Token>& tokens_;
    DiagnosticSink& diags_;
    std::size_t pos_ = 0;
    Token missingEnd_{EndOfFile, LiteralKind::None, {}, {}};

    const Token& peek(std::size_t ahead = 0) const;
    const Token& take();
    bool at(TokenType type, std::string_view text) const;
    bool accept(TokenType type, std::string_view text);
    bool expect(TokenType type, std::string_view text);
    Tree error(std::string_view code, std::string expectation);

    Tree start(NodeKind kind) const;
    Tree finish(Tree node) const;
    Tree takeNode(NodeKind kind);
    Tree takeIdentifier(NodeKind kind);
    Tree wrap(NodeKind kind, Tree first) const;
    static bool append(Node& parent, Tree child);

    // Программа, типы и определения (грамматика, §3).
    bool parseProgramItems(Node& program);
    Tree parseImport();
    Tree parseQualifiedName();
    Tree parseDefinition();
    Tree parseDeclaration();
    bool startsType() const;
    Tree parseTypeVoid();
    Tree parseType();
    Tree parseDefStruct();
    Tree parseField();
    Tree parseDefEnum();
    Tree parseVarDecl();
    Tree parseTypedName(NodeKind kind);
};

}  // namespace vibe::parser_detail
