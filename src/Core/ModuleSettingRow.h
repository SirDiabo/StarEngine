#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

struct ModuleSettingRow {
    enum class Kind { Choice, Number, Toggle, Text, List };

    std::string heading;
    std::string headingDescription;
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

    using ListEntries = std::vector<std::pair<std::string, std::string>>;
    std::string listKeyLabel = "Key";
    std::string listValueLabel = "Value";
    size_t maxEntries = 16;
    std::function<ListEntries()> getList;
    std::function<void(const ListEntries&)> setList;
    std::function<std::string(const std::string& key, const std::string& value)> validateEntry;
};
