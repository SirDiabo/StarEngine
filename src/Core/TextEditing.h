#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace TextEditing {

struct Line {
    size_t start = 0;
    size_t end = 0;
};

inline bool IsContinuationByte(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

inline bool IsSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n';
}

inline size_t PrevCodepoint(const std::string& text, size_t index) {
    if (index > text.size()) index = text.size();
    if (index == 0) return 0;
    size_t i = index - 1;
    while (i > 0 && IsContinuationByte((unsigned char)text[i])) i--;
    return i;
}

inline size_t NextCodepoint(const std::string& text, size_t index) {
    if (index >= text.size()) return text.size();
    size_t i = index + 1;
    while (i < text.size() && IsContinuationByte((unsigned char)text[i])) i++;
    return i;
}

inline size_t WordLeft(const std::string& text, size_t index) {
    if (index > text.size()) index = text.size();
    size_t i = index;
    while (i > 0 && IsSpace(text[i - 1])) i--;
    while (i > 0 && !IsSpace(text[i - 1])) i--;
    return i;
}

inline size_t WordRight(const std::string& text, size_t index) {
    size_t i = index > text.size() ? text.size() : index;
    while (i < text.size() && IsSpace(text[i])) i++;
    while (i < text.size() && !IsSpace(text[i])) i++;
    return i;
}

inline std::vector<Line> SplitLines(const std::string& text) {
    std::vector<Line> lines;
    size_t start = 0;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\n') {
            lines.push_back({ start, i });
            start = i + 1;
        }
    }
    lines.push_back({ start, text.size() });
    return lines;
}

inline int LineOf(const std::vector<Line>& lines, size_t index) {
    for (size_t i = 0; i < lines.size(); i++) {
        if (index >= lines[i].start && index <= lines[i].end) return (int)i;
    }
    return lines.empty() ? 0 : (int)lines.size() - 1;
}

inline std::string NormalizeNewlines(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\r') {
            out += '\n';
            if (i + 1 < text.size() && text[i + 1] == '\n') i++;
        } else {
            out += text[i];
        }
    }
    return out;
}

inline size_t ValidSequenceLength(const std::string& text, size_t i) {
    const unsigned char c = (unsigned char)text[i];
    size_t length = 0;
    if (c < 0x80) return 1;
    if (c >= 0xC2 && c <= 0xDF) length = 2;
    else if (c >= 0xE0 && c <= 0xEF) length = 3;
    else if (c >= 0xF0 && c <= 0xF4) length = 4;
    else return 0;
    if (text.size() - i < length) return 0;
    for (size_t k = 1; k < length; k++) {
        if (!IsContinuationByte((unsigned char)text[i + k])) return 0;
    }
    const unsigned char second = (unsigned char)text[i + 1];
    if (c == 0xE0 && second < 0xA0) return 0;
    if (c == 0xED && second > 0x9F) return 0;
    if (c == 0xF0 && second < 0x90) return 0;
    if (c == 0xF4 && second > 0x8F) return 0;
    if (c == 0xC2 && second < 0xA0) return 0;
    return length;
}

inline std::string FilterInsert(const std::string& incoming, const std::string& existing, size_t insertPos,
                                bool numeric, bool allowNewlines, size_t maxBytes) {
    const size_t kScanLimit = 1u << 20;
    const std::string source = NormalizeNewlines(incoming.size() > kScanLimit ? incoming.substr(0, kScanLimit) : incoming);
    if (insertPos > existing.size()) insertPos = existing.size();

    bool hasDot = existing.find('.') != std::string::npos;
    bool hasMinus = existing.find('-') != std::string::npos;

    std::string out;
    size_t i = 0;
    while (i < source.size()) {
        const size_t length = ValidSequenceLength(source, i);
        if (length == 0) {
            i++;
            continue;
        }
        std::string piece = source.substr(i, length);
        i += length;

        const unsigned char c = (unsigned char)piece[0];
        if (length == 1) {
            if (numeric) {
                const bool digit = c >= '0' && c <= '9';
                const bool dot = c == '.' && !hasDot;
                const bool minus = c == '-' && !hasMinus && insertPos + out.size() == 0;
                if (!digit && !dot && !minus) continue;
                if (dot) hasDot = true;
                if (minus) hasMinus = true;
            } else if (c == '\n') {
                if (!allowNewlines) continue;
            } else if (c == '\t') {
                piece = " ";
            } else if (c < 0x20 || c == 0x7F) {
                continue;
            }
        } else {
            if (numeric) continue;
        }
        if (out.size() + piece.size() > maxBytes) break;
        out += piece;
    }
    return out;
}

}
