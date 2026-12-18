#include "parser/ast.h"

#include <ostream>
#include <string>
#include <utility>

#include "parser/text.h"

namespace vibe {

Node::~Node() {
    // Цепочка a+b+c+... растёт без рекурсии при разборе. Освобождаем её тоже
    // без рекурсии по высоте дерева и без выделения памяти в деструкторе.
    while (!children.empty()) {
        auto node = std::move(children.back());
        children.pop_back();
        std::unique_ptr<Node> parent;
        while (node || parent) {
            if (node && !node->children.empty()) {
                // На время спуска кладём ссылку вверх в освободившуюся ячейку.
                auto child = std::move(node->children.back());
                node->children.back() = std::move(parent);
                parent = std::move(node);
                node = std::move(child);
            } else {
                // Удаляется только лист (или nullptr). Восстанавливаем путь к родителю.
                node = std::move(parent);
                if (node) {
                    parent = std::move(node->children.back());
                    node->children.pop_back();
                }
            }
        }
    }
}

std::string_view toString(NodeKind kind) {
    switch (kind) {
        case NodeKind::Program:       return "Program";
        case NodeKind::Import:        return "Import";
        case NodeKind::QualifiedName: return "QualifiedName";
        case NodeKind::FuncDef:       return "FuncDef";
        case NodeKind::Params:        return "Params";
        case NodeKind::Param:         return "Param";
        case NodeKind::StructDef:     return "StructDef";
        case NodeKind::Field:         return "Field";
        case NodeKind::EnumDef:       return "EnumDef";
        case NodeKind::EnumItem:      return "EnumItem";
        case NodeKind::VarDecl:       return "VarDecl";
        case NodeKind::TypeRef:       return "TypeRef";
        case NodeKind::Block:         return "Block";
        case NodeKind::If:            return "If";
        case NodeKind::While:         return "While";
        case NodeKind::DoWhile:       return "DoWhile";
        case NodeKind::For:           return "For";
        case NodeKind::Break:         return "Break";
        case NodeKind::Continue:      return "Continue";
        case NodeKind::Return:        return "Return";
        case NodeKind::Goto:          return "Goto";
        case NodeKind::Label:         return "Label";
        case NodeKind::ExprStmt:      return "ExprStmt";
        case NodeKind::Assign:        return "Assign";
        case NodeKind::Binary:        return "Binary";
        case NodeKind::Unary:         return "Unary";
        case NodeKind::Comma:         return "Comma";
        case NodeKind::Call:          return "Call";
        case NodeKind::Index:         return "Index";
        case NodeKind::Member:        return "Member";
        case NodeKind::Name:          return "Name";
        case NodeKind::Literal:       return "Literal";
        case NodeKind::StructLiteral: return "StructLiteral";
        case NodeKind::FieldValue:    return "FieldValue";
        case NodeKind::MapLiteral:    return "MapLiteral";
        case NodeKind::MapEntry:      return "MapEntry";
        case NodeKind::ModelDef:      return "ModelDef";
        case NodeKind::ModelProperty: return "ModelProperty";
        case NodeKind::AgentDef:      return "AgentDef";
        case NodeKind::AgentProperty: return "AgentProperty";
        case NodeKind::TaskDef:       return "TaskDef";
        case NodeKind::Handler:       return "Handler";
        case NodeKind::Context:       return "Context";
        case NodeKind::Use:           return "Use";
        case NodeKind::Hide:          return "Hide";
        case NodeKind::Attempt:       return "Attempt";
        case NodeKind::Ensure:        return "Ensure";
        case NodeKind::Spawn:         return "Spawn";
        case NodeKind::Await:         return "Await";
        case NodeKind::Ask:           return "Ask";
        case NodeKind::Prompt:        return "Prompt";
        case NodeKind::Text:          return "Text";
    }
    return "?";
}

namespace {

void printLabel(std::ostream& out, const Node& node) {
    out << toString(node.kind);
    if (node.kind == NodeKind::Text) {
        // Границы промпта остаются в token, в дампе видна только текстовая часть.
        const std::string_view part = node.token.lexeme;
        const auto suffix = part.ends_with("${") ? 2u : 1u;
        const auto text = part.size() > suffix ? part.substr(1, part.size() - 1 - suffix) : part;
        out << "(\"" << parser_detail::singleLine(text, true) << "\")";
        return;
    }
    // Ключевые слова вроде if и return уже видны в имени узла.
    if (node.token.lexeme.empty()) return;
    if (node.token.type == TokenType::Keyword && node.kind != NodeKind::TypeRef &&
        node.kind != NodeKind::Literal && node.kind != NodeKind::AgentProperty &&
        node.kind != NodeKind::Name) {
        return;
    }
    out << '(';
    if (node.postfix) out << "postfix ";
    out << parser_detail::singleLine(node.token.lexeme) << ')';
}

}  // namespace

void printAst(std::ostream& out, const Node& root) {
    // Глубина левоассоциативной цепочки может быть больше размера стека вызовов.
    struct Entry {
        const Node* node;
        std::size_t depth;
    };
    std::vector<Entry> pending{{&root, 0}};
    while (!pending.empty()) {
        const auto [node, depth] = pending.back();
        pending.pop_back();
        out << std::string(depth * 2, ' ');
        if (!node) {
            out << "nullptr\n";
            continue;
        }
        printLabel(out, *node);
        out << '\n';
        for (auto it = node->children.rbegin(); it != node->children.rend(); ++it) {
            pending.push_back({it->get(), depth + 1});
        }
    }
}

}  // namespace vibe
