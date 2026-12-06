#pragma once
#include <charconv>
#include <cerrno>
#include <cstdlib>
#include <string>

namespace SafeParse {

inline int ToInt(const std::string& s, int defaultValue = 0) {
    if (s.empty()) return defaultValue;
    int value = defaultValue;
    auto result = std::from_chars(s.data(), s.data() + s.size(), value);
    if (result.ec != std::errc{} || result.ptr != s.data() + s.size())
        return defaultValue;

    return value;
}

inline float ToFloat(const std::string& s, float defaultValue = 0.0f) {
    if (s.empty()) return defaultValue;

    char* end = nullptr;
    errno = 0;
    float value = std::strtof(s.c_str(), &end);

    if (errno == ERANGE || end != s.c_str() + s.size())
        return defaultValue;

    return value;
}

} // namespace SafeParse
