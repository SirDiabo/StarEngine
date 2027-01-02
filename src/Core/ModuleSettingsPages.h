#pragma once
#include "ModuleSettingRow.h"
#include <functional>
#include <string>
#include <vector>

struct ModuleSettingsPage {
    std::string moduleName;
    std::string title;
    std::string description;
    std::function<std::vector<ModuleSettingRow>()> rows;
    std::string tab;
};

class ModuleSettingsPages {
public:
    static constexpr size_t kMaxPages = 64;

    static ModuleSettingsPages& Get();

    static bool IsReservedTitle(const std::string& title);

    bool Register(const ModuleSettingsPage& page, std::string& outError);
    void Unregister(const std::string& moduleName);
    std::vector<ModuleSettingsPage> GetPages() const;

private:
    std::vector<ModuleSettingsPage> pages;
};
