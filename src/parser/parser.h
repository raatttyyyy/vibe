#pragma once

#include <memory>
#include <vector>

#include "common/diagnostics.h"
#include "parser/ast.h"

namespace vibe {

// После успешного tokenize возвращает Program либо nullptr при первой ошибке.
// Поток оканчивается единственным EndOfFile (SYN-1, SYN-4, SYN-5, SYN-7).
std::unique_ptr<Node> parse(const std::vector<Token>& tokens, DiagnosticSink& diags);

}  // namespace vibe
