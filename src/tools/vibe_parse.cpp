// vibe-parse <файл.vibe> — дерево в stdout, диагностика в stderr.
// Коды возврата совпадают с vibe-lex: 0 — успех, 1 — ошибка в программе, 2 — вызов или файл.

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "common/diagnostics.h"
#include "lexer/lexer.h"
#include "parser/parser.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "использование: vibe-parse <файл.vibe>\n";
        return 2;
    }
    const std::string path = argv[1];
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
        if (program) vibe::printAst(std::cout, *program);
    }
    for (const auto& diagnostic : diags.all()) {
        std::cerr << vibe::formatDiagnostic(path, diagnostic) << '\n';
    }
    return diags.hasErrors() ? 1 : 0;
}
