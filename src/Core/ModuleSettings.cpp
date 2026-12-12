#include "ModuleSettings.h"
#include "LayoutSerializer.h"
#include "SafeParse.h"
#include <cstdio>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

std::string FloatText(float value) {
    char buffer[48];
    std::snprintf(buffer, sizeof(buffer), "%.9g", (double)value);
    return buffer;
}

}

ModuleSettings& ModuleSettings::Get() {
    static ModuleSettings instance;
    return instance;
}

bool ModuleSettings::IsValidModuleName(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameLength) return false;
    if (name.find("..") != std::string::npos) return false;
    for (size_t i = 0; i < name.size(); i++) {
        const char c = name[i];
        const bool alnum = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const bool other = c == '.' || c == '_' || c == '-' || c == ' ';
        if (!(alnum || (other && i > 0))) return false;
    }
    return name.back() != ' ' && name.back() != '.';
}

bool ModuleSettings::IsValidKey(const std::string& key) {
    if (key.empty() || key.size() > kMaxNameLength) return false;
    for (char c : key) {
        const bool alnum = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (!(alnum || c == '_')) return false;
    }
    return true;
}

bool ModuleSettings::IsValidValue(const std::string& value) {
    if (value.size() > kMaxValueLength) return false;
    return value.find_first_of("\r\n") == std::string::npos && value.find('\0') == std::string::npos;
}

std::string ModuleSettings::FilePathFor(const std::string& module) const {
    if (projectRoot.empty() || !IsValidModuleName(module)) return std::string();
    return (fs::path(projectRoot) / "Config" / "Modules" / (module + ".cfg")).string();
}

void ModuleSettings::Clear() {
    values.clear();
    projectRoot.clear();
}

void ModuleSettings::LoadProject(const std::string& root) {
    Clear();
    projectRoot = root;
    if (root.empty()) return;

    std::error_code ec;
    const fs::path directory = fs::path(root) / "Config" / "Modules";
    if (!fs::is_directory(directory, ec)) return;

    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path file = it->path();
        if (!it->is_regular_file(ec) || fs::is_symlink(file, ec) || file.extension() != ".cfg") continue;
        const std::string module = file.stem().string();
        if (!IsValidModuleName(module) || values.size() >= kMaxModules) continue;

        std::unordered_map<std::string, std::string> raw;
        if (!LayoutSerializer::Load(file.string(), raw)) continue;
        for (const auto& entry : raw) {
            std::string value = entry.second;
            if (!value.empty() && value.back() == '\r') value.pop_back();
            if (!IsValidKey(entry.first) || !IsValidValue(value)) continue;
            auto& moduleValues = values[module];
            if (moduleValues.size() >= kMaxKeysPerModule) break;
            moduleValues[entry.first] = value;
        }
    }
}

bool ModuleSettings::Has(const std::string& module, const std::string& key) const {
    auto m = values.find(module);
    return m != values.end() && m->second.count(key) != 0;
}

std::string ModuleSettings::GetString(const std::string& module, const std::string& key, const std::string& fallback) const {
    auto m = values.find(module);
    if (m == values.end()) return fallback;
    auto k = m->second.find(key);
    return k == m->second.end() ? fallback : k->second;
}

bool ModuleSettings::GetBool(const std::string& module, const std::string& key, bool fallback) const {
    const std::string text = GetString(module, key);
    if (text == "1" || text == "true") return true;
    if (text == "0" || text == "false") return false;
    return fallback;
}

int ModuleSettings::GetInt(const std::string& module, const std::string& key, int fallback) const {
    return SafeParse::ToInt(GetString(module, key), fallback);
}

float ModuleSettings::GetFloat(const std::string& module, const std::string& key, float fallback) const {
    return SafeParse::ToFloat(GetString(module, key), fallback);
}

bool ModuleSettings::Store(const std::string& module, const std::string& key, const std::string& value) {
    if (!IsValidModuleName(module) || !IsValidKey(key) || !IsValidValue(value)) return false;
    auto m = values.find(module);
    if (m == values.end()) {
        if (values.size() >= kMaxModules) return false;
        m = values.emplace(module, std::map<std::string, std::string>()).first;
    }
    if (m->second.count(key) == 0 && m->second.size() >= kMaxKeysPerModule) return false;
    m->second[key] = value;
    return true;
}

bool ModuleSettings::SetString(const std::string& module, const std::string& key, const std::string& value) {
    if (!Store(module, key, value)) return false;
    Persist(module);
    return true;
}

bool ModuleSettings::SetBool(const std::string& module, const std::string& key, bool value) {
    return SetString(module, key, value ? "1" : "0");
}

bool ModuleSettings::SetInt(const std::string& module, const std::string& key, int value) {
    return SetString(module, key, std::to_string(value));
}

bool ModuleSettings::SetFloat(const std::string& module, const std::string& key, float value) {
    return SetString(module, key, FloatText(value));
}

bool ModuleSettings::Persist(const std::string& module) const {
    const std::string path = FilePathFor(module);
    if (path.empty()) return false;
    auto m = values.find(module);
    if (m == values.end()) return false;

    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    if (ec) return false;
    std::unordered_map<std::string, std::string> data(m->second.begin(), m->second.end());
    return LayoutSerializer::Save(path, data);
}

std::unordered_map<std::string, std::string> ModuleSettings::CollectPackaged() const {
    std::unordered_map<std::string, std::string> out;
    for (const auto& module : values) {
        for (const auto& entry : module.second) out[module.first + "." + entry.first] = entry.second;
    }
    return out;
}

void ModuleSettings::ApplyPackaged(const std::unordered_map<std::string, std::string>& packaged) {
    values.clear();
    projectRoot.clear();
    for (const auto& entry : packaged) {
        const size_t dot = entry.first.rfind('.');
        if (dot == std::string::npos) continue;
        Store(entry.first.substr(0, dot), entry.first.substr(dot + 1), entry.second);
    }
}
