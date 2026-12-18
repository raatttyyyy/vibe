#pragma once

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <sstream>
#include <string>
#include <string_view>

#include "lexer/lexer.h"
#include "parser/parser.h"

namespace vibe::test {

struct ParseResult {
    std::unique_ptr<Node> root;
    DiagnosticSink diags;
};

inline ParseResult parseSource(std::string_view source) {
    ParseResult result;
    const auto tokens = tokenize(source, result.diags);
    if (!result.diags.hasErrors()) result.root = parse(tokens, result.diags);
    return result;
}

// Сравнение поддерева по индексам детей. Лексемы уже уничтожены к моменту печати.
inline std::string tree(std::string_view source, std::initializer_list<std::size_t> path = {}) {
    const auto result = parseSource(source);
    if (!result.root) {
        return result.diags.all().empty() ? "нет дерева" :
               formatDiagnostic("test.vibe", result.diags.all().front());
    }
    const Node* node = result.root.get();
    for (const auto index : path) {
        if (!node || index >= node->children.size()) return "нет такого потомка";
        node = node->children[index].get();
    }
    if (!node) return "nullptr\n";
    std::ostringstream out;
    printAst(out, *node);
    return out.str();
}

inline void expectSyntaxError(std::string_view source, std::string_view code, std::string_view found) {
    SCOPED_TRACE(source);
    const auto result = parseSource(source);
    EXPECT_EQ(result.root, nullptr);
    ASSERT_EQ(result.diags.all().size(), 1u);
    const auto& d = result.diags.all().front();
    EXPECT_EQ(d.stage, Stage::Parser);
    EXPECT_EQ(d.severity, Severity::Error);
    EXPECT_EQ(d.code, code) << d.message;
    EXPECT_NE(d.message.find("ожидал"), std::string::npos) << d.message;
    EXPECT_NE(d.message.find("встретил"), std::string::npos) << d.message;
    EXPECT_EQ(source.substr(d.range.begin.offset, d.range.end.offset - d.range.begin.offset), found);
    if (found.empty()) EXPECT_EQ(d.range.begin.offset, source.size());
}

}  // namespace vibe::test
