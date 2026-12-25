# G-7, SYN-5, SYN-7, SYN-8, N-6. Проверяем код возврата и оба потока реального CLI.
set(args)
if(CASE MATCHES "^Json")
    list(APPEND args --json)
endif()
if(DEFINED INPUT)
    list(APPEND args "${INPUT}")
endif()
execute_process(
    COMMAND "${TOOL}" ${args}
    RESULT_VARIABLE status
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
    ENCODING UTF-8
)
if(NOT "${status}" STREQUAL "${EXPECTED_STATUS}")
    message(FATAL_ERROR "vibe-parse returned ${status}, expected ${EXPECTED_STATUS}\n${err}")
endif()
if(EXPECTED_STATUS EQUAL 0)
    if(NOT err STREQUAL "" OR out STREQUAL "" OR
       (NOT CASE MATCHES "^Json" AND NOT out MATCHES "^Program\n"))
        message(FATAL_ERROR "Expected a tree and no diagnostics\n${err}\n${out}")
    endif()
elseif(NOT out STREQUAL "" OR err STREQUAL "")
    message(FATAL_ERROR "Expected diagnostics only\n${err}\n${out}")
endif()

if(CASE STREQUAL "BoardIf")
    set(expected [=[Program
  FuncDef(main)
    TypeRef(void)
    Params
    Block
      If
        Binary(>)
          Name(a)
          Name(b)
        ExprStmt
          Assign(=)
            Name(a)
            Binary(-)
              Name(a)
              Name(b)
        nullptr
]=])
    if(NOT out STREQUAL expected)
        message(FATAL_ERROR "Unexpected if tree\n${out}")
    endif()
elseif(CASE STREQUAL "JsonBoardIf")
    string(JSON root GET "${out}" kind)
    string(JSON empty_token TYPE "${out}" token)
    string(JSON branch GET "${out}" children 0 children 2 children 0)
    string(JSON keyword GET "${branch}" token lexeme)
    string(JSON line GET "${branch}" range begin line)
    string(JSON column GET "${branch}" range begin column)
    string(JSON end_column GET "${branch}" range end column)
    string(JSON op GET "${branch}" children 0 token lexeme)
    string(JSON missing_else TYPE "${branch}" children 2)
    if(NOT root STREQUAL "Program" OR NOT empty_token STREQUAL "NULL" OR
       NOT keyword STREQUAL "if" OR NOT line EQUAL 2 OR NOT column EQUAL 5 OR
       NOT end_column EQUAL 26 OR NOT op STREQUAL ">" OR NOT missing_else STREQUAL "NULL")
        message(FATAL_ERROR "Unexpected node fields or null slots in JSON\n${branch}")
    endif()
elseif(CASE STREQUAL "JsonAgent")
    string(JSON name GET "${out}" children 5 token lexeme)
    string(JSON id GET "${out}" children 5 children 0 children 0 token lexeme)
    string(JSON unit GET "${out}" children 7 children 2 children 0 token literal)
    if(NOT name STREQUAL "fast" OR NOT id STREQUAL "\"small-model\"" OR NOT unit STREQUAL "Unit")
        message(FATAL_ERROR "Unexpected JSON for model or budget")
    endif()
elseif(CASE STREQUAL "JsonLiterals")
    # L-4, А-3, SYN-3, SYN-8. В исходнике есть UTF-8, кавычки, \ и многострочный промпт.
    string(JSON token GET "${out}" children 0 children 1 token)
    string(JSON lexeme GET "${token}" lexeme)
    string(JSON begin_offset GET "${token}" range begin offset)
    string(JSON end_offset GET "${token}" range end offset)
    string(JSON end_column GET "${token}" range end column)
    set(expected_lexeme [=["Я \"Vibe\" \\"]=])
    if(NOT lexeme STREQUAL expected_lexeme OR NOT begin_offset EQUAL 15 OR
       NOT end_offset EQUAL 31 OR NOT end_column EQUAL 31)
        message(FATAL_ERROR "Unexpected string literal or source positions\n${token}")
    endif()
    string(JSON prompt GET "${out}" children 1 children 1)
    string(JSON head GET "${prompt}" children 0 token lexeme)
    string(REPLACE "\r\n" "\n" head "${head}")
    set(expected_head [=[`строка
${]=])
    string(JSON postfix GET "${prompt}" children 1 postfix)
    string(JSON prefix GET "${prompt}" children 3 postfix)
    string(JSON type TYPE "${prompt}" type)
    string(JSON symbol TYPE "${prompt}" symbol)
    if(NOT head STREQUAL expected_head OR NOT postfix OR prefix OR
       NOT type STREQUAL "NULL" OR NOT symbol STREQUAL "NULL")
        message(FATAL_ERROR "Unexpected prompt, operator position or semantic fields\n${prompt}")
    endif()
elseif(CASE MATCHES "FirstSyntaxError$")
    set(expected "${INPUT}:2:9: ошибка SYN004: ожидалось выражение, встретилось 'if'\n")
    if(NOT err STREQUAL expected)
        message(FATAL_ERROR "Unexpected parser diagnostics\n${err}")
    endif()
elseif(CASE MATCHES "LexicalErrors$")
    if(err MATCHES "SYN" OR NOT err MATCHES "LEX001" OR NOT err MATCHES "LEX003" OR NOT err MATCHES "LEX004")
        message(FATAL_ERROR "Expected only lexer diagnostics\n${err}")
    endif()
endif()
