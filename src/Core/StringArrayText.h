#pragma once
#include <string>
#include <utility>
#include <vector>

namespace StarArray {

inline std::string Encode(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) out += ",";
        out += '"';
        for (char c : items[i]) {
            switch (c) {
                case '"':  out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:   out += c; break;
            }
        }
        out += '"';
    }
    out += "]";
    return out;
}

inline std::vector<std::string> Decode(const std::string& text) {
    std::vector<std::string> items;
    const size_t n = text.size();
    size_t i = 0;

    auto skipSpace = [&]() {
        while (i < n && (text[i] == ' ' || text[i] == '\t' || text[i] == '\n' || text[i] == '\r')) i++;
    };

    skipSpace();
    if (i >= n || text[i] != '[') return items;
    i++;

    while (true) {
        skipSpace();
        if (i >= n) return {};
        if (text[i] == ']') return items;
        if (text[i] == ',') { i++; continue; }
        if (text[i] != '"') return {};
        i++;

        std::string item;
        while (i < n && text[i] != '"') {
            if (text[i] == '\\' && i + 1 < n) {
                char escaped = text[++i];
                if (escaped == 'n') item += '\n';
                else if (escaped == 'r') item += '\r';
                else if (escaped == 't') item += '\t';
                else item += escaped;
            } else {
                item += text[i];
            }
            i++;
        }
        if (i >= n) return {};
        i++;
        items.push_back(std::move(item));
    }
}

}
