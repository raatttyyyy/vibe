#include <gtest/gtest.h>

#include <string>

#include "parser_test_util.h"

namespace vibe {
namespace {

// SYN-2, SYN-3. Левая цепочка растёт без рекурсии как при построении, так и при освобождении.
TEST(ParseDepth, LongChainsAndDiscardedSubtrees) {
    std::string source = "int x = a";
    for (int i = 0; i < 10000; ++i) source += "+b";
    const auto result = test::parseSource(source + ";");
    ASSERT_NE(result.root, nullptr);
    const Node* node = result.root->children.at(0)->children.at(1).get();
    int count = 0;
    while (node->kind == NodeKind::Binary) {
        ++count;
        node = node->children.at(0).get();
    }
    EXPECT_EQ(count, 10000);
    EXPECT_EQ(node->token.lexeme, "a");
    test::expectSyntaxError(source + "+;", "SYN004", ";");

    source = "T x = f";
    for (int i = 0; i < 5000; ++i) source += "().field";
    EXPECT_NE(test::parseSource(source + ";").root, nullptr);
}

// SYN-5. Ограничение ресурса действует на вложенность, не на количество соседних узлов.
TEST(ParseDepth, RecursiveInputsStopWithOnePositionedDiagnostic) {
    std::string assignments;
    std::string types;
    for (int i = 0; i < 500; ++i) {
        assignments += "x=";
        types += "list<";
    }
    test::expectSyntaxError("int a=" + std::string(500, '(') + "x" + std::string(500, ')') + ";",
                            "SYN013", "(");
    test::expectSyntaxError("int a=" + std::string(500, '!') + "x;", "SYN013", "!");
    test::expectSyntaxError("int a=" + assignments + "x;", "SYN013", "x");
    test::expectSyntaxError(types + "int" + std::string(500, '>') + " a;", "SYN013", "list");
    test::expectSyntaxError("func void f()" + std::string(500, '{') + std::string(500, '}'),
                            "SYN013", "{");
    EXPECT_NE(test::parseSource("int x=" + std::string(64, '(') + "1" + std::string(64, ')') + ";").root,
              nullptr);
}

}  // namespace
}  // namespace vibe
