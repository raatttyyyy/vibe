# G-7, SYN-5, SYN-7, SYN-8, N-6. Проверяем код возврата и оба потока реального CLI.
set(args)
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
    if(NOT err STREQUAL "" OR NOT out MATCHES "^Program\n")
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
elseif(CASE STREQUAL "FirstSyntaxError")
    set(expected "${INPUT}:2:9: ошибка SYN004: ожидалось выражение, встретилось 'if'\n")
    if(NOT err STREQUAL expected)
        message(FATAL_ERROR "Unexpected parser diagnostics\n${err}")
    endif()
elseif(CASE STREQUAL "LexicalErrors")
    if(err MATCHES "SYN" OR NOT err MATCHES "LEX001" OR NOT err MATCHES "LEX003" OR NOT err MATCHES "LEX004")
        message(FATAL_ERROR "Expected only lexer diagnostics\n${err}")
    endif()
endif()
