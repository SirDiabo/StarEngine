#include "ProjectSettingsTab.h"
#include "MenuBar.h"
#include "Core/Project.h"
#include "Core/NamedListRegistry.h"
#include "Core/SaveFileRegistry.h"
#include "Core/RenderSettings.h"
#include "Core/ShadingTechniqueRegistry.h"
#include "UITheme.h"
#include "Core/Widgets/Widget.h"
#include "Core/CollisionLayers.h"
#include "Core/AudioBusRegistry.h"
#include "Core/AudioAttenuationRegistry.h"
#include "Core/AudioEffectRegistry.h"
#include "Core/AudioEffectTypes.h"
#include "Core/IconBuilder.h"
#include "Core/EmbeddedAssets.h"
#include "NativeFileDialog.h"
#include "Core/Widgets/WidgetElement.h"
#include "Core/Widgets/TextElement.h"
#include "Core/Widgets/WidgetInput.h"
#include "raylib.h"
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fs = std::filesystem;

static bool InlineButton(Rectangle r, const char* label) {
    const UIPalette& theme = UITheme::Get();
    bool hovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, hovered ? theme.buttonHover : theme.buttonBg);
    DrawRectangleLinesEx(r, 1, theme.buttonBorder);
    int tw = MeasureText(label, 11);
    DrawText(label, (int)(r.x + (r.width - tw) / 2.0f), (int)(r.y + (r.height - 11) / 2.0f), 11, theme.textPrimary);
    return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static bool EffectSlider(Rectangle track, float& value, const AudioEffectParamDef& def, const std::string& id, std::string& active, bool blocked, bool& released) {
    const UIPalette& theme = UITheme::Get();
    const bool logScale = def.minValue > 0.0f && def.maxValue / def.minValue >= 40.0f;
    auto toT = [&](float v) {
        float t = logScale ? std::log(std::max(v, def.minValue) / def.minValue) / std::log(def.maxValue / def.minValue)
                           : (v - def.minValue) / (def.maxValue - def.minValue);
        return std::clamp(t, 0.0f, 1.0f);
    };
    auto fromT = [&](float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        float v = logScale ? def.minValue * std::pow(def.maxValue / def.minValue, t) : def.minValue + t * (def.maxValue - def.minValue);
        return AudioEffectTypes::ClampParam(def, v);
    };
    const Vector2 mp = GetMousePosition();
    const Rectangle hit = { track.x - 4.0f, track.y - 5.0f, track.width + 8.0f, track.height + 10.0f };
    const bool hovered = !blocked && !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mp, hit);
    bool changed = false;
    released = false;
    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && active.empty()) active = id;
    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        value = def.defaultValue;
        changed = true;
        released = true;
    }
    if (active == id) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float v = fromT((mp.x - track.x) / track.width);
            if (v != value) { value = v; changed = true; }
        } else {
            active.clear();
            released = true;
        }
    }
    DrawRectangleRec(track, theme.fieldBg);
    DrawRectangleLinesEx(track, 1, theme.fieldBorder);
    const float t = toT(value);
    DrawRectangleRec({ track.x + 1.0f, track.y + 1.0f, (track.width - 2.0f) * t, track.height - 2.0f }, Fade(theme.accent, 0.55f));
    DrawRectangleRec({ track.x + (track.width - 4.0f) * t, track.y - 2.0f, 4.0f, track.height + 4.0f }, hovered || active == id ? theme.textPrimary : theme.accent);
    return changed;
}

static std::string FormatEffectValue(const AudioEffectParamDef& def, float value) {
    char buffer[48];
    if (!def.choices.empty()) {
        size_t index = (size_t)std::clamp((int)std::lround(value), 0, (int)def.choices.size() - 1);
        return def.choices[index];
    }
    if (def.integer) snprintf(buffer, sizeof(buffer), "%d%s%s", (int)std::lround(value), def.unit.empty() ? "" : " ", def.unit.c_str());
    else snprintf(buffer, sizeof(buffer), "%.3g%s%s", (double)value, def.unit.empty() ? "" : " ", def.unit.c_str());
    return buffer;
}

static bool InlineBoolBox(Rectangle r, bool& value) {
    const UIPalette& theme = UITheme::Get();
    bool hovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRec(r, hovered ? theme.surfaceHover : theme.fieldBg);
    DrawRectangleLinesEx(r, 1, theme.fieldBorder);
    if (value) {
        float pad = r.width * 0.22f;
        DrawRectangleRec({r.x + pad, r.y + pad, r.width - pad * 2, r.height - pad * 2}, theme.accent);
    }
    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        value = !value;
        return true;
    }
    return false;
}

ProjectSettingsTab::~ProjectSettingsTab() {
    if (iconPreview.id != 0) UnloadTexture(iconPreview);
    delete renderScaleChrome;
}

void ProjectSettingsTab::Initialize() {
    title     = "Project Settings";
    permanent = false;
    switcher.SetCategories({ "General", "Maps", "Rendering", "Save Files", "Collision", "Audio" });
    RefreshFromProject();
}

void ProjectSettingsTab::RefreshFromProject() {
    snprintf(renderScaleBuf, sizeof(renderScaleBuf), "%.2f", RenderSettings::Get().GetRenderScale() * 100.0f);
    activeField = 0;
    migrationsLoaded = false;
    newSaveFileBuf[0] = '\0';
    newSaveFileName.clear();
    mapPicker.Close();
    rendererPopup.Close();
    shadingTypePopup.Close();
    effectPopup.Close();
    effectPopupMode = EffectPopupMode::None;
    moduleSettingsPopupOpen = false;
    moduleSettingsSectionHeight = 0.0f;
}

static std::string MapDisplayName(const std::string& path) {
    if (path.empty()) return "None";
    return fs::path(path).stem().string();
}

void ProjectSettingsTab::Render(float x, float y, float width, float height) {
    Rectangle content = switcher.Render({x, y, width, height});
    if (switcher.Selected() != lastCategory) {
        effectPopup.Close();
        effectPopupMode = EffectPopupMode::None;
        activeEffectSlider.clear();
        lastCategory = switcher.Selected();
    }

    switch (switcher.Selected()) {
        case 0: RenderGeneralCategory(content);   break;
        case 1: RenderMapsCategory(content);       break;
        case 2: RenderRenderingCategory(content);  break;
        case 3: RenderSaveFilesCategory(content);  break;
        case 4: RenderCollisionLayersCategory(content); break;
        case 5: RenderAudioCategory(content); break;
        default: break;
    }
}

void ProjectSettingsTab::RenderGeneralCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    ProjectSettings& settings = Project::Get().GetSettings();

    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    DrawText("General", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;

    DrawText("Project Name", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle nameRow = {fx, fy, fw, 20};
    DrawRectangleRec(nameRow, theme.fieldBg);
    DrawRectangleLinesEx(nameRow, 1, theme.fieldBorder);
    DrawText(settings.name.c_str(), (int)nameRow.x + 6, (int)nameRow.y + 4, 12, theme.textPrimary);
    fy += 34;

    DrawText("Game Icon", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;

    const std::string& projectRoot = Project::Get().GetRootPath();
    std::error_code iconEc;
    fs::path customIconFile = settings.iconPath.empty() ? fs::path() : fs::path(projectRoot) / settings.iconPath;
    const bool hasCustomIcon = !settings.iconPath.empty() && fs::exists(customIconFile, iconEc);

    std::string wantedPreview = hasCustomIcon ? customIconFile.string() : std::string("default");
    if (wantedPreview != iconPreviewSource) {
        if (iconPreview.id != 0) UnloadTexture(iconPreview);
        iconPreview = hasCustomIcon ? LoadTexture(customIconFile.string().c_str()) : EmbeddedAssets::Get().LoadTextureAsset("logo.png");
        iconPreviewSource = wantedPreview;
    }

    Rectangle previewBox = {fx, fy, 56, 56};
    DrawRectangleRec(previewBox, theme.fieldBg);
    DrawRectangleLinesEx(previewBox, 1, theme.fieldBorder);
    if (iconPreview.id != 0) {
        DrawTexturePro(iconPreview, {0, 0, (float)iconPreview.width, (float)iconPreview.height},
                       {previewBox.x + 4, previewBox.y + 4, previewBox.width - 8, previewBox.height - 8}, {0, 0}, 0.0f, WHITE);
    }

    float controlX = fx + 68;
    Rectangle iconNameRow = {controlX, fy, fw - 68, 20};
    DrawRectangleRec(iconNameRow, theme.fieldBg);
    DrawRectangleLinesEx(iconNameRow, 1, theme.fieldBorder);
    std::string iconLabel = hasCustomIcon ? settings.iconPath : std::string("Default (StarEngine logo)");
    DrawText(iconLabel.c_str(), (int)iconNameRow.x + 6, (int)iconNameRow.y + 4, 12, theme.textPrimary);

    if (InlineButton({controlX, fy + 28, 90, 22}, "Browse...")) {
        std::string chosen = NativeFileDialog::OpenFile("Choose Game Icon", projectRoot, "Image (png, jpg, bmp)", "*.png;*.jpg;*.jpeg;*.bmp");
        if (!chosen.empty()) {
            IconBuilder::Result built;
            if (!IconBuilder::BuildFromFile(chosen, built)) {
                iconError = built.error;
            } else {
                fs::path stored = fs::path(projectRoot) / "Config" / "GameIcon.png";
                if (IconBuilder::WriteBytes(stored.string(), built.png)) {
                    settings.iconPath = "Config/GameIcon.png";
                    Project::Get().Save();
                    iconError.clear();
                    iconPreviewSource.clear();
                } else {
                    iconError = "The icon could not be saved into the project.";
                }
            }
        }
    }
    if (hasCustomIcon && InlineButton({controlX + 98, fy + 28, 70, 22}, "Reset")) {
        fs::remove(customIconFile, iconEc);
        settings.iconPath.clear();
        Project::Get().Save();
        iconError.clear();
    }
    fy += 64;

    if (!iconError.empty()) {
        DrawText(iconError.c_str(), (int)fx, (int)fy, 10, theme.danger);
        fy += 14;
    }
    DrawText("Used for the window and, on Windows, the executable itself. Square images of 256x256 or larger work best.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;
}

void ProjectSettingsTab::RenderMapsCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    ProjectSettings& settings = Project::Get().GetSettings();
    Vector2 mp = GetMousePosition();
    const bool anyPopupOpen = mapPicker.IsOpen() || gameMapPicker.IsOpen();

    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    DrawText("Maps", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;

    DrawText("Editor Default Map", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle mapRow = {fx, fy, fw, 20};
    DrawRectangleRec(mapRow, theme.fieldBg);
    DrawRectangleLinesEx(mapRow, 1, theme.fieldBorder);
    DrawText(MapDisplayName(settings.editorDefaultMapPath).c_str(), (int)mapRow.x + 6, (int)mapRow.y + 4, 12, theme.textPrimary);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, mapRow) && !anyPopupOpen) {
        mapPicker.Open({mapRow.x, mapRow.y + mapRow.height}, ".starmap");
    }
    fy += 20;
    DrawText("Map loaded automatically when the project is opened in the editor.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;
    std::string pickedMap;
    if (mapPicker.Render(pickedMap)) settings.editorDefaultMapPath = pickedMap;

    DrawText("Game Default Map", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle gameMapRow = {fx, fy, fw, 20};
    DrawRectangleRec(gameMapRow, theme.fieldBg);
    DrawRectangleLinesEx(gameMapRow, 1, theme.fieldBorder);
    DrawText(MapDisplayName(settings.gameDefaultMapPath).c_str(), (int)gameMapRow.x + 6, (int)gameMapRow.y + 4, 12, theme.textPrimary);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, gameMapRow) && !anyPopupOpen) {
        gameMapPicker.Open({gameMapRow.x, gameMapRow.y + gameMapRow.height}, ".starmap");
    }
    fy += 20;
    DrawText("Startup map used by packaged builds of the game.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;
    std::string pickedGameMap;
    if (gameMapPicker.Render(pickedGameMap)) settings.gameDefaultMapPath = pickedGameMap;
}

void ProjectSettingsTab::RenderRenderingCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    Vector2 mp = GetMousePosition();
    const bool anyPopupOpen = rendererPopup.IsOpen() || shadingTypePopup.IsOpen() || moduleSettingsPopupOpen;

    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    ProjectSettings& settings = Project::Get().GetSettings();

    DrawText("Rendering", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;

    DrawText("Renderer", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle rendererRow = {fx, fy, fw, 20};
    DrawRectangleRec(rendererRow, theme.fieldBg);
    DrawRectangleLinesEx(rendererRow, 1, theme.fieldBorder);
    std::string rendererLabel = settings.renderer == GameRenderer::Software
        ? "Software (CPU, no GPU required)" : "Hardware (OpenGL)";
    DrawText(rendererLabel.c_str(), (int)rendererRow.x + 6, (int)rendererRow.y + 4, 12, theme.textPrimary);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, rendererRow) && !anyPopupOpen) {
        rendererPopup.Open({rendererRow.x, rendererRow.y + rendererRow.height}, fw, {
            {"Hardware (OpenGL)", true, ""},
            {"Software (CPU, no GPU required)", true, ""},
        });
    }
    fy += 20;
    DrawText("Only affects packaged games; the editor always uses Hardware.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;
    int rendererChoice = 0;
    if (rendererPopup.Render(rendererChoice)) {
        settings.renderer = rendererChoice == 1 ? GameRenderer::Software : GameRenderer::Hardware;
    }

    DrawText("Shading Type", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle shadingRow = {fx, fy, fw, 20};
    DrawRectangleRec(shadingRow, theme.fieldBg);
    DrawRectangleLinesEx(shadingRow, 1, theme.fieldBorder);

    shadingOptionIds.clear();
    std::vector<ChoiceOption> shadingChoices;
    for (const ShadingTechnique& option : ShadingTechniqueRegistry::Get().GetAllOptions()) {
        shadingOptionIds.push_back(option.id);
        shadingChoices.push_back({option.displayName, true, ""});
    }

    const std::string& currentShadingId = RenderSettings::Get().GetShadingType();
    std::string shadingLabel = "Unlit";
    for (size_t i = 0; i < shadingOptionIds.size(); i++) {
        if (shadingOptionIds[i] == currentShadingId) {
            shadingLabel = shadingChoices[i].label;
            break;
        }
    }
    DrawText(shadingLabel.c_str(), (int)shadingRow.x + 6, (int)shadingRow.y + 4, 12, theme.textPrimary);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, shadingRow) && !anyPopupOpen) {
        shadingTypePopup.Open({shadingRow.x, shadingRow.y + shadingRow.height}, fw, shadingChoices);
    }
    fy += 20;
    DrawText("Unlit runs no lighting or shadow pass at all, the cheapest option. Other options come from enabled shadow modules.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;
    int shadingChoice = 0;
    if (shadingTypePopup.Render(shadingChoice) && shadingChoice >= 0 && shadingChoice < (int)shadingOptionIds.size()) {
        RenderSettings::Get().SetShadingType(shadingOptionIds[shadingChoice]);
    }

    DrawText("Render Scale", (int)fx, (int)fy, 11, theme.textSecondary);
    fy += 14;
    Rectangle scaleRow = {fx, fy, 100.0f, 20};
    if (!renderScaleChrome) {
        renderScaleChrome = new Widget();
        auto* root = new WidgetElement();
        renderScaleChrome->SetRoot(root);
        renderScaleField = new TextElement();
        renderScaleField->editable = true;
        renderScaleField->color = UITheme::Get().textPrimary;
        renderScaleField->numericOnly = true;
        renderScaleField->fontSize = 12.0f;
        renderScaleField->backgroundColor = theme.fieldBg;
        renderScaleField->borderColor = theme.fieldBorder;
        renderScaleField->editingBorderColor = theme.accent;
        renderScaleField->onTextCommitted = [this](const std::string& text) {
            float pct = (float)atof(text.c_str());
            if (pct < 10.0f) pct = 10.0f;
            if (pct > 400.0f) pct = 400.0f;
            RenderSettings::Get().SetRenderScale(pct / 100.0f);
        };
        root->AddChild(renderScaleField);
    }
    if (!renderScaleField->isEditing) {
        snprintf(renderScaleBuf, sizeof(renderScaleBuf), "%.2f", RenderSettings::Get().GetRenderScale() * 100.0f);
        renderScaleField->text = renderScaleBuf;
    }
    renderScaleField->size = { scaleRow.width, scaleRow.height };
    renderScaleField->offset = { scaleRow.x, scaleRow.y };
    float dt = GetFrameTime();
    renderScaleChrome->Tick(dt, {0, 0, area.width + area.x, area.height + area.y}, 1.0f);
    WidgetInput::ProcessInput(renderScaleChrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    renderScaleChrome->Draw({0, 0, area.width + area.x, area.height + area.y}, 1.0f);
    DrawText("%", (int)scaleRow.x + 106, (int)scaleRow.y + 4, 12, theme.textSecondary);
    fy += 20;
    DrawText("Percentage of the window resolution the 3D scene renders at, upscaled with nearest-neighbor.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 24;

    const ShadingTechnique* activeTechnique = ShadingTechniqueRegistry::Get().FindAvailable(currentShadingId);
    moduleSettingsPopupOpen = false;
    if (activeTechnique && activeTechnique->renderSettings) {
        const float sectionPadding = 10.0f;
        float sectionStartY = fy;
        Rectangle sectionBg = {
            fx - sectionPadding, sectionStartY - sectionPadding,
            fw + sectionPadding * 2.0f, moduleSettingsSectionHeight + sectionPadding * 2.0f
        };
        DrawRectangleRec(sectionBg, ColorBrightness(theme.panelBg, -0.12f));

        ModuleSettingsResult result = activeTechnique->renderSettings(fx, fy, fw, activeField, anyPopupOpen);
        fy = result.nextY;
        moduleSettingsPopupOpen = result.popupOpen;
        moduleSettingsSectionHeight = fy - sectionStartY;
        fy += sectionPadding;
    } else {
        moduleSettingsSectionHeight = 0.0f;
    }
}

void ProjectSettingsTab::RenderSaveFilesCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    DrawText("Save Files", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;
    DrawText("Named save files variables and component fields can be assigned to.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 18;

    const std::vector<std::string>& saveFiles = NamedListRegistry::Get().GetList(SaveFileRegistry::Category());
    std::string removeName;
    for (const std::string& saveFileName : saveFiles) {
        Rectangle nameCol = {fx, fy, fw - 130, 20};
        Rectangle encRow  = {fx + fw - 128, fy, 18, 18};
        Rectangle delBtn  = {fx + fw - 20, fy, 20, 20};

        DrawRectangleRec(nameCol, theme.fieldBg);
        DrawRectangleLinesEx(nameCol, 1, theme.fieldBorder);
        DrawText(saveFileName.c_str(), (int)nameCol.x + 6, (int)nameCol.y + 4, 12, theme.textPrimary);

        bool encrypted = SaveFileRegistry::Get().IsEncrypted(saveFileName);
        if (InlineBoolBox(encRow, encrypted)) {
            SaveFileRegistry::Get().SetEncrypted(saveFileName, encrypted);
        }
        DrawText("Enc", (int)encRow.x + 22, (int)encRow.y + 2, 10, theme.textSecondary);

        if (InlineButton(delBtn, "x")) removeName = saveFileName;

        fy += 22;
    }
    if (!removeName.empty()) NamedListRegistry::Get().RemoveEntry(SaveFileRegistry::Category(), removeName);

    Rectangle newNameRow = {fx, fy, fw - 60, 20};
    Rectangle addBtn     = {fx + fw - 56, fy, 56, 20};
    if (!newSaveNameChrome) {
        newSaveNameChrome = new Widget();
        auto* root = new WidgetElement();
        newSaveNameChrome->SetRoot(root);
        newSaveNameField = new TextElement();
        newSaveNameField->editable = true;
        newSaveNameField->color = UITheme::Get().textPrimary;
        newSaveNameField->fontSize = 12.0f;
        newSaveNameField->placeholder = "New save file name";
        newSaveNameField->backgroundColor = theme.fieldBg;
        newSaveNameField->borderColor = theme.fieldBorder;
        newSaveNameField->editingBorderColor = theme.accent;
        newSaveNameField->onTextChanged = [this](const std::string& text) { newSaveFileName = text; };
        root->AddChild(newSaveNameField);
    }
    newSaveNameField->size = { newNameRow.width, newNameRow.height };
    newSaveNameField->offset = { newNameRow.x, newNameRow.y };
    float dt2 = GetFrameTime();
    newSaveNameChrome->Tick(dt2, {0, 0, area.width + area.x, area.height + area.y}, 1.0f);
    WidgetInput::ProcessInput(newSaveNameChrome, WidgetInput::kEditorDevice, dt2, GetMousePosition(), 1.0f);
    newSaveNameChrome->Draw({0, 0, area.width + area.x, area.height + area.y}, 1.0f);
    if (InlineButton(addBtn, "+ Add") && !newSaveFileName.empty()) {
        NamedListRegistry::Get().AddEntry(SaveFileRegistry::Category(), newSaveFileName);
        newSaveFileName.clear();
        newSaveNameField->text.clear();
    }
    fy += 30;

    RenderMigrationSection(area, fx, fy, fw);
}

void ProjectSettingsTab::RenderAudioCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    const Rectangle view = area;
    const bool mouseInView = CheckCollisionPointRec(GetMousePosition(), view);
    if (mouseInView && !effectPopup.IsOpen() && !WidgetInput::IsMouseBlocked()) audioScroll -= GetMouseWheelMove() * 48.0f;
    audioScroll = std::clamp(audioScroll, 0.0f, std::max(0.0f, audioContentHeight - view.height + 16.0f));
    area.y -= audioScroll;
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    WidgetInput::SetMouseBlockedOverride(!mouseInView);

    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    DrawText("Audio Buses", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;
    DrawText("Sounds and sequences play through a bus. Games can change a bus volume at runtime.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 18;

    Rectangle masterCol = {fx, fy, fw, 20};
    DrawRectangleRec(masterCol, theme.fieldBg);
    DrawRectangleLinesEx(masterCol, 1, theme.fieldBorder);
    DrawText(AudioBusRegistry::MasterName(), (int)masterCol.x + 6, (int)masterCol.y + 4, 12, theme.textSecondary);
    DrawText("always present", (int)(masterCol.x + masterCol.width - 92), (int)masterCol.y + 5, 10, theme.textSecondary);
    fy += 22;
    fy = RenderBusEffectChips(fx, fy, fw, AudioBusRegistry::MasterName());

    std::string removeName;
    for (const std::string& busName : AudioBusRegistry::Get().CustomNames()) {
        Rectangle nameCol = {fx, fy, fw - 26, 20};
        Rectangle delBtn  = {fx + fw - 20, fy, 20, 20};
        DrawRectangleRec(nameCol, theme.fieldBg);
        DrawRectangleLinesEx(nameCol, 1, theme.fieldBorder);
        DrawText(busName.c_str(), (int)nameCol.x + 6, (int)nameCol.y + 4, 12, theme.textPrimary);
        if (InlineButton(delBtn, "x") && !effectPopup.IsOpen()) removeName = busName;
        fy += 22;
        fy = RenderBusEffectChips(fx, fy, fw, busName);
    }
    if (!removeName.empty()) AudioBusRegistry::Get().Remove(removeName);

    Rectangle newNameRow = {fx, fy, fw - 60, 20};
    Rectangle addBtn     = {fx + fw - 56, fy, 56, 20};
    if (!newBusChrome) {
        newBusChrome = new Widget();
        auto* root = new WidgetElement();
        newBusChrome->SetRoot(root);
        newBusField = new TextElement();
        newBusField->editable = true;
        newBusField->color = UITheme::Get().textPrimary;
        newBusField->fontSize = 12.0f;
        newBusField->placeholder = "New bus name";
        newBusField->backgroundColor = theme.fieldBg;
        newBusField->borderColor = theme.fieldBorder;
        newBusField->editingBorderColor = theme.accent;
        newBusField->onTextChanged = [this](const std::string& text) { newBusName = text; };
        root->AddChild(newBusField);
    }
    newBusField->size = { newNameRow.width, newNameRow.height };
    newBusField->offset = CheckCollisionRecs(newNameRow, view) ? Vector2{ newNameRow.x, newNameRow.y } : Vector2{ -2000.0f, -2000.0f };
    float dt = GetFrameTime();
    const Rectangle chromeBounds = { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
    newBusChrome->Tick(dt, chromeBounds, 1.0f);
    WidgetInput::ProcessInput(newBusChrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    newBusChrome->Draw(chromeBounds, 1.0f);
    if (InlineButton(addBtn, "+ Add") && !newBusName.empty()) {
        if (AudioBusRegistry::Get().Add(newBusName)) {
            newBusName.clear();
            newBusField->text.clear();
        }
    }
    fy += 36.0f;

    const float sectionWidth = area.width - 32.0f > 760.0f ? 760.0f : area.width - 32.0f;
    fy = RenderAudioEffectsSection(fx, fy, sectionWidth, view);
    fy = RenderAttenuationSection(fx, fy + 10.0f, sectionWidth, view);

    int picked = -1;
    if (effectPopup.Render(picked)) {
        AudioEffectRegistry& registry = AudioEffectRegistry::Get();
        const std::vector<AudioEffectTypeInfo>& types = AudioEffectTypes::All();
        if (effectPopupMode == EffectPopupMode::BusAdd && picked >= 0 && (size_t)picked < effectPopupValues.size()) {
            std::vector<std::string> list = registry.BusEffects(effectPopupBus);
            list.push_back(effectPopupValues[(size_t)picked]);
            registry.SetBusEffects(effectPopupBus, list);
        } else if (effectPopupMode == EffectPopupMode::NewType && picked >= 0 && picked < (int)types.size()) {
            newEffectType = picked;
        } else if (effectPopupMode == EffectPopupMode::ParamChoice && picked >= 0 && !selectedEffect.empty()) {
            registry.SetParam(selectedEffect, effectPopupParam, (float)picked);
        } else if (effectPopupMode == EffectPopupMode::AttenuationChoice && picked >= 0 && !selectedAttenuation.empty()) {
            AudioAttenuationRegistry::Get().SetValue(selectedAttenuation, effectPopupParam, (float)picked);
        } else if (effectPopupMode == EffectPopupMode::AttenuationEffect && picked >= 0 && !selectedAttenuation.empty()) {
            AudioAttenuationRegistry::Get().SetText(selectedAttenuation, effectPopupParam, picked == 0 || (size_t)picked > effectPopupValues.size() ? std::string() : effectPopupValues[(size_t)picked - 1]);
        }
        effectPopupMode = EffectPopupMode::None;
    }

    audioContentHeight = fy - area.y;
    EndScissorMode();
    WidgetInput::SetMouseBlockedOverride(false);
}

float ProjectSettingsTab::RenderBusEffectChips(float fx, float fy, float fw, const std::string& busName) {
    const UIPalette& theme = UITheme::Get();
    AudioEffectRegistry& registry = AudioEffectRegistry::Get();
    const bool popupOpen = effectPopup.IsOpen();
    std::vector<std::string> list = registry.BusEffects(busName);
    const float h = 18.0f;
    const float startX = fx + 64.0f;
    float x = startX;
    float y = fy;
    DrawText("Effects", (int)fx + 8, (int)y + 4, 10, theme.textSecondary);

    int removeIndex = -1, moveFrom = -1, moveTo = -1;
    for (size_t i = 0; i < list.size(); i++) {
        const int tw = MeasureText(list[i].c_str(), 11);
        const float chipW = 14.0f + (float)tw + 12.0f + 14.0f + 14.0f;
        if (x + chipW > fx + fw && x > startX) { x = startX; y += h + 3.0f; }
        const bool known = registry.Find(list[i]) != nullptr;
        Rectangle left = { x, y, 14.0f, h };
        Rectangle body = { x + 14.0f, y, (float)tw + 12.0f, h };
        Rectangle right = { x + 14.0f + body.width, y, 14.0f, h };
        Rectangle del = { right.x + 14.0f, y, 14.0f, h };
        DrawRectangleRec(body, theme.fieldBg);
        DrawRectangleLinesEx(body, 1, theme.fieldBorder);
        DrawText(list[i].c_str(), (int)body.x + 6, (int)y + 3, 11, known ? theme.textPrimary : theme.danger);
        if (InlineButton(left, "<") && !popupOpen && i > 0) { moveFrom = (int)i; moveTo = (int)i - 1; }
        if (InlineButton(right, ">") && !popupOpen && i + 1 < list.size()) { moveFrom = (int)i; moveTo = (int)i + 1; }
        if (InlineButton(del, "x") && !popupOpen) removeIndex = (int)i;
        x += chipW + 4.0f;
    }

    if (x + 22.0f > fx + fw && x > startX) { x = startX; y += h + 3.0f; }
    Rectangle addButton = { x, y, 22.0f, h };
    if (InlineButton(addButton, "+") && !popupOpen) {
        const std::vector<std::string> names = registry.Names();
        effectPopupValues = names;
        std::vector<ChoiceOption> choices;
        for (const std::string& name : names) choices.push_back({ name, true, "" });
        if (choices.empty()) choices.push_back({ "No effects defined yet", false, "Create one on the Audio Effects page" });
        effectPopup.Open({ addButton.x, addButton.y + addButton.height }, 220.0f, choices);
        effectPopupMode = EffectPopupMode::BusAdd;
        effectPopupBus = busName;
    }

    if (removeIndex >= 0) {
        list.erase(list.begin() + removeIndex);
        registry.SetBusEffects(busName, list);
    } else if (moveFrom >= 0) {
        std::swap(list[(size_t)moveFrom], list[(size_t)moveTo]);
        registry.SetBusEffects(busName, list);
    }
    return y + h + 6.0f;
}

float ProjectSettingsTab::RenderAttenuationSection(float fx, float fy, float fw, Rectangle view) {
    const UIPalette& theme = UITheme::Get();
    AudioAttenuationRegistry& registry = AudioAttenuationRegistry::Get();
    const bool popupOpen = effectPopup.IsOpen();
    const Vector2 mp = GetMousePosition();
    const float listW = 210.0f;
    const float px = fx + listW + 24.0f;
    const float control = px + 190.0f;

    DrawText("Attenuations", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24.0f;
    DrawText("Control how sounds fade with distance, pan in 3D and get muffled by walls. Assign them on audio components and Play Sound.", (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 22.0f;
    const float top = fy;
    float paramsBottom = top;

    std::vector<std::string> names = registry.Names();
    if (!selectedAttenuation.empty() && !registry.Find(selectedAttenuation)) selectedAttenuation.clear();
    if (selectedAttenuation.empty() && !names.empty()) selectedAttenuation = names[0];

    const float listHeight = names.empty() ? 20.0f : (float)names.size() * 24.0f;
    Rectangle newNameRect = { fx, top + listHeight + 6.0f + 14.0f, listW - 60.0f, 20.0f };
    Rectangle addButton = { fx + listW - 56.0f, newNameRect.y, 56.0f, 20.0f };
    Rectangle renameRect = { px, top + 14.0f, 240.0f, 20.0f };

    if (!attenuationChrome) {
        attenuationChrome = new Widget();
        auto* root = new WidgetElement();
        attenuationChrome->SetRoot(root);
        newAttenuationField = new TextElement();
        newAttenuationField->editable = true;
        newAttenuationField->color = UITheme::Get().textPrimary;
        newAttenuationField->fontSize = 12.0f;
        newAttenuationField->placeholder = "Name (optional)";
        newAttenuationField->backgroundColor = theme.fieldBg;
        newAttenuationField->borderColor = theme.fieldBorder;
        newAttenuationField->editingBorderColor = theme.accent;
        newAttenuationField->onTextChanged = [this](const std::string& text) { newAttenuationName = text; };
        root->AddChild(newAttenuationField);
        renameAttenuationField = new TextElement();
        renameAttenuationField->editable = true;
        renameAttenuationField->color = UITheme::Get().textPrimary;
        renameAttenuationField->fontSize = 12.0f;
        renameAttenuationField->backgroundColor = theme.fieldBg;
        renameAttenuationField->borderColor = theme.fieldBorder;
        renameAttenuationField->editingBorderColor = theme.accent;
        renameAttenuationField->onTextCommitted = [this](const std::string& text) {
            AudioAttenuationRegistry& live = AudioAttenuationRegistry::Get();
            if (!selectedAttenuation.empty() && text != selectedAttenuation && live.Rename(selectedAttenuation, text)) selectedAttenuation = text;
            else attenuationRenameBound.clear();
        };
        root->AddChild(renameAttenuationField);
    }
    if (attenuationRenameBound != selectedAttenuation) {
        renameAttenuationField->text = selectedAttenuation;
        attenuationRenameBound = selectedAttenuation;
    }
    const bool haveSelection = !selectedAttenuation.empty();
    newAttenuationField->size = { newNameRect.width, newNameRect.height };
    newAttenuationField->offset = CheckCollisionRecs(newNameRect, view) ? Vector2{ newNameRect.x, newNameRect.y } : Vector2{ -2000.0f, -2000.0f };
    renameAttenuationField->size = { renameRect.width, renameRect.height };
    renameAttenuationField->offset = haveSelection && CheckCollisionRecs(renameRect, view) ? Vector2{ renameRect.x, renameRect.y } : Vector2{ -2000.0f, -2000.0f };
    {
        float dt = GetFrameTime();
        const Rectangle bounds = { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
        attenuationChrome->Tick(dt, bounds, 1.0f);
        WidgetInput::ProcessInput(attenuationChrome, WidgetInput::kEditorDevice, dt, mp, 1.0f);
        attenuationChrome->Draw(bounds, 1.0f);
    }

    std::string removeName;
    float ly = top;
    if (names.empty()) DrawText("No attenuations yet", (int)fx + 4, (int)ly + 4, 11, theme.textSecondary);
    for (const std::string& name : names) {
        Rectangle row = { fx, ly, listW - 24.0f, 22.0f };
        Rectangle del = { fx + listW - 20.0f, ly, 20.0f, 22.0f };
        const bool selected = name == selectedAttenuation;
        const bool hovered = !popupOpen && !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mp, row);
        DrawRectangleRec(row, selected ? Fade(theme.accent, 0.35f) : (hovered ? theme.surfaceHover : theme.fieldBg));
        DrawRectangleLinesEx(row, 1, selected ? theme.accent : theme.fieldBorder);
        DrawText(name.c_str(), (int)row.x + 6, (int)row.y + 5, 12, theme.textPrimary);
        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) selectedAttenuation = name;
        if (InlineButton(del, "x") && !popupOpen) removeName = name;
        ly += 24.0f;
    }
    DrawText("New attenuation", (int)fx, (int)(newNameRect.y - 14.0f), 11, theme.textSecondary);
    if (InlineButton(addButton, "+ Add") && !popupOpen) {
        std::string name = newAttenuationName;
        if (name.empty()) {
            name = "Attenuation";
            for (int n = 2; registry.Find(name); n++) name = "Attenuation " + std::to_string(n);
        }
        if (registry.Add(name)) {
            selectedAttenuation = name;
            newAttenuationName.clear();
            newAttenuationField->text.clear();
        }
    }
    if (!removeName.empty()) registry.Remove(removeName);

    const AudioAttenuationDef* def = haveSelection ? registry.Find(selectedAttenuation) : nullptr;
    if (def) {
        DrawText("Name", (int)px, (int)top, 11, theme.textSecondary);
        DrawText("Renaming does not update components that already use it.", (int)(px + 250.0f), (int)(top + 18.0f), 10, theme.textSecondary);
        float py = top + 14.0f + 32.0f;
        const AudioAttenuationSettings settings = AudioAttenuationSchema::MakeSettings(*def);
        std::string section;
        for (const AttenuationParamDef& param : AudioAttenuationSchema::All()) {
            if ((param.id == "curve" || param.id == "min_distance" || param.id == "max_distance") && !settings.distanceEnabled) continue;
            if ((param.id == "spatial_blend" || param.id == "pan_strength") && !settings.spatialization) continue;
            if (param.section == "Occlusion" && param.id != "occlusion" && !settings.occlusion) continue;
            if (param.section != section) {
                section = param.section;
                py += section == "Volume" ? 0.0f : 6.0f;
                DrawText(section.c_str(), (int)px, (int)py, 12, theme.sectionHeader);
                py += 20.0f;
            }
            DrawText(param.label.c_str(), (int)px, (int)py + 4, 11, theme.textPrimary);
            const std::string paramId = param.id;
            switch (param.kind) {
                case AttenuationParamKind::Bool: {
                    bool flag = AudioAttenuationSchema::ValueOf(*def, param) >= 0.5f;
                    if (InlineBoolBox({ control, py + 2.0f, 16.0f, 16.0f }, flag) && !popupOpen) registry.SetValue(selectedAttenuation, paramId, flag ? 1.0f : 0.0f);
                    break;
                }
                case AttenuationParamKind::Float: {
                    AudioEffectParamDef slider;
                    slider.minValue = param.minValue;
                    slider.maxValue = (param.id == "min_distance" || param.id == "max_distance") ? 20000.0f : param.maxValue;
                    slider.defaultValue = param.defaultValue;
                    slider.unit = param.unit;
                    float value = AudioAttenuationSchema::ValueOf(*def, param);
                    Rectangle track = { control, py + 4.0f, 220.0f, 12.0f };
                    bool released = false;
                    if (EffectSlider(track, value, slider, "att." + selectedAttenuation + "." + paramId, activeEffectSlider, popupOpen, released)) {
                        registry.SetValue(selectedAttenuation, paramId, value, false);
                    }
                    if (released) registry.Save();
                    DrawText(FormatEffectValue(slider, value).c_str(), (int)(track.x + track.width + 12.0f), (int)py + 4, 11, theme.textSecondary);
                    break;
                }
                case AttenuationParamKind::Choice: {
                    Rectangle box = { control, py, 160.0f, 20.0f };
                    DrawRectangleRec(box, theme.fieldBg);
                    DrawRectangleLinesEx(box, 1, theme.fieldBorder);
                    const int index = std::clamp((int)AudioAttenuationSchema::ValueOf(*def, param), 0, (int)param.choices.size() - 1);
                    DrawText(param.choices[(size_t)index].c_str(), (int)box.x + 6, (int)box.y + 4, 12, theme.textPrimary);
                    if (!popupOpen && !WidgetInput::IsMouseBlocked() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, box)) {
                        std::vector<ChoiceOption> choices;
                        for (const std::string& choice : param.choices) choices.push_back({ choice, true, "" });
                        effectPopup.Open({ box.x, box.y + box.height }, box.width, choices);
                        effectPopupMode = EffectPopupMode::AttenuationChoice;
                        effectPopupParam = paramId;
                    }
                    break;
                }
                case AttenuationParamKind::EffectName: {
                    Rectangle box = { control, py, 160.0f, 20.0f };
                    const std::string current = AudioAttenuationSchema::TextOf(*def, param);
                    DrawRectangleRec(box, theme.fieldBg);
                    DrawRectangleLinesEx(box, 1, theme.fieldBorder);
                    DrawText(current.empty() ? "None" : current.c_str(), (int)box.x + 6, (int)box.y + 4, 12, theme.textPrimary);
                    if (!popupOpen && !WidgetInput::IsMouseBlocked() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, box)) {
                        effectPopupValues = AudioEffectRegistry::Get().Names();
                        std::vector<ChoiceOption> choices = { { "None", true, "" } };
                        for (const std::string& effect : effectPopupValues) choices.push_back({ effect, true, "" });
                        effectPopup.Open({ box.x, box.y + box.height }, box.width, choices);
                        effectPopupMode = EffectPopupMode::AttenuationEffect;
                        effectPopupParam = paramId;
                    }
                    break;
                }
                case AttenuationParamKind::LayerMask: {
                    uint32_t mask = CollisionLayers::ParseMask(AudioAttenuationSchema::TextOf(*def, param));
                    float bx = control;
                    float by = py + 2.0f;
                    for (int layerIndex : CollisionLayers::UsedIndices()) {
                        const std::string layerName = CollisionLayers::NameAt(layerIndex);
                        const float width = 22.0f + (float)MeasureText(layerName.c_str(), 11) + 12.0f;
                        if (bx + width > px + fw && bx > control) { bx = control; by += 20.0f; py += 20.0f; }
                        bool on = (mask & CollisionLayers::Bit(layerIndex)) != 0;
                        if (InlineBoolBox({ bx, by, 16.0f, 16.0f }, on) && !popupOpen) {
                            mask = on ? (mask | CollisionLayers::Bit(layerIndex)) : (mask & ~CollisionLayers::Bit(layerIndex));
                            registry.SetText(selectedAttenuation, paramId, CollisionLayers::MaskToString(mask));
                        }
                        DrawText(layerName.c_str(), (int)bx + 22, (int)by + 2, 11, theme.textPrimary);
                        bx += width;
                    }
                    break;
                }
            }
            py += 24.0f;
        }
        paramsBottom = py;
    }

    (void)fw;
    return std::max(paramsBottom, addButton.y + addButton.height) + 20.0f;
}

float ProjectSettingsTab::RenderAudioEffectsSection(float fx, float fy, float fw, Rectangle view) {
    const UIPalette& theme = UITheme::Get();
    AudioEffectRegistry& registry = AudioEffectRegistry::Get();
    const bool popupOpen = effectPopup.IsOpen();
    const Vector2 mp = GetMousePosition();

    const float listW = 210.0f;
    const float px = fx + listW + 24.0f;

    DrawText("Audio Effects", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24.0f;
    DrawText("Define effects here, then add them to buses above or to audio components in their details panel. Edits are heard immediately.", (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 22.0f;
    const float top = fy;
    float paramsBottom = top;

    std::vector<std::string> names = registry.Names();
    if (!selectedEffect.empty() && !registry.Find(selectedEffect)) selectedEffect.clear();
    if (selectedEffect.empty() && !names.empty()) selectedEffect = names[0];

    const std::vector<AudioEffectTypeInfo>& types = AudioEffectTypes::All();
    newEffectType = std::clamp(newEffectType, 0, (int)types.size() - 1);

    const float listHeight = names.empty() ? 20.0f : (float)names.size() * 24.0f;
    Rectangle newNameRect = { fx, top + listHeight + 6.0f + 14.0f, listW, 20.0f };
    Rectangle typeButton = { fx, newNameRect.y + 24.0f, listW - 60.0f, 20.0f };
    Rectangle addButton = { fx + listW - 56.0f, typeButton.y, 56.0f, 20.0f };
    Rectangle renameRect = { px, top + 14.0f, 240.0f, 20.0f };

    if (!effectsChrome) {
        effectsChrome = new Widget();
        auto* root = new WidgetElement();
        effectsChrome->SetRoot(root);
        newEffectField = new TextElement();
        newEffectField->editable = true;
        newEffectField->color = UITheme::Get().textPrimary;
        newEffectField->fontSize = 12.0f;
        newEffectField->placeholder = "Name (optional)";
        newEffectField->backgroundColor = theme.fieldBg;
        newEffectField->borderColor = theme.fieldBorder;
        newEffectField->editingBorderColor = theme.accent;
        newEffectField->onTextChanged = [this](const std::string& text) { newEffectName = text; };
        root->AddChild(newEffectField);
        renameEffectField = new TextElement();
        renameEffectField->editable = true;
        renameEffectField->color = UITheme::Get().textPrimary;
        renameEffectField->fontSize = 12.0f;
        renameEffectField->backgroundColor = theme.fieldBg;
        renameEffectField->borderColor = theme.fieldBorder;
        renameEffectField->editingBorderColor = theme.accent;
        renameEffectField->onTextCommitted = [this](const std::string& text) {
            AudioEffectRegistry& reg = AudioEffectRegistry::Get();
            if (!selectedEffect.empty() && text != selectedEffect && reg.Rename(selectedEffect, text)) selectedEffect = text;
            else renameBound.clear();
        };
        root->AddChild(renameEffectField);
    }
    if (renameBound != selectedEffect) {
        renameEffectField->text = selectedEffect;
        renameBound = selectedEffect;
    }
    newEffectField->size = { newNameRect.width, newNameRect.height };
    newEffectField->offset = CheckCollisionRecs(newNameRect, view) ? Vector2{ newNameRect.x, newNameRect.y } : Vector2{ -2000.0f, -2000.0f };
    const bool haveSelection = !selectedEffect.empty();
    renameEffectField->size = { renameRect.width, renameRect.height };
    renameEffectField->offset = haveSelection && CheckCollisionRecs(renameRect, view) ? Vector2{ renameRect.x, renameRect.y } : Vector2{ -2000.0f, -2000.0f };
    {
        float dt = GetFrameTime();
        const Rectangle bounds = { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
        effectsChrome->Tick(dt, bounds, 1.0f);
        WidgetInput::ProcessInput(effectsChrome, WidgetInput::kEditorDevice, dt, mp, 1.0f);
        effectsChrome->Draw(bounds, 1.0f);
    }

    std::string removeName;
    float ly = top;
    if (names.empty()) {
        DrawText("No effects yet", (int)fx + 4, (int)ly + 4, 11, theme.textSecondary);
    }
    for (const std::string& name : names) {
        const AudioEffectDef* def = registry.Find(name);
        Rectangle row = { fx, ly, listW - 24.0f, 22.0f };
        Rectangle del = { fx + listW - 20.0f, ly, 20.0f, 22.0f };
        const bool selected = name == selectedEffect;
        const bool hovered = !popupOpen && !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mp, row);
        DrawRectangleRec(row, selected ? Fade(theme.accent, 0.35f) : (hovered ? theme.surfaceHover : theme.fieldBg));
        DrawRectangleLinesEx(row, 1, selected ? theme.accent : theme.fieldBorder);
        DrawText(name.c_str(), (int)row.x + 6, (int)row.y + 5, 12, theme.textPrimary);
        const char* typeText = def ? def->type.c_str() : "?";
        DrawText(typeText, (int)(row.x + row.width - (float)MeasureText(typeText, 10) - 6.0f), (int)row.y + 6, 10, theme.textSecondary);
        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) selectedEffect = name;
        if (InlineButton(del, "x") && !popupOpen) removeName = name;
        ly += 24.0f;
    }

    DrawText("New effect", (int)fx, (int)(newNameRect.y - 14.0f), 11, theme.textSecondary);
    Rectangle typeBox = typeButton;
    DrawRectangleRec(typeBox, theme.fieldBg);
    DrawRectangleLinesEx(typeBox, 1, theme.fieldBorder);
    DrawText(types[(size_t)newEffectType].displayName.c_str(), (int)typeBox.x + 6, (int)typeBox.y + 4, 12, theme.textPrimary);
    if (!popupOpen && !WidgetInput::IsMouseBlocked() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, typeBox)) {
        std::vector<ChoiceOption> choices;
        for (const AudioEffectTypeInfo& info : types) choices.push_back({ info.displayName, true, "" });
        effectPopup.Open({ typeBox.x, typeBox.y + typeBox.height }, listW, choices);
        effectPopupMode = EffectPopupMode::NewType;
    }
    if (InlineButton(addButton, "+ Add") && !popupOpen) {
        const std::string& typeName = types[(size_t)newEffectType].type;
        std::string name = newEffectName;
        if (name.empty()) {
            const std::string base = types[(size_t)newEffectType].displayName;
            name = base;
            for (int n = 2; registry.Find(name); n++) name = base + " " + std::to_string(n);
        }
        if (registry.Add(name, typeName)) {
            selectedEffect = name;
            newEffectName.clear();
            newEffectField->text.clear();
        }
    }

    if (!removeName.empty()) registry.Remove(removeName);

    if (haveSelection) {
        const AudioEffectDef* def = registry.Find(selectedEffect);
        const AudioEffectTypeInfo* info = def ? AudioEffectTypes::Find(def->type) : nullptr;
        DrawText("Name", (int)px, (int)top, 11, theme.textSecondary);
        float py = top + 14.0f + 28.0f;
        if (!def || !info) {
            DrawText("This effect has an unknown type and is ignored at runtime.", (int)px, (int)py, 11, theme.danger);
        } else {
            DrawText((info->displayName + " parameters").c_str(), (int)px, (int)py, 12, theme.sectionHeader);
            py += 22.0f;
            for (const AudioEffectParamDef& param : info->params) {
                float value = AudioEffectRegistry::ParamValue(*def, param.id);
                DrawText(param.label.c_str(), (int)px, (int)py + 4, 11, theme.textPrimary);
                if (!param.choices.empty()) {
                    Rectangle box = { px + 120.0f, py, 160.0f, 20.0f };
                    DrawRectangleRec(box, theme.fieldBg);
                    DrawRectangleLinesEx(box, 1, theme.fieldBorder);
                    DrawText(FormatEffectValue(param, value).c_str(), (int)box.x + 6, (int)box.y + 4, 12, theme.textPrimary);
                    if (!popupOpen && !WidgetInput::IsMouseBlocked() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, box)) {
                        std::vector<ChoiceOption> choices;
                        for (const std::string& choice : param.choices) choices.push_back({ choice, true, "" });
                        effectPopup.Open({ box.x, box.y + box.height }, box.width, choices);
                        effectPopupMode = EffectPopupMode::ParamChoice;
                        effectPopupParam = param.id;
                    }
                } else {
                    Rectangle track = { px + 120.0f, py + 4.0f, 220.0f, 12.0f };
                    bool released = false;
                    if (EffectSlider(track, value, param, selectedEffect + "." + param.id, activeEffectSlider, popupOpen, released)) {
                        registry.SetParam(selectedEffect, param.id, value, false);
                    }
                    if (released) registry.Save();
                    DrawText(FormatEffectValue(param, value).c_str(), (int)(track.x + track.width + 12.0f), (int)py + 4, 11, theme.textSecondary);
                }
                py += 24.0f;
            }
            DrawText("Drag to change, right-click a slider to reset it.", (int)px, (int)py + 6, 10, theme.textSecondary);
            paramsBottom = py + 24.0f;
        }
    }

    (void)fw;
    return std::max(paramsBottom, addButton.y + addButton.height) + 20.0f;
}

void ProjectSettingsTab::RebuildLayerFields() {
    const UIPalette& theme = UITheme::Get();
    if (!layerChrome) {
        layerChrome = new Widget();
        layerChrome->SetRoot(new WidgetElement());
    }
    layerChrome->rootElement->ClearChildren();
    layerFields.clear();
    layerFieldIndices = CollisionLayers::UsedIndices();
    for (int index : layerFieldIndices) {
        auto* field = new TextElement();
        field->editable = true;
        field->color = UITheme::Get().textPrimary;
        field->fontSize = 12.0f;
        field->backgroundColor = theme.fieldBg;
        field->borderColor = theme.fieldBorder;
        field->editingBorderColor = theme.accent;
        field->text = CollisionLayers::NameAt(index);
        field->onTextChanged = [index](const std::string& text) {
            if (CollisionLayers::Rename(index, text)) CollisionLayers::Save();
        };
        layerChrome->rootElement->AddChild(field);
        layerFields.push_back(field);
    }
}

void ProjectSettingsTab::RenderCollisionLayersCategory(Rectangle area) {
    const UIPalette& theme = UITheme::Get();
    float fx = area.x + 16;
    float fy = area.y + 16;
    float fw = area.width - 32 > 640.0f ? 640.0f : area.width - 32;

    DrawText("Collision Layers", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;
    DrawText("A layer is what a collider is. The same names are the channels trace nodes pick from.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 14;
    DrawText("Colliders choose their layer and which layers they collide with. Slot 0 cannot be removed.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 22;

    if (!layerChrome || layerFieldIndices != CollisionLayers::UsedIndices()) RebuildLayerFields();

    int removeIndex = -1;
    for (size_t i = 0; i < layerFieldIndices.size(); i++) {
        int index = layerFieldIndices[i];
        DrawText(TextFormat("%d", index), (int)fx, (int)fy + 4, 12, theme.textSecondary);
        layerFields[i]->size = { fw - 70, 20 };
        layerFields[i]->offset = { fx + 28, fy };
        if (index > 0 && InlineButton({fx + fw - 20, fy, 20, 20}, "x")) removeIndex = index;
        fy += 24;
    }

    float dt = GetFrameTime();
    Rectangle chromeArea = {0, 0, area.width + area.x, area.height + area.y};
    layerChrome->Tick(dt, chromeArea, 1.0f);
    WidgetInput::ProcessInput(layerChrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    layerChrome->Draw(chromeArea, 1.0f);

    if (removeIndex >= 0 && CollisionLayers::Remove(removeIndex)) {
        CollisionLayers::Save();
        RebuildLayerFields();
    }

    fy += 6;
    Rectangle newRow = {fx + 28, fy, fw - 28 - 60, 20};
    Rectangle addBtn = {fx + fw - 56, fy, 56, 20};
    if (!newLayerChrome) {
        newLayerChrome = new Widget();
        auto* root = new WidgetElement();
        newLayerChrome->SetRoot(root);
        newLayerField = new TextElement();
        newLayerField->editable = true;
        newLayerField->color = UITheme::Get().textPrimary;
        newLayerField->fontSize = 12.0f;
        newLayerField->placeholder = "New layer name";
        newLayerField->backgroundColor = theme.fieldBg;
        newLayerField->borderColor = theme.fieldBorder;
        newLayerField->editingBorderColor = theme.accent;
        newLayerField->onTextChanged = [this](const std::string& text) { newLayerName = text; };
        root->AddChild(newLayerField);
    }
    newLayerField->size = { newRow.width, newRow.height };
    newLayerField->offset = { newRow.x, newRow.y };
    newLayerChrome->Tick(dt, chromeArea, 1.0f);
    WidgetInput::ProcessInput(newLayerChrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    newLayerChrome->Draw(chromeArea, 1.0f);
    if (InlineButton(addBtn, "+ Add") && !newLayerName.empty()) {
        if (CollisionLayers::Add(newLayerName) >= 0) {
            CollisionLayers::Save();
            newLayerName.clear();
            newLayerField->text.clear();
            RebuildLayerFields();
        }
    }
    fy += 28;
    if (CollisionLayers::UsedIndices().size() >= (size_t)CollisionLayers::kMaxLayers) {
        DrawText("All 32 layer slots are in use.", (int)fx, (int)fy, 10, theme.accent);
    }
}

static const char* MigrationTypeName(SaveMigration::MigrationOp::Type type) {
    switch (type) {
        case SaveMigration::MigrationOp::Type::RenameActor:    return "Rename Actor";
        case SaveMigration::MigrationOp::Type::RenameVariable: return "Rename Variable";
        case SaveMigration::MigrationOp::Type::RenameKey:      return "Rename Key";
        case SaveMigration::MigrationOp::Type::DeleteKey:      return "Delete Key";
    }
    return "";
}

void ProjectSettingsTab::CommitMigrations() {
    SaveMigration::SetSteps(migrationSteps);
    SaveMigration::SetProjectVersion(migrationVersion);
    SaveMigration::Save();
}

void ProjectSettingsTab::RebuildMigrationFields() {
    const UIPalette& theme = UITheme::Get();
    if (!migrationChrome) {
        migrationChrome = new Widget();
        migrationChrome->SetRoot(new WidgetElement());
    }
    migrationChrome->rootElement->ClearChildren();
    migrationFields.clear();
    if (selectedMigrationStep < 0 || selectedMigrationStep >= (int)migrationSteps.size()) return;

    SaveMigration::MigrationStep& step = migrationSteps[selectedMigrationStep];
    for (size_t i = 0; i < step.ops.size(); i++) {
        using OpType = SaveMigration::MigrationOp::Type;
        OpType type = step.ops[i].type;
        const char* placeholders[3] = {
            "Actor",
            type == OpType::RenameActor ? "Old actor name" : (type == OpType::RenameKey || type == OpType::DeleteKey ? "Key" : "Old variable"),
            type == OpType::RenameActor ? "New actor name" : (type == OpType::RenameKey ? "New key" : "New variable"),
        };
        for (int col = 0; col < 3; col++) {
            auto* field = new TextElement();
            field->editable = true;
            field->color = UITheme::Get().textPrimary;
            field->fontSize = 12.0f;
            field->placeholder = placeholders[col];
            field->backgroundColor = theme.fieldBg;
            field->borderColor = theme.fieldBorder;
            field->editingBorderColor = theme.accent;
            field->text = col == 0 ? step.ops[i].actor : (col == 1 ? step.ops[i].oldName : step.ops[i].newName);
            int stepIndex = selectedMigrationStep;
            field->onTextChanged = [this, stepIndex, i, col](const std::string& text) {
                if (stepIndex >= (int)migrationSteps.size() || i >= migrationSteps[stepIndex].ops.size()) return;
                SaveMigration::MigrationOp& op = migrationSteps[stepIndex].ops[i];
                if (col == 0) op.actor = text;
                else if (col == 1) op.oldName = text;
                else op.newName = text;
                CommitMigrations();
            };
            migrationChrome->rootElement->AddChild(field);
            migrationFields.push_back(field);
        }
    }
}

void ProjectSettingsTab::RenderMigrationSection(Rectangle area, float fx, float& fy, float fw) {
    const UIPalette& theme = UITheme::Get();
    using OpType = SaveMigration::MigrationOp::Type;

    if (!migrationsLoaded) {
        migrationSteps = SaveMigration::GetSteps();
        migrationVersion = SaveMigration::GetProjectVersion();
        selectedMigrationStep = migrationSteps.empty() ? -1 : (int)migrationSteps.size() - 1;
        migrationsLoaded = true;
        migrationSignature.clear();
    }

    DrawText("Save Data Version", (int)fx, (int)fy, 14, theme.sectionHeader);
    fy += 24;
    DrawText("Saves older than the current version are migrated when loaded, then rewritten. Keys are actor and variable name based.",
              (int)fx, (int)fy, 10, theme.textSecondary);
    fy += 18;

    DrawText(TextFormat("Current version: %d", migrationVersion), (int)fx, (int)fy + 4, 12, theme.textPrimary);
    if (InlineButton({fx + 150, fy, 100, 20}, "+ Add Step")) {
        SaveMigration::MigrationStep step;
        step.fromVersion = migrationVersion;
        step.toVersion = migrationVersion + 1;
        migrationSteps.push_back(step);
        migrationVersion = step.toVersion;
        selectedMigrationStep = (int)migrationSteps.size() - 1;
        CommitMigrations();
    }
    if (!migrationSteps.empty() && InlineButton({fx + 256, fy, 100, 20}, "Remove Last")) {
        migrationVersion = migrationSteps.back().fromVersion;
        migrationSteps.pop_back();
        if (selectedMigrationStep >= (int)migrationSteps.size()) selectedMigrationStep = (int)migrationSteps.size() - 1;
        CommitMigrations();
    }
    fy += 28;

    std::string warning;
    int expectedFrom = 0;
    for (const SaveMigration::MigrationStep& step : migrationSteps) {
        if (step.fromVersion != expectedFrom) { warning = "Steps do not form a chain; saves may skip a step."; break; }
        expectedFrom = step.toVersion;
    }
    if (warning.empty() && !migrationSteps.empty() && expectedFrom != migrationVersion) warning = "Last step does not reach the current version.";
    if (!warning.empty()) {
        DrawText(warning.c_str(), (int)fx, (int)fy, 10, theme.accent);
        fy += 16;
    }

    float stepX = fx;
    for (int i = 0; i < (int)migrationSteps.size(); i++) {
        Rectangle r = {stepX, fy, 64, 20};
        if (i == selectedMigrationStep) DrawRectangleRec({r.x - 2, r.y - 2, r.width + 4, r.height + 4}, theme.accent);
        std::string label = std::to_string(migrationSteps[i].fromVersion) + " > " + std::to_string(migrationSteps[i].toVersion);
        if (InlineButton(r, label.c_str())) selectedMigrationStep = i;
        stepX += 70;
        if (stepX + 64 > fx + fw) break;
    }
    fy += 30;

    if (selectedMigrationStep < 0 || selectedMigrationStep >= (int)migrationSteps.size()) {
        DrawText("No migration steps. Add a step when a rename would orphan existing saves.", (int)fx, (int)fy, 10, theme.textSecondary);
        fy += 20;
        return;
    }

    SaveMigration::MigrationStep& step = migrationSteps[selectedMigrationStep];
    std::string signature = std::to_string(selectedMigrationStep);
    for (const SaveMigration::MigrationOp& op : step.ops) signature += "," + std::to_string((int)op.type);
    if (signature != migrationSignature || !migrationChrome) {
        migrationSignature = signature;
        RebuildMigrationFields();
    }

    float typeW = 120.0f;
    float delW = 20.0f;
    float colW = (fw - typeW - delW - 4 * 6.0f) / 3.0f;
    int removeIndex = -1;
    int cycleIndex = -1;
    for (size_t i = 0; i < step.ops.size(); i++) {
        float x = fx;
        if (InlineButton({x, fy, typeW, 20}, MigrationTypeName(step.ops[i].type))) cycleIndex = (int)i;
        x += typeW + 6;
        bool usesActor = step.ops[i].type != OpType::RenameActor;
        for (int col = 0; col < 3; col++) {
            TextElement* field = (i * 3 + col < migrationFields.size()) ? migrationFields[i * 3 + col] : nullptr;
            bool used = col != 0 || usesActor;
            bool usesNew = col != 2 || step.ops[i].type != OpType::DeleteKey;
            if (field) {
                field->visible = used && usesNew;
                field->size = { colW, 20 };
                field->offset = { x, fy };
            }
            x += colW + 6;
        }
        if (InlineButton({x, fy, delW, 20}, "x")) removeIndex = (int)i;
        fy += 24;
    }

    float dt = GetFrameTime();
    Rectangle chromeArea = {0, 0, area.width + area.x, area.height + area.y};
    migrationChrome->Tick(dt, chromeArea, 1.0f);
    WidgetInput::ProcessInput(migrationChrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    migrationChrome->Draw(chromeArea, 1.0f);

    if (InlineButton({fx, fy, 70, 20}, "+ Op")) {
        SaveMigration::MigrationOp op;
        op.type = OpType::RenameVariable;
        step.ops.push_back(op);
        CommitMigrations();
    }
    fy += 28;

    if (cycleIndex >= 0) {
        step.ops[cycleIndex].type = (OpType)(((int)step.ops[cycleIndex].type + 1) % 4);
        CommitMigrations();
    }
    if (removeIndex >= 0) {
        step.ops.erase(step.ops.begin() + removeIndex);
        CommitMigrations();
    }
}

void ProjectSettingsTab::BuildMenus(MenuBar* menuBar) {
    menuBar->SetMenus({
        { "File",   { "Save Project" } },
        { "Edit",   { } },
        { "Window", { } },
        { "Help",   { "Support", "GitHub", "About" } },
    });
}
