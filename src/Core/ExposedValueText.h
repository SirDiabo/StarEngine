#pragma once
#include "ExposedVariable.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace ExposedValueText {

inline bool ParseBool(const std::string& text) {
    return text == "true" || text == "1";
}

inline std::string FormatBool(bool value) {
    return value ? "true" : "false";
}

inline float ParseFloat(const std::string& text) {
    return text.empty() ? 0.0f : (float)std::strtod(text.c_str(), nullptr);
}

inline std::string FormatFloat(float value) {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.9g", value);
    return buffer;
}

inline std::string FormatInt(float value) {
    return std::to_string((long long)std::llround(value));
}

inline void ParseVec3(const std::string& text, float& x, float& y, float& z) {
    x = 0.0f; y = 0.0f; z = 0.0f;
    std::sscanf(text.c_str(), "%f,%f,%f", &x, &y, &z);
}

inline std::string FormatVec3(float x, float y, float z) {
    return FormatFloat(x) + "," + FormatFloat(y) + "," + FormatFloat(z);
}

inline std::string DefaultFor(ExposedType type) {
    switch (type) {
        case ExposedType::Bool: return "false";
        case ExposedType::Int: return "0";
        case ExposedType::Float: return "0";
        case ExposedType::String: return "";
        case ExposedType::Object: return "";
        case ExposedType::Vec3:
        case ExposedType::Rotator: return "0,0,0";
    }
    return "";
}

}
