#include "BlobShadowsSettingsUI.h"
#include "Core/RenderSettings.h"

namespace BlobShadowsSettingsUI {

std::vector<ModuleSettingRow> BuildRows() {
    std::vector<ModuleSettingRow> rows;

    ModuleSettingRow quality;
    quality.kind = ModuleSettingRow::Kind::Choice;
    quality.label = "Lighting Quality";
    quality.description = "Per Vertex is cheap but can look faceted on low-poly meshes. Per Pixel costs more, looks smoother.";
    quality.choices = { "Per Vertex", "Per Pixel" };
    quality.getChoice = []() { return RenderSettings::Get().GetLightingQuality() == LightingQuality::PerPixel ? 1 : 0; };
    quality.setChoice = [](int index) {
        RenderSettings::Get().SetLightingQuality(index == 1 ? LightingQuality::PerPixel : LightingQuality::PerVertex);
    };
    rows.push_back(quality);

    return rows;
}

}
