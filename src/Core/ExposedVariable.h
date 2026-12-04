#pragma once
#include <string>
#include <vector>

enum class ExposedType { Bool, Int, Float, String, Vec3, Rotator };

struct ExposedVariable {
    std::string name;
    ExposedType type = ExposedType::Float;
    bool isArray = false;
    std::string defaultValue;
    std::vector<std::string> arrayDefaults;
};
