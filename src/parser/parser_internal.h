#pragma once

#include <cstddef>
#include <initializer_list>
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
    // Считаем только рекурсивно вложенные правила, не длину списков и левых цепочек.
    static constexpr std::size_t kMaxNesting = 128;
    std::size_t nesting_ = 0;
    struct Nesting {
        explicit Nesting(std::size_t& level) : depth(level) { ++depth; }
        ~Nesting() { --depth; }
        std::size_t& depth;
    };
    Tree nestingError();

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
    Tree parseDefFunc();
    Tree parseParams();
    Tree parseParam();
    Tree parseDefStruct();
    Tree parseField();
    Tree parseDefEnum();
    Tree parseVarDecl();
    Tree parseTypedName(NodeKind kind);

    // Инструкции (§4).
    Tree parseBlock();
    Tree parseStmt();
    Tree parseLabel();
    Tree parseIf();
    Tree parseWhile();
    Tree parseDoWhile();
    Tree parseFor();
    Tree parseForInit();
    Tree parseCondition();
    Tree parseVariableOrExpression();
    Tree finishStatement(Tree node);

    // Выражения (§5).
    Tree parseExpr();
    Tree parseAssign();
    Tree parseOr();
    Tree parseAnd();
    Tree parseEquality();
    Tree parseCompare();
    Tree parseAdd();
    Tree parseMul();
    Tree parseUnary();
    Tree parsePostfix();
    Tree parseSuffix(Tree base);
    bool parseArguments(Node& parent);
    Tree parsePrimary();
    bool parseFieldValues(Node& literal);
    bool parseMapEntries(Node& literal);

    // Агентные конструкции (§6).
    Tree parseDefModel();
    Tree parseModelProperty();
    Tree parseDefAgent();
    Tree parseAgentProperty();
    Tree parseDefTask();
    Tree parseDefHandler();
    Tree parseContext();
    Tree parseUse();
    Tree parseHide();
    Tree parseAttempt();
    Tree parseEnsure();
    Tree parseSpawn();
    Tree parseAsk();
    Tree parsePrompt();

    using Rule = Tree (Parser::*)();
    Tree parseRecord(NodeKind kind, Rule member);
    Tree parseCallable(NodeKind kind);
    bool parseOptional(Node& parent, Rule rule, std::string_view delimiter);
    Tree parseLeft(Rule operand, std::initializer_list<std::string_view> ops,
                   NodeKind kind = NodeKind::Binary);
};

}  // namespace vibe::parser_detail
