// vibe-parse [--json] <файл.vibe> — дерево в stdout, диагностика в stderr.
// Коды возврата совпадают с vibe-lex: 0 — успех, 1 — ошибка в программе, 2 — вызов или файл.

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "common/diagnostics.h"
#include "lexer/lexer.h"
#include "parser/parser.h"

namespace {

void writeString(std::ostream& out, std::string_view text) {
    static constexpr char hex[] = "0123456789ABCDEF";
    out << '"';
    for (char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out << '\\' << c;
        } else if (byte < 0x20) {
            out << "\\u00" << hex[byte >> 4] << hex[byte & 0xF];
        } else {
            out << c;
        }
    }
    out << '"';
}

void writePosition(std::ostream& out, const vibe::SourcePos& pos) {
    out << "{\"line\":" << pos.line << ",\"column\":" << pos.column
        << ",\"offset\":" << pos.offset << '}';
}

void writeRange(std::ostream& out, const vibe::SourceRange& range) {
    out << "{\"begin\":";
    writePosition(out, range.begin);
    out << ",\"end\":";
    writePosition(out, range.end);
    out << '}';
}

void writeToken(std::ostream& out, const vibe::Token& token) {
    if (token.lexeme.empty()) {
        out << "null";
        return;
    }
    out << "{\"type\":\"" << vibe::toString(token.type)
        << "\",\"literal\":\"" << vibe::toString(token.literal) << "\",\"lexeme\":";
    writeString(out, token.lexeme);
    out << ",\"range\":";
    writeRange(out, token.range);
    out << '}';
}

void beginNode(std::ostream& out, const vibe::Node& node) {
    out << "{\"kind\":\"" << vibe::toString(node.kind) << "\",\"token\":";
    writeToken(out, node.token);
    out << ",\"range\":";
    writeRange(out, node.range);
    out << ",\"postfix\":" << (node.postfix ? "true" : "false");
    // У результата синтаксического анализа оба семантических поля пусты.
    out << ",\"type\":null,\"symbol\":null,\"children\":[";
}

// Итеративный обход сохраняет все позиции детей, включая отсутствующие.
void printJson(std::ostream& out, const vibe::Node& root) {
    struct Frame {
        const vibe::Node* node;
        std::size_t next;
    };
    beginNode(out, root);
    std::vector<Frame> stack{{&root, 0}};
    while (!stack.empty()) {
        auto& frame = stack.back();
        const auto& children = frame.node->children;
        if (frame.next == children.size()) {
            out << "]}";
            stack.pop_back();
            continue;
        }
        if (frame.next != 0) out << ',';
        const auto* child = children[frame.next++].get();
        if (!child) {
            out << "null";
        } else {
            beginNode(out, *child);
            stack.push_back({child, 0});
        }
    }
    out << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    const bool json = argc > 1 && std::string_view(argv[1]) == "--json";
    if (argc != (json ? 3 : 2)) {
        std::cerr << "использование: vibe-parse [--json] <файл.vibe>\n";
        return 2;
    }
    const std::string path = argv[argc - 1];
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "vibe-parse: не удалось открыть файл '" << path << "'\n";
        return 2;
    }
    const std::string source{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    vibe::DiagnosticSink diags;
    const auto tokens = vibe::tokenize(source, diags);
    if (!diags.hasErrors()) {
        const auto program = vibe::parse(tokens, diags);
        if (program) {
            if (json) printJson(std::cout, *program);
            else vibe::printAst(std::cout, *program);
        }
    }
    for (const auto& diagnostic : diags.all()) {
        std::cerr << vibe::formatDiagnostic(path, diagnostic) << '\n';
    }
    return diags.hasErrors() ? 1 : 0;
}
