#include <gtest/gtest.h>

#include "parser_test_util.h"

namespace vibe {
namespace {

using test::expectSyntaxError;
using test::parseSource;
using test::tree;

// А-1, SYN-6. Свойства модели — ID и Assign, проверка имён и обязательности выполняется позднее.
TEST(ParseAgents, ModelProperties) {
    EXPECT_EQ(tree("model fast { id: \"small\"; temp: x = 1; } model empty {}"),
              "Program\n"
              "  ModelDef(fast)\n"
              "    ModelProperty(id)\n"
              "      Literal(\"small\")\n"
              "    ModelProperty(temp)\n"
              "      Assign(=)\n"
              "        Name(x)\n"
              "        Literal(1)\n"
              "  ModelDef(empty)\n");
    expectSyntaxError("model one { model: fast; }", "SYN002", "model");
    expectSyntaxError("model one { id: x, y; }", "SYN001", ",");
    expectSyntaxError("model one { id: ; }", "SYN004", ";");
    expectSyntaxError("model one { id: x }", "SYN001", "}");
}

// А-1, А-7, А-8. Все формы AgentProperty, лексемы бюджетов и порядок резервных моделей.
TEST(ParseAgents, AgentPropertiesInSourceOrder) {
    const auto source = R"vibe(agent A {
        model: fast else strong else other;
        tools: (fs.read("*"), (a, b));
        budget: 0.5usd, 30s, 2ktok, 1min, 10tok;
        space: worktree;
        system: `hello ${name}`;
    })vibe";
    EXPECT_EQ(tree(source, {0}),
              "AgentDef(A)\n"
              "  AgentProperty(model)\n"
              "    Name(fast)\n"
              "    Name(strong)\n"
              "    Name(other)\n"
              "  AgentProperty(tools)\n"
              "    Call\n"
              "      Member(read)\n"
              "        Name(fs)\n"
              "      Literal(\"*\")\n"
              "    Comma(,)\n"
              "      Name(a)\n"
              "      Name(b)\n"
              "  AgentProperty(budget)\n"
              "    Literal(0.5usd)\n"
              "    Literal(30s)\n"
              "    Literal(2ktok)\n"
              "    Literal(1min)\n"
              "    Literal(10tok)\n"
              "  AgentProperty(space)\n"
              "    Name(worktree)\n"
              "  AgentProperty(system)\n"
              "    Prompt\n"
              "      Text(\"hello \")\n"
              "      Name(name)\n"
              "      Text(\"\")\n");
    EXPECT_EQ(tree("agent A { tools: (); system: \"plain\"; }", {0}),
              "AgentDef(A)\n  AgentProperty(tools)\n  AgentProperty(system)\n    Literal(\"plain\")\n");
    const auto result = parseSource(source);
    ASSERT_NE(result.root, nullptr);
    const auto& budget = result.root->children.at(0)->children.at(2);
    ASSERT_EQ(budget->children.size(), 5u);
    for (const auto& unit : budget->children) {
        EXPECT_EQ(unit->token.literal, LiteralKind::Unit);
    }
}

// А-1, А-7, А-8, SYN-5. Ограничения именно грамматики, включая ; после каждого свойства.
TEST(ParseAgents, RejectsMalformedAgentProperties) {
    expectSyntaxError("agent A { other: x; }", "SYN009", "other");
    expectSyntaxError("agent A { model: a else ; }", "SYN002", ";");
    expectSyntaxError("agent A { model: a, b; }", "SYN001", ",");
    expectSyntaxError("agent A { tools: f(); }", "SYN001", "f");
    expectSyntaxError("agent A { tools: (a,); }", "SYN004", ")");
    expectSyntaxError("agent A { budget: 2; }", "SYN010", "2");
    expectSyntaxError("agent A { budget: 1usd,; }", "SYN010", ";");
    expectSyntaxError("agent A { budget: ; }", "SYN010", ";");
    expectSyntaxError("agent A { space: shared; }", "SYN001", "shared");
    expectSyntaxError("agent A { system: prompt; }", "SYN011", "prompt");
    expectSyntaxError("agent A { system: 12; }", "SYN011", "12");
    expectSyntaxError("agent A { system: `abc` }", "SYN001", "}");
}

// А-4, А-5, А-6, А-9. Обычная сигнатура задачи, квалифицированное событие и обязательные блоки.
TEST(ParseAgents, TasksHandlersAndContext) {
    EXPECT_EQ(tree("task void work(T x) { context { use a, b; hide x; } } on ci.run.failed(Event e) {}"),
              "Program\n"
              "  TaskDef(work)\n"
              "    TypeRef(void)\n"
              "    Params\n"
              "      Param(x)\n"
              "        TypeRef(T)\n"
              "    Block\n"
              "      Context\n"
              "        Block\n"
              "          Use\n"
              "            Comma(,)\n"
              "              Name(a)\n"
              "              Name(b)\n"
              "          Hide\n"
              "            Name(x)\n"
              "  Handler\n"
              "    QualifiedName\n"
              "      Name(ci)\n"
              "      Name(run)\n"
              "      Name(failed)\n"
              "    Params\n"
              "      Param(e)\n"
              "        TypeRef(Event)\n"
              "    Block\n");
    expectSyntaxError("task void run() return;", "SYN001", "return");
    expectSyntaxError("on ci.() {}", "SYN002", "(");
    expectSyntaxError("on ping() { context use x; }", "SYN001", "use");
    expectSyntaxError("on ping() { hide ; }", "SYN004", ";");
    expectSyntaxError("on ping() { use x }", "SYN001", "}");
}

// А-5. Attempt читает Expr, Ensure читает Assign, причина занимает вторую позицию.
TEST(ParseAgents, AttemptAndEnsureWithOrWithoutReason) {
    EXPECT_EQ(tree("task T job() { attempt (a, 3) { ensure ok; ensure ready : `Получено ${count} элементов.`; } }",
                   {0, 2, 0}),
              "Attempt\n"
              "  Comma(,)\n"
              "    Name(a)\n"
              "    Literal(3)\n"
              "  Block\n"
              "    Ensure\n"
              "      Name(ok)\n"
              "      nullptr\n"
              "    Ensure\n"
              "      Name(ready)\n"
              "      Prompt\n"
              "        Text(\"Получено \")\n"
              "        Name(count)\n"
              "        Text(\" элементов.\")\n");
    expectSyntaxError("on e() { attempt () {} }", "SYN004", ")");
    expectSyntaxError("on e() { attempt (3) ensure x; }", "SYN001", "ensure");
    expectSyntaxError("on e() { ensure x, y; }", "SYN001", ",");
    expectSyntaxError("on e() { ensure ok : ; }", "SYN004", ";");
    expectSyntaxError("on e() { ensure ok : x, y; }", "SYN001", ",");
}

// А-6, G-7. Два запуска до первого ожидания из §8 грамматики.
TEST(ParseAgents, IndependentTasksExample) {
    const auto source = R"vibe(
        task int count(string key) { return 1; }
        func void main() {
            future<int> first = spawn count("a");
            future<int> second = spawn count("b");
            print(await first + await second);
        }
    )vibe";
    EXPECT_EQ(tree(source, {1, 2, 2}),
              "ExprStmt\n"
              "  Call\n"
              "    Name(print)\n"
              "    Binary(+)\n"
              "      Await\n"
              "        Name(first)\n"
              "      Await\n"
              "        Name(second)\n");
}

// G-7, SYN-6. Это ошибки SEM-7/8: права, повторы лимитов, области видимости и категории имён.
TEST(ParseAgents, AcceptsExamplesReservedForSemanticAnalysis) {
    EXPECT_NE(parseSource("agent A { budget: 1s, 2min; }").root, nullptr);
    EXPECT_NE(parseSource("agent A { model: x; model: x; budget: 0usd; }").root, nullptr);
    EXPECT_NE(parseSource("model m {} agent A {}").root, nullptr);
    EXPECT_NE(parseSource("func void f() { use file; hide x; spawn ordinary_function(); }").root, nullptr);
    EXPECT_NE(parseSource("on unknown() { attempt (0) { ensure 1 : 2; } }").root, nullptr);
}

}  // namespace
}  // namespace vibe
