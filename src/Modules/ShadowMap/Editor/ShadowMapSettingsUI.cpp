#include "ShadowMapSettingsUI.h"
#include "Modules/ShadowMap/ShadowMapSettings.h"

namespace ShadowMapSettingsUI {

namespace {
    const int kResolutions[3] = { 1024, 2048, 4096 };
    const ShadowAAMethod kAAMethods[4] = { ShadowAAMethod::None, ShadowAAMethod::Low, ShadowAAMethod::High, ShadowAAMethod::Sharp };
}

std::vector<ModuleSettingRow> BuildRows() {
    std::vector<ModuleSettingRow> rows;

    ModuleSettingRow resolution;
    resolution.kind = ModuleSettingRow::Kind::Choice;
    resolution.label = "Shadow Map Resolution";
    resolution.description = "Higher resolution looks sharper up close but costs more GPU memory and time. Point lights use half this, per cube face.";
    resolution.choices = { "1024", "2048", "4096" };
    resolution.getChoice = []() {
        int size = ShadowMapSettings::Get().GetShadowMapSize();
        for (int i = 0; i < 3; i++) if (kResolutions[i] == size) return i;
        return 1;
    };
    resolution.setChoice = [](int index) {
        if (index >= 0 && index < 3) ShadowMapSettings::Get().SetShadowMapSize(kResolutions[index]);
    };
    rows.push_back(resolution);

    ModuleSettingRow coverage;
    coverage.kind = ModuleSettingRow::Kind::Number;
    coverage.label = "Sun Shadow Coverage";
    coverage.description = "Half-width, in world units, of the area around the camera the sun shadow covers. Larger covers more ground but looks blockier.";
    coverage.decimals = 0;
    coverage.getNumber = []() { return ShadowMapSettings::Get().GetSunCoverageHalfSize(); };
    coverage.setNumber = [](float value) { ShadowMapSettings::Get().SetSunCoverageHalfSize(value); };
    rows.push_back(coverage);

    ModuleSettingRow strength;
    strength.kind = ModuleSettingRow::Kind::Number;
    strength.label = "Shadow Strength";
    strength.description = "How dark shadowed areas are, from 0 (no shadow) to 1 (fully black).";
    strength.decimals = 2;
    strength.getNumber = []() { return ShadowMapSettings::Get().GetShadowStrength(); };
    strength.setNumber = [](float value) { ShadowMapSettings::Get().SetShadowStrength(value); };
    rows.push_back(strength);

    ModuleSettingRow antiAliasing;
    antiAliasing.kind = ModuleSettingRow::Kind::Choice;
    antiAliasing.label = "Shadow Anti-Aliasing Method";
    antiAliasing.description = "Smooths jagged shadow edges. Low/High blend gradually; Sharp keeps a hard edge but positions it more accurately than None.";
    antiAliasing.choices = { "None", "Low", "High", "Sharp" };
    antiAliasing.getChoice = []() {
        ShadowAAMethod method = ShadowMapSettings::Get().GetShadowAAMethod();
        for (int i = 0; i < 4; i++) if (kAAMethods[i] == method) return i;
        return 0;
    };
    antiAliasing.setChoice = [](int index) {
        if (index >= 0 && index < 4) ShadowMapSettings::Get().SetShadowAAMethod(kAAMethods[index]);
    };
    rows.push_back(antiAliasing);

    ModuleSettingRow debug;
    debug.kind = ModuleSettingRow::Kind::Toggle;
    debug.label = "Debug: visualize raw shadow map depth";
    debug.description = "Paints the raw shadow-map values. Magenta = No Active Lights. Green = Outside of shadow map's coverage area. Grayscale = Depth Value read from the shadow map.";
    debug.getToggle = []() { return ShadowMapSettings::Get().GetDebugVisualize(); };
    debug.setToggle = [](bool checked) { ShadowMapSettings::Get().SetDebugVisualize(checked); };
    rows.push_back(debug);

    return rows;
}

}
