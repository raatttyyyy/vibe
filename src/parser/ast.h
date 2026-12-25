#pragma once

#include <iosfwd>
#include <memory>
#include <string_view>
#include <vector>

#include "lexer/token.h"

namespace vibe {

struct Type;
struct Symbol;

enum class NodeKind {
    Program, Import, QualifiedName,
    FuncDef, Params, Param, StructDef, Field, EnumDef, EnumItem, VarDecl, TypeRef,
    Block, If, While, DoWhile, For, Break, Continue, Return, Goto, Label, ExprStmt,
    Assign, Binary, Unary, Comma, Call, Index, Member, Name, Literal,
    StructLiteral, FieldValue, MapLiteral, MapEntry,
    ModelDef, ModelProperty, AgentDef, AgentProperty, TaskDef, Handler,
    Context, Use, Hide, Attempt, Ensure, Spawn, Await, Ask, Prompt, Text,
};

// Порядок детей задан в docs/API.md, §5. Пропущенная позиция хранит nullptr.
struct Node {
    ~Node();

    NodeKind kind = NodeKind::Program;
    Token token{};  // Пустая lexeme у узлов без опорной лексемы.
    std::vector<std::unique_ptr<Node>> children{};
    SourceRange range{};
    bool postfix = false;  // Только у Unary для постфиксных ++ и --.
    const Type* type = nullptr;
    const Symbol* symbol = nullptr;
};

std::string_view toString(NodeKind kind);

// Одна строка на узел, два пробела на уровень, включая пустые позиции (SYN-8).
void printAst(std::ostream& out, const Node& root);

}  // namespace vibe
