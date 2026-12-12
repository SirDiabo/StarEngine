#pragma once
#include <map>
#include <string>
#include <unordered_map>

class ModuleSettings {
public:
    static constexpr size_t kMaxModules = 64;
    static constexpr size_t kMaxKeysPerModule = 256;
    static constexpr size_t kMaxNameLength = 64;
    static constexpr size_t kMaxValueLength = 4096;

    static ModuleSettings& Get();

    static bool IsValidModuleName(const std::string& name);
    static bool IsValidKey(const std::string& key);
    static bool IsValidValue(const std::string& value);

    void LoadProject(const std::string& projectRoot);
    void Clear();

    bool Has(const std::string& module, const std::string& key) const;
    std::string GetString(const std::string& module, const std::string& key, const std::string& fallback = std::string()) const;
    bool GetBool(const std::string& module, const std::string& key, bool fallback) const;
    int GetInt(const std::string& module, const std::string& key, int fallback) const;
    float GetFloat(const std::string& module, const std::string& key, float fallback) const;

    bool SetString(const std::string& module, const std::string& key, const std::string& value);
    bool SetBool(const std::string& module, const std::string& key, bool value);
    bool SetInt(const std::string& module, const std::string& key, int value);
    bool SetFloat(const std::string& module, const std::string& key, float value);

    std::unordered_map<std::string, std::string> CollectPackaged() const;
    void ApplyPackaged(const std::unordered_map<std::string, std::string>& values);

    std::string FilePathFor(const std::string& module) const;

private:
    bool Store(const std::string& module, const std::string& key, const std::string& value);
    bool Persist(const std::string& module) const;

    std::string projectRoot;
    std::map<std::string, std::map<std::string, std::string>> values;
};
