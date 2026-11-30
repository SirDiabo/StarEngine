#pragma once
#include "raylib.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <functional>

struct ModuleSettingRow {
    enum class Kind { Choice, Number, Toggle };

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
};

struct ShadingTechnique {
    std::string id;
    std::string displayName;
    std::string moduleName;
    std::function<void(Camera3D, Vector2)> renderPrePass;
    std::function<void(Camera3D, RenderTexture2D)> renderInWorld;
    std::function<void(RenderTexture2D)> renderOverlay;
    std::function<std::vector<ModuleSettingRow>()> settingsRows;
    std::function<std::unordered_map<std::string, std::string>()> collectPackagedSettings;
    std::function<void(const std::unordered_map<std::string, std::string>&)> applyPackagedSettings;
};

class ShadingTechniqueRegistry {
public:
    static ShadingTechniqueRegistry& Get();

    void Register(const ShadingTechnique& technique);

    std::vector<ShadingTechnique> GetAvailableTechniques() const;
    std::vector<ShadingTechnique> GetAllOptions() const;
    const ShadingTechnique* FindAvailable(const std::string& id) const;

private:
    std::vector<ShadingTechnique> techniques;
};
