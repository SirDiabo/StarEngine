#pragma once
#include <string>
#include <vector>

struct SpawnVariable {
    std::string name;
    bool isArray = false;
    std::string value;
    std::vector<std::string> arrayValues;
};
