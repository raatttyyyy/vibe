#pragma once

#include <string>
#include <string_view>

namespace vibe::parser_detail {

// Промпты могут содержать переводы строк и управляющие символы.
// При печати Text добавляем собственные кавычки и экранируем содержимое.
inline std::string singleLine(std::string_view text, bool quoted = false) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else if (c == '\t') {
            out += "\\t";
        } else if (byte < 0x20 || byte == 0x7F) {
            out += "\\x";
            out += hex[byte >> 4];
            out += hex[byte & 0xF];
        } else {
            if (quoted && (c == '"' || c == '\\')) out += '\\';
            out += c;
        }
    }
    return out;
}

}  // namespace vibe::parser_detail
