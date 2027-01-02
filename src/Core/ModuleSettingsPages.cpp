#include "ModuleSettingsPages.h"
#include "ModuleSettings.h"

namespace {

constexpr size_t kMaxTitleLength = 32;

}

ModuleSettingsPages& ModuleSettingsPages::Get() {
    static ModuleSettingsPages instance;
    return instance;
}

bool ModuleSettingsPages::IsReservedTitle(const std::string& title) {
    static const char* reserved[] = { "General", "Maps", "Rendering", "Save Files", "Collision", "Audio", "Networking" };
    for (const char* name : reserved) if (title == name) return true;
    return false;
}

bool ModuleSettingsPages::Register(const ModuleSettingsPage& page, std::string& outError) {
    outError.clear();
    if (!ModuleSettings::IsValidModuleName(page.moduleName)) {
        outError = "module name is not valid";
        return false;
    }
    if (page.title.empty() || page.title.size() > kMaxTitleLength || page.title.find_first_of("\r\n") != std::string::npos) {
        outError = "page title must be 1 to 32 characters on one line";
        return false;
    }
    if (IsReservedTitle(page.title)) {
        outError = "'" + page.title + "' is already a built-in settings page";
        return false;
    }
    if (!page.tab.empty() && !IsReservedTitle(page.tab)) {
        outError = "'" + page.tab + "' is not a built-in settings page";
        return false;
    }
    if (!page.rows) {
        outError = "page has no rows";
        return false;
    }
    if (pages.size() >= kMaxPages) {
        outError = "too many settings pages";
        return false;
    }
    for (const ModuleSettingsPage& existing : pages) {
        if (existing.title == page.title) {
            outError = "a settings page called '" + page.title + "' already exists";
            return false;
        }
    }
    pages.push_back(page);
    return true;
}

void ModuleSettingsPages::Unregister(const std::string& moduleName) {
    for (size_t i = pages.size(); i > 0; i--) {
        if (pages[i - 1].moduleName == moduleName) pages.erase(pages.begin() + (long)(i - 1));
    }
}

std::vector<ModuleSettingsPage> ModuleSettingsPages::GetPages() const {
    return pages;
}
