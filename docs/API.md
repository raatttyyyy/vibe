# Vibe: интерфейсы между модулями

Документ описывает, чем модули транслятора обмениваются друг с другом: лексемы, дерево разбора, результат семантического анализа, сообщения об ошибках. Требования, которые эти интерфейсы обслуживают, — в [SPEC.md](SPEC.md).

**Статус.** Контракт лексера, парсера и дерева соответствует коду. Интерфейсы семантики, генерации и исполнения остаются проектом.

## 1. Конвейер

```
текст ──► лексер ──► лексемы ──► парсер ──► дерево ──► семантика ──► дерево с типами ──► генерация ──► C++
                                                                      + таблицы имён
```

```cpp
namespace vibe {

std::vector<Token>    tokenize(std::string_view source, DiagnosticSink& diags);
std::unique_ptr<Node> parse(const std::vector<Token>& tokens, DiagnosticSink& diags);
SemaResult            analyze(Node& program, DiagnosticSink& diags);
std::string           generateCpp(const Node& program, const SemaResult& sema, DiagnosticSink& diags);

}
```

Правила:

- Следующая функция вызывается, только если `diags.hasErrors()` ложно.
- Модули не обращаются к внутренностям друг друга: только к типам из этого документа.
- Всё лежит в пространстве имён `vibe`.

## 2. Позиции в тексте

```cpp
struct SourcePos {
    std::uint32_t line   = 1;  // с единицы
    std::uint32_t column = 1;  // с единицы, в символах, а не в байтах
    std::uint32_t offset = 0;  // смещение в байтах от начала файла
};

struct SourceRange {
    SourcePos begin;  // первый символ
    SourcePos end;    // позиция сразу за последним символом
};
```

## 3. Лексемы (лексер → парсер)

```cpp
enum class TokenType {
    Keyword,     // ключевое слово, найдено бором
    Operator,    // + - * / % ++ -- = == != < <= > >= && || ! ,
    Literal,     // число, число с единицей, символ, строка, фрагмент промпта
    Identifier,  // id
    Delimiter,   // ( ) { } [ ] ; : .
    Unknown,     // лексическая ошибка
    EndOfFile    // служебная, всегда последняя
};

enum class LiteralKind { None, Int, Double, Char, String, Prompt, Unit };

struct Token {
    TokenType   type;
    LiteralKind literal = LiteralKind::None;  // заполнено только у Literal
    std::string lexeme;                       // точный текст из исходника
    SourceRange range;
};
```

Договорённости:

- Первые шесть типов — список с доски; `EndOfFile` добавлен, чтобы парсер мог проверить конец разбора (SYN-4).
- Последовательность всегда заканчивается ровно одной лексемой `EndOfFile`.
- Пробельные символы и комментарии в последовательность не попадают.
- `func` распознаётся как `Keyword`. Имена `main` и `funcName` распознаются как `Identifier`.
- `true` и `false` — ключевые слова; литералами их считает парсер.
- Какая именно операция или ключевое слово перед парсером, он определяет по `lexeme`.
- На каждую лексему `Unknown` лексер выдаёт сообщение об ошибке.
- Запятая — `Operator` и в списках, как решила грамматика: по К-3 запятая является операцией.
- Виды литералов дополняются по грамматике. `Unit` — число с единицей из бюджета (`2usd`, `20min`, `8ktok`).
- Промпт с подстановками приходит несколькими лексемами `Prompt`; роль каждой (целый промпт, начало, середина, конец) видна по первому и последнему знаку `lexeme`.

## 4. Сообщения об ошибках (все модули)

```cpp
enum class Severity { Error, Warning, Note };
enum class Stage    { Lexer, Parser, Sema, Codegen };

struct Diagnostic {
    Severity    severity;
    Stage       stage;
    std::string code;     // "LEX001", "SYN014", "SEM003"
    std::string message;
    SourceRange range;
};

class DiagnosticSink {
public:
    void report(Diagnostic d);
    bool hasErrors() const;
    const std::vector<Diagnostic>& all() const;
};
```

Формат вывода:

```
main.vibe:3:14: ошибка LEX001: недопустимый символ '#'
```

Коды состоят из префикса этапа (`LEX`, `SYN`, `SEM`, `GEN`) и номера. Список кодов каждого этапа ведётся в документации модуля.

## 5. Дерево разбора (парсер → семантика → генерация)

Как парсер строит и проверяет это дерево, описано в [документации парсера](analysis/parser.md).

Узел один для всех конструкций, как `Node` в конспекте, но с произвольным числом потомков.

```cpp
struct Node {
    ~Node();  // освобождает поддерево без рекурсии по высоте
    NodeKind                           kind;
    Token                              token;     // операция, имя или литерал; см. таблицу
    std::vector<std::unique_ptr<Node>> children;  // порядок задан таблицей
    SourceRange                        range;     // вся конструкция целиком

    bool postfix = false;  // true только для постфиксных ++ и -- у Unary

    // заполняет семантический анализ
    const Type*   type   = nullptr;  // у выражений
    const Symbol* symbol = nullptr;  // у имён и объявлений
};
```

Отсутствующий необязательный потомок — `nullptr` на своём месте, а не пропуск: у `If` без `else` три потомка, третий пуст.

Виды узлов классической части:

| `NodeKind` | `token` | Потомки по порядку |
|---|---|---|
| `Program` | — | импорты, затем определения и объявления в порядке исходника |
| `Import` | `import` | `QualifiedName` |
| `QualifiedName` | — | компоненты `Name` через точку |
| `FuncDef` | имя после `func` и типа результата | тип результата, `Params`, `Block` |
| `Params` | — | `Param`… |
| `Param` | имя | тип |
| `StructDef` | имя | `Field`… |
| `Field` | имя | тип |
| `EnumDef` | имя | `EnumItem`… |
| `EnumItem` | имя | — |
| `VarDecl` | имя | тип, начальное значение или пусто |
| `TypeRef` | имя типа | аргументы типа |
| `Block` | — | операторы |
| `If` | `if` | условие, ветка «то», ветка «иначе» или пусто |
| `While` | `while` | условие, тело |
| `DoWhile` | `do` | тело, условие |
| `For` | `for` | начало или пусто, условие или пусто, шаг или пусто, тело |
| `Break`, `Continue` | слово | — |
| `Return` | `return` | значение или пусто |
| `Goto` | имя метки | — |
| `Label` | имя метки | помеченный оператор |
| `ExprStmt` | — | выражение |
| `Assign` | `=` | куда, что |
| `Binary` | операция | левый, правый |
| `Unary` | операция | операнд |
| `Comma` | `,` | левый, правый |
| `Call` | — | вызываемое, аргументы… |
| `Index` | — | контейнер, индекс |
| `Member` | имя поля | объект |
| `Name` | имя | — |
| `Literal` | литерал, в том числе ключевое слово `true` или `false` | — |
| `StructLiteral` | имя типа | `FieldValue`… |
| `FieldValue` | имя поля | выражение |
| `MapLiteral` | `map` | `MapEntry`… |
| `MapEntry` | — | ключ, значение |

Знак «—» в столбце `token` означает пустую `lexeme`. Дерево хранит копии опорных токенов и не зависит от времени жизни исходного вектора. `printAst(std::ostream&, const Node&)` печатает поддерево, включая `nullptr` на месте каждого отсутствующего потомка (SYN-8).

Агентные определения и инструкции по §6–7 грамматики (А-1…А-9).

| `NodeKind` | `token` | Потомки по порядку |
|---|---|---|
| `ModelDef` | имя | `ModelProperty`… |
| `ModelProperty` | имя свойства | выражение |
| `AgentDef` | имя | `AgentProperty`… |
| `AgentProperty` | `model` | имена `Name` основной и запасных моделей |
| `AgentProperty` | `tools` | выражения аргументов, возможно ни одного |
| `AgentProperty` | `budget` | один или несколько `Literal` с подвидом `Unit` |
| `AgentProperty` | `space` | `Name` с ключевым словом `worktree` |
| `AgentProperty` | `system` | `Literal` со строкой или `Prompt` |
| `TaskDef` | имя | тип результата, `Params`, `Block` |
| `Handler` | `on` | `QualifiedName` события, `Params`, `Block` |
| `Context` | `context` | `Block` |
| `Use`, `Hide` | слово | выражение |
| `Attempt` | `attempt` | число попыток (выражение), `Block` |
| `Ensure` | `ensure` | условие, причина или `nullptr` |

Свойства и их значения сохраняются в исходном порядке, в том числе повторяющиеся. Пустой список параметров представлен узлом `Params` без потомков.

Агентные выражения по §6–7 грамматики (А-2, А-3, А-6).

| `NodeKind` | `token` | Потомки по порядку |
|---|---|---|
| `Ask` | `ask` | тип ответа, `Name` агента, выражение промпта |
| `Spawn` | `spawn` | `Name` задачи, аргументы… |
| `Await` | `await` | операнд |
| `Prompt` | — | `Text`, затем пары «выражение, `Text`» |
| `Text` | целая лексема `LiteralKind::Prompt` с границами | — |

Пустые текстовые части сохраняются. В печатном дереве `Text` показан в кавычках без внешних границ фрагмента. Декодирование исходных escape-последовательностей в парсер не входит.

Таблица следует за грамматикой: при изменении правила меняется и строка здесь.

## 6. Результат семантического анализа (семантика → генерация)

```cpp
enum class TypeKind {
    Void, Int, Double, Bool, Char, String,
    List, Map, Struct, Enum, Future, Function,
    Error  // тип выражения с ошибкой; не порождает новых сообщений
};

struct Type {
    TypeKind                 kind;
    std::string              name;  // для Struct и Enum
    std::vector<const Type*> args;  // элементы контейнера, параметры и результат функции
};

enum class SymbolKind {
    Variable, Parameter, Function, Struct, Field, Enum, EnumItem, Label,
    Model, Agent, Task
};

struct Symbol {
    SymbolKind  kind;
    std::string name;
    const Type* type;
    SourceRange declared;
};

struct SemaResult {
    // владеет всеми Type и Symbol, на которые ссылаются узлы дерева
};
```

Договорённости:

- После успешного анализа у каждого узла-выражения заполнен `type`, у каждого `Name` и объявления — `symbol`.
- Одинаковые типы представлены одним объектом: сравнение типов — сравнение указателей.
- `SemaResult` живёт не меньше дерева.

## 7. Генерация и исполнение

`generateCpp` возвращает текст одного файла на C++20, который подключает библиотеку времени исполнения. Интерфейс этой библиотеки и то, во что переводится каждая конструкция, описываются в `docs/generation/` и `docs/execution/`.

## 8. Как менять этот документ

- Интерфейс меняется в том же изменении, что и код по обе его стороны.
- Изменение, которое затрагивает чужой модуль, согласуется с его ответственным (таблица в [SPEC.md](SPEC.md), раздел 2).
