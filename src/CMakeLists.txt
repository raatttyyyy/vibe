add_library(vibe_common
    common/diagnostics.cpp
)
target_include_directories(vibe_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(vibe_common PRIVATE vibe_warnings)

add_library(vibe_lexer
    lexer/keyword_trie.cpp
    lexer/lexer.cpp
    lexer/token.cpp
)
target_link_libraries(vibe_lexer PUBLIC vibe_common PRIVATE vibe_warnings)

add_library(vibe_parser
    parser/agents.cpp
    parser/ast.cpp
    parser/expressions.cpp
    parser/parser.cpp
    parser/statements.cpp
)
target_link_libraries(vibe_parser PUBLIC vibe_lexer PRIVATE vibe_warnings)

add_executable(vibe-lex tools/vibe_lex.cpp)
target_link_libraries(vibe-lex PRIVATE vibe_lexer vibe_warnings)

add_executable(vibe-parse tools/vibe_parse.cpp)
target_link_libraries(vibe-parse PRIVATE vibe_parser vibe_warnings)
