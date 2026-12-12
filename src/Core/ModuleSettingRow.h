#pragma once
#include <functional>
#include <string>
#include <vector>

struct ModuleSettingRow {
    enum class Kind { Choice, Number, Toggle, Text };

    Kind kind = Kind::Choice;
    std::string label;
    std::string description;

    std::vector<std::string> choices;
    std::function<int()> getChoice;
    std::function<void(int)> setChoice;

    int decimals = 0;
    std::function<float()> getNumber;
    std::function<void(float)> setNumber;

    std::function<bool()> getToggle;
    std::function<void(bool)> setToggle;

    std::function<std::string()> getText;
    std::function<void(const std::string&)> setText;
};
