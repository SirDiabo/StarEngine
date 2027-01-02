#include "ProjectSettingsTab.h"
#include "Editor/EngineActorAssets.h"
#include "Core/OSTrash.h"
#include "Runtime/ActorAsset.h"
#include <algorithm>
#include <cctype>
#include "Core/ContentPathResolver.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/EngineClasses.h"
#include "MenuBar.h"
#include "Core/Project.h"
#include "Core/NamedListRegistry.h"
#include "Core/SaveFileRegistry.h"
#include "Core/ModuleSettingsPages.h"
#include "Runtime/Networking/NetworkProjectSettings.h"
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
#include "Core/Widgets/CheckBoxElement.h"
#include "Core/Widgets/GridElement.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "SettingsWidgets.h"
#include "raylib.h"
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace fs = std::filesystem;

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

namespace {

std::string MapDisplayName(const std::string& path) {
    if (path.empty()) return "None";
    return fs::path(path).stem().string();
}

const char* MigrationTypeName(SaveMigration::MigrationOp::Type type) {
    switch (type) {
        case SaveMigration::MigrationOp::Type::RenameActor:    return "Rename Actor";
        case SaveMigration::MigrationOp::Type::RenameVariable: return "Rename Variable";
        case SaveMigration::MigrationOp::Type::RenameKey:      return "Rename Key";
        case SaveMigration::MigrationOp::Type::DeleteKey:      return "Delete Key";
    }
    return "";
}

std::string SaveFilesSignatureText() {
    std::string signature;
    for (const std::string& name : NamedListRegistry::Get().GetList(SaveFileRegistry::Category())) {
        signature += name;
        signature += SaveFileRegistry::Get().IsEncrypted(name) ? "|1;" : "|0;";
    }
    return signature;
}

}

ProjectSettingsTab::~ProjectSettingsTab() {
    if (iconPreview.id != 0) UnloadTexture(iconPreview);
}

void ProjectSettingsTab::Initialize() {
    title     = "Project Settings";
    permanent = false;
    std::vector<std::string> categories = { "General", "Maps", "Rendering", "Save Files", "Collision", "Audio", "Networking" };
    modulePages.clear();
    hostedPages.clear();
    for (const ModuleSettingsPage& modulePage : ModuleSettingsPages::Get().GetPages()) {
        (modulePage.tab.empty() ? modulePages : hostedPages).push_back(modulePage);
    }
    for (const ModuleSettingsPage& modulePage : modulePages) categories.push_back(modulePage.title);
    categoryNames = categories;
    layout.SetCategories(categories);
    layout.SetPageBuilder([this](int category, VerticalBoxElement* content) { BuildPage(category, content); });
    layout.SetPageUpdater([this](int category, float contentWidth) { UpdatePage(category, contentWidth); });
    RefreshFromProject();
}

void ProjectSettingsTab::RefreshFromProject() {
    migrationsLoaded = false;
    newSaveFileName.clear();
    newLayerName.clear();
    mapPicker.Close();
    gameMapPicker.Close();
    rendererPopup.Close();
    splitPopup.Close();
    shadingTypePopup.Close();
    slotPopup.Close();
    moduleChoicePopup.Close();
    effectPopup.Close();
    effectPopupMode = EffectPopupMode::None;
    layout.Invalidate();
}

void ProjectSettingsTab::Render(float x, float y, float width, float height) {
    CheckStructuralChanges();
    layout.Render({ x, y, width, height });

    if (layout.Selected() != lastCategory) {
        moduleChoicePopup.Close();
        effectPopup.Close();
        effectPopupMode = EffectPopupMode::None;
        lastCategory = layout.Selected();
    }

    PollPopups();
}

void ProjectSettingsTab::CheckStructuralChanges() {
    switch (layout.Selected()) {
        case 2:
            if (RenderSettings::Get().GetShadingType() != builtShadingId) layout.Invalidate();
            break;
        case 3:
            if (SaveFilesSignatureText() != saveFilesSignature) layout.Invalidate();
            break;
        case 4:
            if (CollisionLayers::UsedIndices() != builtLayerIndices) layout.Invalidate();
            break;
        case 5:
            NormalizeAudioSelection();
            if (AudioSignature() != audioSignature) layout.Invalidate();
            break;
        default:
            break;
    }
}

void ProjectSettingsTab::BuildPage(int category, VerticalBoxElement* content) {
    wrapped.clear();
    iconPreviewElement = nullptr;
    projectNameField = nullptr;
    gameVersionField = nullptr;
    gameVersionErrorText = nullptr;
    iconResetButton = nullptr;
    iconErrorText = nullptr;
    mapField = nullptr;
    for (EngineSlot& slot : slots) slot.field = nullptr;
    gameActorName = nullptr;
    gameActorNameRow = nullptr;
    gameActorButtons = nullptr;
    gameActorError = nullptr;
    gameMapField = nullptr;
    rendererField = nullptr;
    splitField = nullptr;
    shadingField = nullptr;
    renderScaleField = nullptr;
    moduleRows.clear();
    moduleChoiceFields.clear();
    moduleNumberFields.clear();
    moduleToggleBoxes.clear();
    moduleTextFields.clear();
    newSaveNameField = nullptr;
    newLayerField = nullptr;
    migrationStepGrid = nullptr;
    migrationVersionText = nullptr;
    migrationStepCount = 0;
    audioSliders.clear();
    audioGrids.clear();
    audioTexts.clear();
    newBusField = nullptr;
    newEffectField = nullptr;
    newEffectTypeField = nullptr;
    newAttenuationField = nullptr;

    SettingsUI::Page page;
    page.content = content;
    page.wrapped = &wrapped;
    switch (category) {
        case 0: BuildGeneralPage(page); break;
        case 1: BuildMapsPage(page); break;
        case 2: BuildRenderingPage(page); break;
        case 3: BuildSaveFilesPage(page); break;
        case 4: BuildCollisionPage(page); break;
        case 5: BuildAudioPage(page); break;
        case 6: BuildNetworkingPage(page); break;
        default: BuildModulePage(page, category - kBuiltInCategoryCount); break;
    }
    if (category >= 0 && category < (int)categoryNames.size()) BuildHostedRows(page, categoryNames[(size_t)category]);
    SettingsUI::Spacer(page, 16.0f);
}

void ProjectSettingsTab::UpdatePage(int category, float contentWidth) {
    SettingsUI::FitWrapped(wrapped, contentWidth);
    switch (category) {
        case 0: UpdateGeneralPage(); break;
        case 1: {
            ProjectSettings& settings = Project::Get().GetSettings();
            if (mapField) mapField->text = MapDisplayName(settings.editorDefaultMapPath);
            if (gameMapField) gameMapField->text = MapDisplayName(settings.gameDefaultMapPath);
            break;
        }
        case 2: UpdateRenderingPage(); break;
        case 3: UpdateSaveFilesPage(contentWidth); break;
        case 5: UpdateAudioPage(contentWidth); break;
        default: break;
    }
    UpdateModuleRows();
}

void ProjectSettingsTab::PollPopups() {
    ProjectSettings& settings = Project::Get().GetSettings();

    std::string pickedMap;
    if (mapPicker.Render(pickedMap)) settings.editorDefaultMapPath = pickedMap;
    std::string pickedGameMap;
    if (gameMapPicker.Render(pickedGameMap)) settings.gameDefaultMapPath = pickedGameMap;

    int slotChoice = 0;
    if (slotPopup.Render(slotChoice)) ApplySlotChoice(slotChoice);
    bool confirmed = false;
    if (deleteGameActorPopup.Render(confirmed) && confirmed) DeleteGameActor();

    int rendererChoice = 0;
    if (rendererPopup.Render(rendererChoice)) {
        settings.renderer = rendererChoice == 1 ? GameRenderer::Software : GameRenderer::Hardware;
    }

    int splitChoice = 0;
    if (splitPopup.Render(splitChoice)) {
        settings.splitLeftRight = splitChoice == 0;
    }

    int shadingChoice = 0;
    if (shadingTypePopup.Render(shadingChoice) && shadingChoice >= 0 && shadingChoice < (int)shadingOptionIds.size()) {
        RenderSettings::Get().SetShadingType(shadingOptionIds[shadingChoice]);
    }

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

    int moduleChoice = 0;
    if (moduleChoicePopup.Render(moduleChoice) && moduleChoiceRow >= 0 && moduleChoiceRow < (int)moduleRows.size()) {
        const ModuleSettingRow& row = moduleRows[moduleChoiceRow];
        if (row.setChoice) row.setChoice(moduleChoice);
    }
}

void ProjectSettingsTab::BuildGeneralPage(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    SettingsUI::Heading(page, "General", "");

    projectNameField = SettingsUI::MakeReadOnlyField();
    SettingsUI::AddFormRow(page, "Project Name", projectNameField);

    gameVersionField = SettingsUI::MakeTextField(GameVersion::kDefault);
    gameVersionField->onTextCommitted = [this](const std::string& text) {
        if (!GameVersion::IsValid(text)) {
            gameVersionError = "A game version is 1 to " + std::to_string(GameVersion::kMaxBytes) + " printable characters without spaces at the ends.";
            return;
        }
        gameVersionError.clear();
        ProjectSettings& settings = Project::Get().GetSettings();
        if (settings.gameVersion == text) return;
        settings.gameVersion = text;
        Project::Get().Save();
    };
    SettingsUI::AddFormRow(page, "Game Version", gameVersionField);

    gameVersionErrorText = SettingsUI::Description(page, "", false, SettingsUI::kFormIndent);
    gameVersionErrorText->color = theme.danger;

    for (int i = 0; i < 3; i++) {
        slots[i].field = SettingsUI::MakeDropdown([this, i]() { OpenSlotChoices(i); });
        SettingsUI::AddFormRow(page, slots[i].label, slots[i].field);
        if (i != 0) continue;

        gameActorName = SettingsUI::MakeTextField("Name");
        gameActorName->onTextCommitted = [this](const std::string& text) { RenameGameActor(text); };
        gameActorNameRow = SettingsUI::AddFormRow(page, "", gameActorName);

        SplitRowElement* actions = new SplitRowElement();
        actions->widths = { 90.0f, 70.0f };
        actions->size = { 0.0f, 22.0f };
        actions->AddChild(SettingsUI::MakeButton("Open", []() {
            const std::string& path = Project::Get().GetSettings().gameActorClass;
            EngineActorAssets::RequestOpen(ContentPathResolver::Resolve(path));
        }));
        actions->AddChild(SettingsUI::MakeButton("Delete", [this]() {
            deleteGameActorPopup.Open("Move this Game Actor to the trash?", "Delete");
        }));
        gameActorButtons = SettingsUI::AddFormRow(page, "", actions, 170.0f);
        gameActorError = SettingsUI::Description(page, "", false, SettingsUI::kFormIndent);
        gameActorError->color = theme.danger;
        SettingsUI::Description(page, "Persistent actor for game events", false, SettingsUI::kFormIndent);
    }
    SettingsUI::Spacer(page, 8.0f);

    iconPreviewElement = new IconPreviewElement();
    iconPreviewElement->size = { 56.0f, 56.0f };
    iconPreviewElement->backgroundColor = theme.fieldBg;
    iconPreviewElement->borderColor = theme.fieldBorder;
    SettingsUI::AddFormRow(page, "Game Icon", iconPreviewElement, 56.0f, 56.0f);

    SplitRowElement* buttons = new SplitRowElement();
    buttons->widths = { 90.0f, 70.0f };
    buttons->size = { 0.0f, 22.0f };
    SettingsUI::AddFormRow(page, "", buttons, 170.0f);
    buttons->AddChild(SettingsUI::MakeButton("Browse...", [this]() {
        ProjectSettings& settings = Project::Get().GetSettings();
        const std::string projectRoot = Project::Get().GetRootPath();
        std::string chosen = NativeFileDialog::OpenFile("Choose Game Icon", projectRoot, "Image (png, jpg, bmp)", "*.png;*.jpg;*.jpeg;*.bmp");
        if (chosen.empty()) return;
        IconBuilder::Result built;
        if (!IconBuilder::BuildFromFile(chosen, built)) {
            iconError = built.error;
            return;
        }
        fs::path stored = fs::path(projectRoot) / "Config" / "GameIcon.png";
        if (IconBuilder::WriteBytes(stored.string(), built.png)) {
            settings.iconPath = "Config/GameIcon.png";
            Project::Get().Save();
            iconError.clear();
            iconPreviewSource.clear();
        } else {
            iconError = "The icon could not be saved into the project.";
        }
    }));
    iconResetButton = SettingsUI::MakeButton("Reset", [this]() {
        ProjectSettings& settings = Project::Get().GetSettings();
        std::error_code ec;
        fs::remove(fs::path(Project::Get().GetRootPath()) / settings.iconPath, ec);
        settings.iconPath.clear();
        Project::Get().Save();
        iconError.clear();
    });
    buttons->AddChild(iconResetButton);

    iconErrorText = SettingsUI::Description(page, "", false, SettingsUI::kFormIndent);
    iconErrorText->color = theme.danger;
    SettingsUI::Description(page, "Best size: 256x256", false, SettingsUI::kFormIndent);
}

void ProjectSettingsTab::UpdateGeneralPage() {
    ProjectSettings& settings = Project::Get().GetSettings();
    if (projectNameField) projectNameField->text = settings.name;
    for (EngineSlot& slot : slots) {
        if (!slot.field) continue;
        const std::string& value = settings.*slot.value;
        slot.field->text = value.empty() ? std::string(&slot == &slots[0] ? "None" : "Built-in") : std::filesystem::path(value).stem().string();
    }
    const bool hasGameActor = !settings.gameActorClass.empty();
    if (gameActorName && !gameActorName->isEditing) {
        gameActorName->text = std::filesystem::path(settings.gameActorClass).stem().string();
    }
    if (gameActorNameRow) gameActorNameRow->visible = hasGameActor;
    if (gameActorButtons) gameActorButtons->visible = hasGameActor;
    if (gameActorError) {
        gameActorError->text = gameActorMessage;
        gameActorError->visible = !gameActorMessage.empty();
    }
    if (gameVersionErrorText) gameVersionErrorText->visible = !gameVersionError.empty();
    if (gameVersionField && !gameVersionField->isEditing) gameVersionField->text = settings.gameVersion;
    if (gameVersionErrorText) gameVersionErrorText->text = gameVersionError;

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

    if (iconPreviewElement) iconPreviewElement->texture = &iconPreview;
    if (iconResetButton) iconResetButton->visible = hasCustomIcon;
    if (iconErrorText) {
        iconErrorText->text = iconError;
        iconErrorText->visible = !iconError.empty();
    }
}

void ProjectSettingsTab::OpenSlotChoices(int slot) {
    if (slotPopup.IsOpen() || !slots[slot].field) return;
    openSlot = slot;
    ActorClassCache& classes = ActorClassCache::Get();
    std::vector<ChoiceOption> choices{ { slot == 0 ? "None" : "Built-in" } };
    slotClasses.clear();
    for (const std::string& path : classes.AllClasses()) {
        if (!classes.GetOrLoad(path) || classes.EngineBaseOf(path) != slots[slot].base) continue;
        slotClasses.push_back(path);
        choices.push_back({ path });
    }
    slotInterfaces = EngineActorAssets::Interfaces();
    for (const std::string& name : slotInterfaces) choices.push_back({ "New... (" + name + ")" });
    Rectangle r = slots[slot].field->lastResolvedRect;
    slotPopup.Open({ r.x, r.y + r.height }, r.width, choices);
}

void ProjectSettingsTab::ApplySlotChoice(int choice) {
    ProjectSettings& settings = Project::Get().GetSettings();
    std::string& value = settings.*slots[openSlot].value;
    gameActorMessage.clear();
    if (choice == 0) {
        value.clear();
        Project::Get().Save();
        return;
    }
    size_t index = (size_t)(choice - 1);
    if (index < slotClasses.size()) {
        value = slotClasses[index];
        Project::Get().Save();
        return;
    }
    index -= slotClasses.size();
    if (choice < 0 || index >= slotInterfaces.size()) return;

    const std::string base = slots[openSlot].base;
    std::string name = "New" + std::string(base);
    std::error_code ec;
    for (int n = 1; std::filesystem::exists(ContentPathResolver::Resolve(name + ".staractor"), ec); n++) {
        name = "New" + std::string(base) + "_" + std::to_string(n);
    }
    const std::string fullPath = ContentPathResolver::Resolve(name + ".staractor");
    if (!EngineActorAssets::Create(fullPath, name, base, slotInterfaces[index])) {
        TraceLog(LOG_WARNING, "ProjectSettings: could not create '%s'", fullPath.c_str());
        return;
    }
    value = ContentPathResolver::MakeRelative(fullPath);
    Project::Get().Save();
}

void ProjectSettingsTab::RenameGameActor(const std::string& name) {
    ProjectSettings& settings = Project::Get().GetSettings();
    const std::filesystem::path current(settings.gameActorClass);
    if (settings.gameActorClass.empty() || name == current.stem().string()) return;
    const bool valid = !name.empty() && name.size() <= 64 && std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return isalnum(c) || c == '_' || c == '-' || c == ' ';
    }) && name.front() != ' ' && name.back() != ' ';
    if (!valid) {
        gameActorMessage = "Use letters, numbers, spaces, - or _.";
        return;
    }
    const std::string relative = (current.parent_path() / (name + ".staractor")).generic_string();
    const std::string from = ContentPathResolver::Resolve(settings.gameActorClass);
    const std::string to = ContentPathResolver::Resolve(relative);
    std::error_code ec;
    if (std::filesystem::exists(to, ec)) {
        gameActorMessage = "An asset with that name already exists.";
        return;
    }
    if (EngineActorAssets::HasUnsaved()) {
        gameActorMessage = "Save your open tabs and map first.";
        return;
    }
    std::filesystem::rename(from, to, ec);
    if (ec) {
        gameActorMessage = "The Game Actor could not be renamed.";
        return;
    }
    ActorAssetData data;
    if (ActorAsset::Load(to, data)) {
        data.assetName = name;
        ActorAsset::Save(to, data);
    }
    EngineActorAssets::Relocated(from, to);
    gameActorMessage.clear();
}

void ProjectSettingsTab::DeleteGameActor() {
    ProjectSettings& settings = Project::Get().GetSettings();
    if (settings.gameActorClass.empty()) return;
    const std::string path = ContentPathResolver::Resolve(settings.gameActorClass);
    std::string error;
    if (!OSTrash::MoveToTrash(path, error)) {
        gameActorMessage = "Delete failed: " + error;
        return;
    }
    ActorClassCache::Get().Invalidate(path);
    EngineActorAssets::RequestClose(path);
    settings.gameActorClass.clear();
    gameActorMessage.clear();
    Project::Get().Save();
}

void ProjectSettingsTab::BuildMapsPage(SettingsUI::Page& page) {
    SettingsUI::Heading(page, "Maps", "");

    mapField = SettingsUI::MakeDropdown([this]() {
        if (mapPicker.IsOpen() || gameMapPicker.IsOpen() || !mapField) return;
        Rectangle r = mapField->lastResolvedRect;
        mapPicker.Open({ r.x, r.y + r.height }, ".starmap");
    });
    SettingsUI::AddFormRow(page, "Editor Default Map", mapField);
    SettingsUI::Description(page, "Map loaded automatically when the project is opened in the editor.", false, SettingsUI::kFormIndent);
    SettingsUI::Spacer(page, 8.0f);

    gameMapField = SettingsUI::MakeDropdown([this]() {
        if (mapPicker.IsOpen() || gameMapPicker.IsOpen() || !gameMapField) return;
        Rectangle r = gameMapField->lastResolvedRect;
        gameMapPicker.Open({ r.x, r.y + r.height }, ".starmap");
    });
    SettingsUI::AddFormRow(page, "Game Default Map", gameMapField);
    SettingsUI::Description(page, "Startup map used by packaged builds of the game.", false, SettingsUI::kFormIndent);
}

void ProjectSettingsTab::BuildRenderingPage(SettingsUI::Page& page) {
    SettingsUI::Heading(page, "Rendering", "");

    rendererField = SettingsUI::MakeDropdown([this]() {
        if (rendererPopup.IsOpen() || splitPopup.IsOpen() || shadingTypePopup.IsOpen() || moduleChoicePopup.IsOpen() || !rendererField) return;
        Rectangle r = rendererField->lastResolvedRect;
        rendererPopup.Open({ r.x, r.y + r.height }, r.width, {
            { "Hardware (OpenGL)", true, "" },
            { "Software (CPU, no GPU required)", true, "" },
        });
    });
    SettingsUI::AddFormRow(page, "Renderer", rendererField);
    SettingsUI::Description(page, "Only affects packaged games; the editor always uses Hardware.", false, SettingsUI::kFormIndent);
    SettingsUI::Spacer(page, 8.0f);

    splitField = SettingsUI::MakeDropdown([this]() {
        if (rendererPopup.IsOpen() || splitPopup.IsOpen() || shadingTypePopup.IsOpen() || moduleChoicePopup.IsOpen() || !splitField) return;
        Rectangle r = splitField->lastResolvedRect;
        splitPopup.Open({ r.x, r.y + r.height }, r.width, {
            { "Left and Right", true, "" },
            { "Top and Bottom", true, "" },
        });
    });
    SettingsUI::AddFormRow(page, "Two Player Split", splitField);
    SettingsUI::Description(page, "How the screen is divided between two local players. Three or four always use quarters.", false, SettingsUI::kFormIndent);
    SettingsUI::Spacer(page, 8.0f);

    shadingField = SettingsUI::MakeDropdown([this]() {
        if (rendererPopup.IsOpen() || splitPopup.IsOpen() || shadingTypePopup.IsOpen() || moduleChoicePopup.IsOpen() || !shadingField) return;
        shadingOptionIds.clear();
        std::vector<ChoiceOption> choices;
        for (const ShadingTechnique& option : ShadingTechniqueRegistry::Get().GetAllOptions()) {
            shadingOptionIds.push_back(option.id);
            choices.push_back({ option.displayName, true, "" });
        }
        Rectangle r = shadingField->lastResolvedRect;
        shadingTypePopup.Open({ r.x, r.y + r.height }, r.width, choices);
    });
    SettingsUI::AddFormRow(page, "Shading Type", shadingField);
    SettingsUI::Description(page, "Unlit runs no lighting or shadow pass at all, the cheapest option. Other options come from enabled shadow modules.", false, SettingsUI::kFormIndent);
    SettingsUI::Spacer(page, 8.0f);

    SplitRowElement* scaleRow = new SplitRowElement();
    scaleRow->widths = { SettingsUI::kNumberWidth, 16.0f };
    scaleRow->size = { 0.0f, 22.0f };
    scaleRow->gap = 6.0f;
    renderScaleField = SettingsUI::MakeTextField("", true);
    renderScaleField->onTextCommitted = [](const std::string& text) {
        float pct = (float)atof(text.c_str());
        if (pct < 10.0f) pct = 10.0f;
        if (pct > 400.0f) pct = 400.0f;
        RenderSettings::Get().SetRenderScale(pct / 100.0f);
    };
    scaleRow->AddChild(renderScaleField);
    scaleRow->AddChild(SettingsUI::MakeCaption("%", 12.0f));
    SettingsUI::AddFormRow(page, "Render Scale", scaleRow, SettingsUI::kNumberWidth + 22.0f);
    SettingsUI::Description(page, "Percentage of the window resolution the 3D scene renders at, upscaled with nearest-neighbor.", false, SettingsUI::kFormIndent);

    builtShadingId = RenderSettings::Get().GetShadingType();
    moduleRows.clear();
    const ShadingTechnique* technique = ShadingTechniqueRegistry::Get().FindAvailable(builtShadingId);
    if (!technique || !technique->settingsRows) return;
    moduleRows = technique->settingsRows();
    if (moduleRows.empty()) return;

    SettingsUI::Spacer(page, 14.0f);
    SettingsUI::Heading(page, technique->displayName + " Settings", "");
    BuildModuleRows(page);
}

void ProjectSettingsTab::BuildModuleRows(SettingsUI::Page& page, int firstRow) {
    for (int i = firstRow; i < (int)moduleRows.size(); i++) {
        const ModuleSettingRow& row = moduleRows[i];
        if (!row.heading.empty()) SettingsUI::Heading(page, row.heading, row.headingDescription);
        moduleChoiceFields.push_back(nullptr);
        moduleNumberFields.push_back(nullptr);
        moduleToggleBoxes.push_back(nullptr);
        moduleTextFields.push_back(nullptr);

        if (row.kind == ModuleSettingRow::Kind::Choice) {
            DropdownFieldElement* field = SettingsUI::MakeDropdown([this, i]() {
                if (rendererPopup.IsOpen() || splitPopup.IsOpen() || shadingTypePopup.IsOpen() || moduleChoicePopup.IsOpen() || !moduleChoiceFields[i]) return;
                moduleChoiceRow = i;
                std::vector<ChoiceOption> choices;
                for (const std::string& choice : moduleRows[i].choices) choices.push_back({ choice, true, "" });
                Rectangle r = moduleChoiceFields[i]->lastResolvedRect;
                moduleChoicePopup.Open({ r.x, r.y + r.height }, r.width, choices);
            });
            SettingsUI::AddFormRow(page, row.label, field);
            moduleChoiceFields[i] = field;
        } else if (row.kind == ModuleSettingRow::Kind::Number) {
            TextElement* field = SettingsUI::MakeTextField("", true);
            field->onTextCommitted = [this, i](const std::string& text) {
                if (moduleRows[i].setNumber) moduleRows[i].setNumber((float)atof(text.c_str()));
            };
            SettingsUI::AddFormRow(page, row.label, field, SettingsUI::kNumberWidth);
            moduleNumberFields[i] = field;
        } else if (row.kind == ModuleSettingRow::Kind::Text) {
            TextElement* field = SettingsUI::MakeTextField("", false);
            field->onTextCommitted = [this, i](const std::string& text) {
                if (moduleRows[i].setText) moduleRows[i].setText(text);
            };
            SettingsUI::AddFormRow(page, row.label, field);
            moduleTextFields[i] = field;
        } else if (row.kind == ModuleSettingRow::Kind::List) {
            BuildModuleList(page, i);
        } else {
            CheckBoxElement* box = SettingsUI::MakeCheckBox([this, i](bool checked) {
                if (moduleRows[i].setToggle) moduleRows[i].setToggle(checked);
            });
            SettingsUI::AddFormRow(page, row.label, box, 18.0f, 18.0f);
            moduleToggleBoxes[i] = box;
        }
        SettingsUI::Description(page, row.description, false, row.kind == ModuleSettingRow::Kind::List ? 0.0f : SettingsUI::kFormIndent);
        SettingsUI::Spacer(page, 8.0f);
    }
}

std::string ProjectSettingsTab::ApplyModuleList(const ModuleSettingRow& row, const ModuleSettingRow::ListEntries& entries) {
    if (entries.size() > row.maxEntries) return "At most " + std::to_string(row.maxEntries) + " entries are allowed.";
    for (const auto& entry : entries) {
        if (entry.first.empty() || entry.second.empty()) return "Every entry needs a " + row.listKeyLabel + " and a " + row.listValueLabel + ".";
        if (row.validateEntry) {
            const std::string error = row.validateEntry(entry.first, entry.second);
            if (!error.empty()) return error;
        }
    }
    if (row.setList) row.setList(entries);
    return std::string();
}

void ProjectSettingsTab::CommitModuleListEntry(int rowIndex, int entryIndex, const std::string& text, bool isKey) {
    if (rowIndex < 0 || rowIndex >= (int)moduleRows.size() || !moduleRows[rowIndex].getList) return;
    const ModuleSettingRow& row = moduleRows[rowIndex];
    ModuleSettingRow::ListEntries entries = row.getList();
    if (entryIndex < 0 || entryIndex >= (int)entries.size()) return;
    std::string& target = isKey ? entries[entryIndex].first : entries[entryIndex].second;
    if (target == text) return;
    target = text;
    moduleListError = ApplyModuleList(row, entries);
    moduleListErrorPage = layout.Selected();
    layout.Invalidate();
}

void ProjectSettingsTab::BuildModuleList(SettingsUI::Page& page, int rowIndex) {
    const ModuleSettingRow& row = moduleRows[rowIndex];
    if ((int)moduleListDrafts.size() <= rowIndex) moduleListDrafts.resize((size_t)rowIndex + 1);
    if (moduleListErrorPage != layout.Selected()) moduleListError.clear();

    const ModuleSettingRow::ListEntries entries = row.getList ? row.getList() : ModuleSettingRow::ListEntries();

    SettingsUI::Description(page, row.label);
    SplitRowElement* header = SettingsUI::MakeRow(page, { 0.0f, 0.0f, 26.0f }, 16.0f, SettingsUI::kListWidth);
    header->AddChild(SettingsUI::MakeCaption(row.listKeyLabel, 10.0f));
    header->AddChild(SettingsUI::MakeCaption(row.listValueLabel, 10.0f));
    header->AddChild(SettingsUI::MakeCaption("", 10.0f));

    for (int e = 0; e < (int)entries.size(); e++) {
        SplitRowElement* line = SettingsUI::MakeRow(page, { 0.0f, 0.0f, 26.0f }, 22.0f, SettingsUI::kListWidth);
        TextElement* keyField = SettingsUI::MakeTextField(row.listKeyLabel);
        keyField->text = entries[e].first;
        keyField->onTextCommitted = [this, rowIndex, e](const std::string& text) { CommitModuleListEntry(rowIndex, e, text, true); };
        line->AddChild(keyField);
        TextElement* valueField = SettingsUI::MakeTextField(row.listValueLabel);
        valueField->text = entries[e].second;
        valueField->onTextCommitted = [this, rowIndex, e](const std::string& text) { CommitModuleListEntry(rowIndex, e, text, false); };
        line->AddChild(valueField);
        line->AddChild(SettingsUI::MakeButton("x", [this, rowIndex, e]() {
            if (rowIndex >= (int)moduleRows.size() || !moduleRows[rowIndex].getList) return;
            ModuleSettingRow::ListEntries current = moduleRows[rowIndex].getList();
            if (e < 0 || e >= (int)current.size()) return;
            current.erase(current.begin() + e);
            moduleListError = ApplyModuleList(moduleRows[rowIndex], current);
            moduleListErrorPage = layout.Selected();
            layout.Invalidate();
        }));
    }

    if (entries.size() < row.maxEntries) {
        SplitRowElement* addRow = SettingsUI::MakeRow(page, { 0.0f, 0.0f, 64.0f }, 22.0f, SettingsUI::kListWidth);
        TextElement* newKey = SettingsUI::MakeTextField("New " + row.listKeyLabel);
        newKey->text = moduleListDrafts[rowIndex].first;
        newKey->onTextChanged = [this, rowIndex](const std::string& text) { moduleListDrafts[rowIndex].first = text; };
        addRow->AddChild(newKey);
        TextElement* newValue = SettingsUI::MakeTextField("New " + row.listValueLabel);
        newValue->text = moduleListDrafts[rowIndex].second;
        newValue->onTextChanged = [this, rowIndex](const std::string& text) { moduleListDrafts[rowIndex].second = text; };
        addRow->AddChild(newValue);
        addRow->AddChild(SettingsUI::MakeButton("+ Add", [this, rowIndex]() {
            if (rowIndex >= (int)moduleRows.size() || !moduleRows[rowIndex].getList) return;
            ModuleSettingRow::ListEntries current = moduleRows[rowIndex].getList();
            current.push_back(moduleListDrafts[rowIndex]);
            moduleListError = ApplyModuleList(moduleRows[rowIndex], current);
            moduleListErrorPage = layout.Selected();
            if (moduleListError.empty()) moduleListDrafts[rowIndex] = {};
            layout.Invalidate();
        }));
    }

    if (!moduleListError.empty()) SettingsUI::Description(page, moduleListError, true);
}

void ProjectSettingsTab::BuildModulePage(SettingsUI::Page& page, int pageIndex) {
    moduleRows.clear();
    if (pageIndex < 0 || pageIndex >= (int)modulePages.size()) return;
    const ModuleSettingsPage& modulePage = modulePages[(size_t)pageIndex];
    if (modulePage.rows) moduleRows = modulePage.rows();
    SettingsUI::Heading(page, modulePage.title, modulePage.description);
    BuildModuleRows(page);
}

void ProjectSettingsTab::BuildNetworkingPage(SettingsUI::Page& page) {
    SettingsUI::Heading(page, "Networking", "How actors that other machines control are shown during a network session.");
    ModuleSettingRow rate;
    rate.kind = ModuleSettingRow::Kind::Number;
    rate.label = "Send Rate";
    rate.description = "Movement updates per second, 10 to 60. More is smoother and uses more bandwidth.";
    rate.getNumber = []() { return (float)NetworkProjectSettings::SendRate(); };
    rate.setNumber = [](float value) { NetworkProjectSettings::SetSendRate((int)value); };
    ModuleSettingRow automatic;
    automatic.kind = ModuleSettingRow::Kind::Toggle;
    automatic.label = "Automatic Delay";
    automatic.description = "Sizes the interpolation delay from the send rate and the measured jitter.";
    automatic.getToggle = []() { return NetworkProjectSettings::AutomaticDelay(); };
    automatic.setToggle = [](bool value) { NetworkProjectSettings::SetAutomaticDelay(value); };
    ModuleSettingRow delay;
    delay.kind = ModuleSettingRow::Kind::Number;
    delay.label = "Delay (ms)";
    delay.description = "How far in the past other players are drawn when Automatic Delay is off.";
    delay.getNumber = []() { return (float)NetworkProjectSettings::DelayMs(); };
    delay.setNumber = [](float value) { NetworkProjectSettings::SetDelayMs((int)value); };
    ModuleSettingRow snap;
    snap.kind = ModuleSettingRow::Kind::Number;
    snap.label = "Snap Distance";
    snap.description = "A jump farther than this is shown at once instead of being smoothed, as after a teleport.";
    snap.getNumber = []() { return NetworkProjectSettings::SnapDistance(); };
    snap.setNumber = [](float value) { NetworkProjectSettings::SetSnapDistance(value); };
    moduleRows = { rate, automatic, delay, snap };
    BuildModuleRows(page);
}

void ProjectSettingsTab::BuildHostedRows(SettingsUI::Page& page, const std::string& tab) {
    for (const ModuleSettingsPage& hosted : hostedPages) {
        if (hosted.tab != tab || !hosted.rows) continue;
        std::vector<ModuleSettingRow> rows = hosted.rows();
        if (rows.empty()) continue;
        rows.front().heading = hosted.title;
        rows.front().headingDescription = hosted.description;
        const int first = (int)moduleRows.size();
        moduleRows.insert(moduleRows.end(), rows.begin(), rows.end());
        BuildModuleRows(page, first);
    }
}

void ProjectSettingsTab::UpdateRenderingPage() {
    ProjectSettings& settings = Project::Get().GetSettings();
    if (rendererField) {
        rendererField->text = settings.renderer == GameRenderer::Software ? "Software (CPU, no GPU required)" : "Hardware (OpenGL)";
    }

    if (splitField) {
        splitField->text = settings.splitLeftRight ? "Left and Right" : "Top and Bottom";
    }

    if (shadingField) {
        std::string label = "Unlit";
        const std::string& currentId = RenderSettings::Get().GetShadingType();
        for (const ShadingTechnique& option : ShadingTechniqueRegistry::Get().GetAllOptions()) {
            if (option.id == currentId) { label = option.displayName; break; }
        }
        shadingField->text = label;
    }

    if (renderScaleField && !renderScaleField->isEditing) {
        char text[24];
        snprintf(text, sizeof(text), "%.2f", RenderSettings::Get().GetRenderScale() * 100.0f);
        renderScaleField->text = text;
    }

    UpdateModuleRows();
}

void ProjectSettingsTab::UpdateModuleRows() {
    for (int i = 0; i < (int)moduleRows.size(); i++) {
        const ModuleSettingRow& row = moduleRows[i];
        if (i < (int)moduleChoiceFields.size() && moduleChoiceFields[i] && row.getChoice) {
            int index = row.getChoice();
            moduleChoiceFields[i]->text = (index >= 0 && index < (int)row.choices.size()) ? row.choices[index] : std::string();
        }
        if (i < (int)moduleNumberFields.size() && moduleNumberFields[i] && !moduleNumberFields[i]->isEditing && row.getNumber) {
            char text[24];
            snprintf(text, sizeof(text), "%.*f", row.decimals, (double)row.getNumber());
            moduleNumberFields[i]->text = text;
        }
        if (i < (int)moduleTextFields.size() && moduleTextFields[i] && !moduleTextFields[i]->isEditing && row.getText) {
            moduleTextFields[i]->text = row.getText();
        }
        if (i < (int)moduleToggleBoxes.size() && moduleToggleBoxes[i] && row.getToggle) {
            moduleToggleBoxes[i]->checked = row.getToggle();
        }
    }
}

void ProjectSettingsTab::BuildSaveFilesPage(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    SettingsUI::Heading(page, "Save Files", "Named save files variables and component fields can be assigned to.");

    saveFilesSignature = SaveFilesSignatureText();
    const std::vector<std::string> saveFiles = NamedListRegistry::Get().GetList(SaveFileRegistry::Category());
    for (const std::string& saveFileName : saveFiles) {
        SplitRowElement* row = SettingsUI::MakeRow(page, { 0.0f, 18.0f, 26.0f, 22.0f }, 22.0f, SettingsUI::kListWidth);
        DropdownFieldElement* nameField = SettingsUI::MakeReadOnlyField();
        nameField->text = saveFileName;
        row->AddChild(nameField);

        CheckBoxElement* box = SettingsUI::MakeCheckBox([saveFileName](bool checked) {
            SaveFileRegistry::Get().SetEncrypted(saveFileName, checked);
        });
        box->checked = SaveFileRegistry::Get().IsEncrypted(saveFileName);
        row->AddChild(box);

        TextElement* caption = SettingsUI::MakeCaption("Enc", 10.0f);
        caption->color = theme.textSecondary;
        row->AddChild(caption);

        row->AddChild(SettingsUI::MakeButton("x", [saveFileName]() {
            NamedListRegistry::Get().RemoveEntry(SaveFileRegistry::Category(), saveFileName);
        }));
    }

    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 0.0f, 64.0f }, 22.0f, SettingsUI::kListWidth);
    newSaveNameField = SettingsUI::MakeTextField("New save file name");
    newSaveNameField->text = newSaveFileName;
    newSaveNameField->onTextChanged = [this](const std::string& text) { newSaveFileName = text; };
    addRow->AddChild(newSaveNameField);
    addRow->AddChild(SettingsUI::MakeButton("+ Add", [this]() {
        if (newSaveFileName.empty()) return;
        NamedListRegistry::Get().AddEntry(SaveFileRegistry::Category(), newSaveFileName);
        newSaveFileName.clear();
        if (newSaveNameField) newSaveNameField->text.clear();
    }));

    SettingsUI::Spacer(page, 18.0f);
    BuildMigrationSection(page);
}

void ProjectSettingsTab::CommitMigrations() {
    SaveMigration::SetSteps(migrationSteps);
    SaveMigration::SetProjectVersion(migrationVersion);
    SaveMigration::Save();
}

void ProjectSettingsTab::BuildMigrationSection(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    using OpType = SaveMigration::MigrationOp::Type;

    if (!migrationsLoaded) {
        migrationSteps = SaveMigration::GetSteps();
        migrationVersion = SaveMigration::GetProjectVersion();
        selectedMigrationStep = migrationSteps.empty() ? -1 : (int)migrationSteps.size() - 1;
        migrationsLoaded = true;
    }

    SettingsUI::Heading(page, "Save Data Version", "Saves older than the current version are migrated when loaded, then rewritten. Keys are actor and variable name based.");

    SplitRowElement* versionRow = SettingsUI::MakeRow(page, { 150.0f, 100.0f, 100.0f }, 22.0f);
    migrationVersionText = SettingsUI::MakeCaption("Current version: " + std::to_string(migrationVersion), 12.0f);
    migrationVersionText->color = theme.textPrimary;
    versionRow->AddChild(migrationVersionText);
    versionRow->AddChild(SettingsUI::MakeButton("+ Add Step", [this]() {
        SaveMigration::MigrationStep step;
        step.fromVersion = migrationVersion;
        step.toVersion = migrationVersion + 1;
        migrationSteps.push_back(step);
        migrationVersion = step.toVersion;
        selectedMigrationStep = (int)migrationSteps.size() - 1;
        CommitMigrations();
        layout.Invalidate();
    }));
    if (!migrationSteps.empty()) {
        versionRow->AddChild(SettingsUI::MakeButton("Remove Last", [this]() {
            if (migrationSteps.empty()) return;
            migrationVersion = migrationSteps.back().fromVersion;
            migrationSteps.pop_back();
            if (selectedMigrationStep >= (int)migrationSteps.size()) selectedMigrationStep = (int)migrationSteps.size() - 1;
            CommitMigrations();
            layout.Invalidate();
        }));
    }

    std::string warning;
    int expectedFrom = 0;
    for (const SaveMigration::MigrationStep& step : migrationSteps) {
        if (step.fromVersion != expectedFrom) { warning = "Steps do not form a chain; saves may skip a step."; break; }
        expectedFrom = step.toVersion;
    }
    if (warning.empty() && !migrationSteps.empty() && expectedFrom != migrationVersion) warning = "Last step does not reach the current version.";
    if (!warning.empty()) SettingsUI::Description(page, warning, true);

    if (!migrationSteps.empty()) {
        migrationStepGrid = new GridElement();
        migrationStepGrid->cellSpacing = 6.0f;
        for (int i = 0; i < (int)migrationSteps.size(); i++) {
            std::string label = std::to_string(migrationSteps[i].fromVersion) + " > " + std::to_string(migrationSteps[i].toVersion);
            SettingsButtonElement* button = SettingsUI::MakeButton(label, [this, i]() {
                selectedMigrationStep = i;
                layout.Invalidate();
            });
            button->active = i == selectedMigrationStep;
            if (button->active) button->defaultColor = theme.surfaceSelected;
            migrationStepGrid->AddChild(button);
        }
        migrationStepCount = (int)migrationSteps.size();
        page.content->AddChild(migrationStepGrid);
    }

    if (selectedMigrationStep < 0 || selectedMigrationStep >= (int)migrationSteps.size()) {
        SettingsUI::Description(page, "No migration steps. Add a step when a rename would orphan existing saves.");
        return;
    }

    SaveMigration::MigrationStep& step = migrationSteps[selectedMigrationStep];
    const int stepIndex = selectedMigrationStep;
    for (size_t i = 0; i < step.ops.size(); i++) {
        OpType type = step.ops[i].type;
        SplitRowElement* row = SettingsUI::MakeRow(page, { 120.0f, 0.0f, 0.0f, 0.0f, 22.0f }, 22.0f, 640.0f);
        row->gap = 6.0f;

        row->AddChild(SettingsUI::MakeButton(MigrationTypeName(type), [this, stepIndex, i]() {
            if (stepIndex >= (int)migrationSteps.size() || i >= migrationSteps[stepIndex].ops.size()) return;
            SaveMigration::MigrationOp& op = migrationSteps[stepIndex].ops[i];
            op.type = (OpType)(((int)op.type + 1) % 4);
            CommitMigrations();
            layout.Invalidate();
        }));

        const char* placeholders[3] = {
            "Actor",
            type == OpType::RenameActor ? "Old actor name" : (type == OpType::RenameKey || type == OpType::DeleteKey ? "Key" : "Old variable"),
            type == OpType::RenameActor ? "New actor name" : (type == OpType::RenameKey ? "New key" : "New variable"),
        };
        bool usesActor = type != OpType::RenameActor;
        for (int col = 0; col < 3; col++) {
            TextElement* field = SettingsUI::MakeTextField(placeholders[col]);
            field->text = col == 0 ? step.ops[i].actor : (col == 1 ? step.ops[i].oldName : step.ops[i].newName);
            bool used = col != 0 || usesActor;
            bool usesNew = col != 2 || type != OpType::DeleteKey;
            field->visible = used && usesNew;
            field->onTextChanged = [this, stepIndex, i, col](const std::string& text) {
                if (stepIndex >= (int)migrationSteps.size() || i >= migrationSteps[stepIndex].ops.size()) return;
                SaveMigration::MigrationOp& op = migrationSteps[stepIndex].ops[i];
                if (col == 0) op.actor = text;
                else if (col == 1) op.oldName = text;
                else op.newName = text;
                CommitMigrations();
            };
            row->AddChild(field);
        }

        row->AddChild(SettingsUI::MakeButton("x", [this, stepIndex, i]() {
            if (stepIndex >= (int)migrationSteps.size() || i >= migrationSteps[stepIndex].ops.size()) return;
            migrationSteps[stepIndex].ops.erase(migrationSteps[stepIndex].ops.begin() + (long)i);
            CommitMigrations();
            layout.Invalidate();
        }));
    }

    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 70.0f }, 22.0f);
    addRow->AddChild(SettingsUI::MakeButton("+ Op", [this, stepIndex]() {
        if (stepIndex >= (int)migrationSteps.size()) return;
        SaveMigration::MigrationOp op;
        op.type = OpType::RenameVariable;
        migrationSteps[stepIndex].ops.push_back(op);
        CommitMigrations();
        layout.Invalidate();
    }));
}

void ProjectSettingsTab::UpdateSaveFilesPage(float contentWidth) {
    if (migrationStepGrid) SettingsUI::SizeGrid(migrationStepGrid, migrationStepCount, contentWidth, 70.0f, 24.0f, 84.0f);
}

void ProjectSettingsTab::BuildCollisionPage(SettingsUI::Page& page) {
    SettingsUI::Heading(page, "Collision Layers", "A layer is what a collider is. The same names are the channels trace nodes pick from.");
    SettingsUI::Description(page, "Colliders choose their layer and which layers they collide with. Slot 0 cannot be removed.");
    SettingsUI::Spacer(page, 6.0f);

    builtLayerIndices = CollisionLayers::UsedIndices();
    for (int index : builtLayerIndices) {
        SplitRowElement* row = SettingsUI::MakeRow(page, { 24.0f, 0.0f, 22.0f }, 22.0f, SettingsUI::kListWidth);
        row->AddChild(SettingsUI::MakeCaption(std::to_string(index), 12.0f));

        TextElement* field = SettingsUI::MakeTextField("");
        field->text = CollisionLayers::NameAt(index);
        field->onTextChanged = [index](const std::string& text) {
            if (CollisionLayers::Rename(index, text)) CollisionLayers::Save();
        };
        row->AddChild(field);

        if (index > 0) {
            row->AddChild(SettingsUI::MakeButton("x", [index]() {
                if (CollisionLayers::Remove(index)) CollisionLayers::Save();
            }));
        } else {
            row->AddChild(new WidgetElement());
        }
    }

    SettingsUI::Spacer(page, 4.0f);
    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 24.0f, 0.0f, 64.0f }, 22.0f, SettingsUI::kListWidth);
    addRow->AddChild(new WidgetElement());
    newLayerField = SettingsUI::MakeTextField("New layer name");
    newLayerField->text = newLayerName;
    newLayerField->onTextChanged = [this](const std::string& text) { newLayerName = text; };
    addRow->AddChild(newLayerField);
    addRow->AddChild(SettingsUI::MakeButton("+ Add", [this]() {
        if (newLayerName.empty()) return;
        if (CollisionLayers::Add(newLayerName) >= 0) {
            CollisionLayers::Save();
            newLayerName.clear();
            if (newLayerField) newLayerField->text.clear();
        }
    }));

    if (builtLayerIndices.size() >= (size_t)CollisionLayers::kMaxLayers) {
        SettingsUI::Description(page, "All 32 layer slots are in use.", true);
    }
}

std::string ProjectSettingsTab::AudioSignature() const {
    AudioBusRegistry& buses = AudioBusRegistry::Get();
    AudioEffectRegistry& effects = AudioEffectRegistry::Get();
    AudioAttenuationRegistry& attenuations = AudioAttenuationRegistry::Get();

    std::string signature = "sel:" + selectedEffect + "|" + selectedAttenuation + "\n";
    std::vector<std::string> busNames = { AudioBusRegistry::MasterName() };
    for (const std::string& name : buses.CustomNames()) busNames.push_back(name);
    for (const std::string& name : busNames) {
        signature += "bus:" + name;
        for (const std::string& effect : effects.BusEffects(name)) signature += "," + effect;
        signature += "\n";
    }
    for (const std::string& name : effects.Names()) {
        const AudioEffectDef* def = effects.Find(name);
        signature += "fx:" + name + ":" + (def ? def->type : std::string("?")) + "\n";
    }
    for (const std::string& name : attenuations.Names()) {
        signature += "att:" + name;
        if (name == selectedAttenuation) {
            if (const AudioAttenuationDef* def = attenuations.Find(name)) {
                const AudioAttenuationSettings settings = AudioAttenuationSchema::MakeSettings(*def);
                signature += settings.distanceEnabled ? ":d" : ":-";
                signature += settings.spatialization ? "s" : "-";
                signature += settings.occlusion ? "o" : "-";
            }
        }
        signature += "\n";
    }
    for (int index : CollisionLayers::UsedIndices()) signature += "layer:" + std::to_string(index) + ":" + CollisionLayers::NameAt(index) + "\n";
    return signature;
}

void ProjectSettingsTab::NormalizeAudioSelection() {
    AudioEffectRegistry& effects = AudioEffectRegistry::Get();
    const std::vector<std::string> effectNames = effects.Names();
    if (!selectedEffect.empty() && !effects.Find(selectedEffect)) selectedEffect.clear();
    if (selectedEffect.empty() && !effectNames.empty()) selectedEffect = effectNames[0];

    AudioAttenuationRegistry& attenuations = AudioAttenuationRegistry::Get();
    const std::vector<std::string> attenuationNames = attenuations.Names();
    if (!selectedAttenuation.empty() && !attenuations.Find(selectedAttenuation)) selectedAttenuation.clear();
    if (selectedAttenuation.empty() && !attenuationNames.empty()) selectedAttenuation = attenuationNames[0];
}

void ProjectSettingsTab::BuildAudioPage(SettingsUI::Page& page) {
    NormalizeAudioSelection();
    audioSignature = AudioSignature();
    BuildBusSection(page);
    SettingsUI::Spacer(page, 18.0f);
    BuildEffectsSection(page);
    SettingsUI::Spacer(page, 18.0f);
    BuildAttenuationSection(page);
}

void ProjectSettingsTab::BuildBusSection(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    AudioEffectRegistry& effects = AudioEffectRegistry::Get();

    SettingsUI::Heading(page, "Audio Buses", "Sounds and sequences play through a bus. Games can change a bus volume at runtime.");

    auto addBus = [&](const std::string& busName, bool removable) {
        SplitRowElement* row = SettingsUI::MakeRow(page, { 0.0f, removable ? 22.0f : 100.0f }, 22.0f, SettingsUI::kListWidth);
        DropdownFieldElement* nameField = SettingsUI::MakeReadOnlyField();
        nameField->text = busName;
        row->AddChild(nameField);
        if (removable) {
            row->AddChild(SettingsUI::MakeButton("x", [busName]() { AudioBusRegistry::Get().Remove(busName); }));
        } else {
            row->AddChild(SettingsUI::MakeCaption("always present", 10.0f));
        }

        SettingsUI::Label(page, "Effects");
        const std::vector<std::string> list = effects.BusEffects(busName);
        auto* grid = new GridElement();
        grid->cellSpacing = 6.0f;
        for (int i = 0; i < (int)list.size(); i++) {
            auto* cell = new SplitRowElement();
            cell->widths = { 20.0f, 0.0f, 20.0f, 20.0f };
            cell->gap = 2.0f;
            cell->size = { 0.0f, 0.0f };

            const std::vector<std::string> snapshot = list;
            cell->AddChild(SettingsUI::MakeButton("<", [this, busName, snapshot, i]() {
                if (effectPopup.IsOpen() || i <= 0) return;
                std::vector<std::string> reordered = snapshot;
                std::swap(reordered[(size_t)i], reordered[(size_t)i - 1]);
                AudioEffectRegistry::Get().SetBusEffects(busName, reordered);
            }));

            DropdownFieldElement* effectField = SettingsUI::MakeReadOnlyField();
            effectField->text = list[(size_t)i];
            if (!effects.Find(list[(size_t)i])) effectField->textColor = theme.danger;
            cell->AddChild(effectField);

            cell->AddChild(SettingsUI::MakeButton(">", [this, busName, snapshot, i]() {
                if (effectPopup.IsOpen() || i + 1 >= (int)snapshot.size()) return;
                std::vector<std::string> reordered = snapshot;
                std::swap(reordered[(size_t)i], reordered[(size_t)i + 1]);
                AudioEffectRegistry::Get().SetBusEffects(busName, reordered);
            }));
            cell->AddChild(SettingsUI::MakeButton("x", [this, busName, snapshot, i]() {
                if (effectPopup.IsOpen()) return;
                std::vector<std::string> remaining = snapshot;
                remaining.erase(remaining.begin() + i);
                AudioEffectRegistry::Get().SetBusEffects(busName, remaining);
            }));
            grid->AddChild(cell);
        }

        SettingsButtonElement* addEffect = SettingsUI::MakeButton("+ Effect", nullptr);
        addEffect->onActivated = [this, addEffect, busName]() {
            if (effectPopup.IsOpen()) return;
            const std::vector<std::string> names = AudioEffectRegistry::Get().Names();
            effectPopupValues = names;
            std::vector<ChoiceOption> choices;
            for (const std::string& name : names) choices.push_back({ name, true, "" });
            if (choices.empty()) choices.push_back({ "No effects defined yet", false, "Create one in Audio Effects below" });
            Rectangle r = addEffect->lastResolvedRect;
            effectPopup.Open({ r.x, r.y + r.height }, 220.0f, choices);
            effectPopupMode = EffectPopupMode::BusAdd;
            effectPopupBus = busName;
        };
        grid->AddChild(addEffect);
        page.content->AddChild(grid);
        audioGrids.push_back({ grid, (int)list.size() + 1, 190.0f, 22.0f, 240.0f });
        SettingsUI::Spacer(page, 6.0f);
    };

    addBus(AudioBusRegistry::MasterName(), false);
    for (const std::string& busName : AudioBusRegistry::Get().CustomNames()) addBus(busName, true);

    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 0.0f, 64.0f }, 22.0f, SettingsUI::kListWidth);
    newBusField = SettingsUI::MakeTextField("New bus name");
    newBusField->text = newBusName;
    newBusField->onTextChanged = [this](const std::string& text) { newBusName = text; };
    addRow->AddChild(newBusField);
    addRow->AddChild(SettingsUI::MakeButton("+ Add", [this]() {
        if (newBusName.empty() || effectPopup.IsOpen()) return;
        if (AudioBusRegistry::Get().Add(newBusName)) {
            newBusName.clear();
            if (newBusField) newBusField->text.clear();
        }
    }));
}

void ProjectSettingsTab::AddSliderRow(SettingsUI::Page& page, const std::string& label, const AudioEffectParamDef& def,
                                      std::function<float()> getValue, std::function<void(float)> setLive, std::function<void()> save) {
    const UIPalette& theme = UITheme::Get();
    SplitRowElement* row = SettingsUI::MakeRow(page, { SettingsUI::kLabelWidth, 240.0f, 0.0f }, 22.0f);
    row->gap = SettingsUI::kFormGap;
    TextElement* caption = SettingsUI::MakeCaption(label);
    caption->color = theme.textPrimary;
    row->AddChild(caption);

    auto* slider = new ParamSliderElement();
    slider->size = { 0.0f, 0.0f };
    slider->def = def;
    slider->value = getValue();
    slider->onChanged = std::move(setLive);
    slider->onReleased = std::move(save);
    row->AddChild(slider);

    TextElement* valueText = SettingsUI::MakeCaption(FormatEffectValue(def, slider->value));
    row->AddChild(valueText);
    audioSliders.push_back({ slider, valueText, def, std::move(getValue) });
}

DropdownFieldElement* ProjectSettingsTab::AddChoiceRow(SettingsUI::Page& page, const std::string& label, std::function<std::string()> getText,
                                                      std::function<void(DropdownFieldElement*)> onOpen) {
    const UIPalette& theme = UITheme::Get();
    SplitRowElement* row = SettingsUI::MakeRow(page, { SettingsUI::kLabelWidth, SettingsUI::kControlWidth }, 22.0f);
    row->gap = SettingsUI::kFormGap;
    TextElement* caption = SettingsUI::MakeCaption(label);
    caption->color = theme.textPrimary;
    row->AddChild(caption);
    DropdownFieldElement* field = SettingsUI::MakeDropdown(nullptr);
    field->onActivated = [this, field, onOpen]() {
        if (effectPopup.IsOpen()) return;
        onOpen(field);
    };
    field->text = getText();
    row->AddChild(field);
    audioTexts.push_back({ field, std::move(getText) });
    return field;
}

void ProjectSettingsTab::BuildEffectsSection(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    AudioEffectRegistry& registry = AudioEffectRegistry::Get();

    SettingsUI::Heading(page, "Audio Effects", "Define effects here, then add them to buses above or to audio components in their details panel. Edits are heard immediately.");

    const std::vector<std::string> names = registry.Names();
    if (names.empty()) SettingsUI::Description(page, "No effects yet");
    for (const std::string& name : names) {
        const AudioEffectDef* def = registry.Find(name);
        const bool selected = name == selectedEffect;
        SplitRowElement* row = SettingsUI::MakeRow(page, { 0.0f, 90.0f, 22.0f }, 22.0f, SettingsUI::kListWidth);
        SettingsButtonElement* nameButton = SettingsUI::MakeButton(name, [this, name]() { selectedEffect = name; });
        nameButton->leftAligned = true;
        nameButton->active = selected;
        nameButton->textColor = theme.textPrimary;
        nameButton->defaultColor = selected ? theme.surfaceSelected : theme.fieldBg;
        nameButton->borderColor = theme.fieldBorder;
        row->AddChild(nameButton);
        row->AddChild(SettingsUI::MakeCaption(def ? def->type : std::string("?"), 10.0f));
        row->AddChild(SettingsUI::MakeButton("x", [this, name]() {
            if (!effectPopup.IsOpen()) AudioEffectRegistry::Get().Remove(name);
        }));
    }

    SettingsUI::Spacer(page, 6.0f);
    SettingsUI::Label(page, "New effect");
    const std::vector<AudioEffectTypeInfo>& types = AudioEffectTypes::All();
    newEffectType = std::clamp(newEffectType, 0, (int)types.size() - 1);

    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 0.0f, 160.0f, 64.0f }, 22.0f, 480.0f);
    newEffectField = SettingsUI::MakeTextField("Name (optional)");
    newEffectField->text = newEffectName;
    newEffectField->onTextChanged = [this](const std::string& text) { newEffectName = text; };
    addRow->AddChild(newEffectField);

    newEffectTypeField = SettingsUI::MakeDropdown([this]() {
        if (effectPopup.IsOpen() || !newEffectTypeField) return;
        std::vector<ChoiceOption> choices;
        for (const AudioEffectTypeInfo& info : AudioEffectTypes::All()) choices.push_back({ info.displayName, true, "" });
        Rectangle r = newEffectTypeField->lastResolvedRect;
        effectPopup.Open({ r.x, r.y + r.height }, r.width, choices);
        effectPopupMode = EffectPopupMode::NewType;
    });
    addRow->AddChild(newEffectTypeField);

    addRow->AddChild(SettingsUI::MakeButton("+ Add", [this]() {
        if (effectPopup.IsOpen()) return;
        AudioEffectRegistry& live = AudioEffectRegistry::Get();
        const std::vector<AudioEffectTypeInfo>& allTypes = AudioEffectTypes::All();
        const int typeIndex = std::clamp(newEffectType, 0, (int)allTypes.size() - 1);
        std::string name = newEffectName;
        if (name.empty()) {
            const std::string base = allTypes[(size_t)typeIndex].displayName;
            name = base;
            for (int n = 2; live.Find(name); n++) name = base + " " + std::to_string(n);
        }
        if (live.Add(name, allTypes[(size_t)typeIndex].type)) {
            selectedEffect = name;
            newEffectName.clear();
            if (newEffectField) newEffectField->text.clear();
        }
    }));

    if (selectedEffect.empty()) return;
    const AudioEffectDef* def = registry.Find(selectedEffect);
    const AudioEffectTypeInfo* info = def ? AudioEffectTypes::Find(def->type) : nullptr;

    SettingsUI::Spacer(page, 10.0f);
    TextElement* renameField = SettingsUI::MakeTextField("");
    renameField->text = selectedEffect;
    renameField->onTextCommitted = [this](const std::string& text) {
        AudioEffectRegistry& live = AudioEffectRegistry::Get();
        if (!selectedEffect.empty() && text != selectedEffect && live.Rename(selectedEffect, text)) selectedEffect = text;
        else layout.Invalidate();
    };
    SettingsUI::AddFormRow(page, "Name", renameField);

    if (!def || !info) {
        SettingsUI::Spacer(page, 6.0f);
        SettingsUI::Description(page, "This effect has an unknown type and is ignored at runtime.", true);
        return;
    }

    SettingsUI::Spacer(page, 8.0f);
    SettingsUI::Heading(page, info->displayName + " parameters", "");
    const std::string effectName = selectedEffect;
    for (const AudioEffectParamDef& param : info->params) {
        const std::string paramId = param.id;
        if (!param.choices.empty()) {
            AddChoiceRow(page, param.label,
                [effectName, param]() {
                    const AudioEffectDef* live = AudioEffectRegistry::Get().Find(effectName);
                    return live ? FormatEffectValue(param, AudioEffectRegistry::ParamValue(*live, param.id)) : std::string();
                },
                [this, param, paramId](DropdownFieldElement* field) {
                    std::vector<ChoiceOption> choices;
                    for (const std::string& choice : param.choices) choices.push_back({ choice, true, "" });
                    Rectangle r = field->lastResolvedRect;
                    effectPopup.Open({ r.x, r.y + r.height }, r.width, choices);
                    effectPopupMode = EffectPopupMode::ParamChoice;
                    effectPopupParam = paramId;
                });
        } else {
            AddSliderRow(page, param.label, param,
                [effectName, paramId]() {
                    const AudioEffectDef* live = AudioEffectRegistry::Get().Find(effectName);
                    return live ? AudioEffectRegistry::ParamValue(*live, paramId) : 0.0f;
                },
                [effectName, paramId](float value) { AudioEffectRegistry::Get().SetParam(effectName, paramId, value, false); },
                []() { AudioEffectRegistry::Get().Save(); });
        }
    }
    SettingsUI::Description(page, "Drag to change, right-click a slider to reset it.");
}

void ProjectSettingsTab::BuildAttenuationSection(SettingsUI::Page& page) {
    const UIPalette& theme = UITheme::Get();
    AudioAttenuationRegistry& registry = AudioAttenuationRegistry::Get();

    SettingsUI::Heading(page, "Attenuations", "Control how sounds fade with distance, pan in 3D and get muffled by walls. Assign them on audio components and Play Sound.");

    const std::vector<std::string> names = registry.Names();
    if (names.empty()) SettingsUI::Description(page, "No attenuations yet");
    for (const std::string& name : names) {
        const bool selected = name == selectedAttenuation;
        SplitRowElement* row = SettingsUI::MakeRow(page, { 0.0f, 22.0f }, 22.0f, SettingsUI::kListWidth);
        SettingsButtonElement* nameButton = SettingsUI::MakeButton(name, [this, name]() { selectedAttenuation = name; });
        nameButton->leftAligned = true;
        nameButton->active = selected;
        nameButton->textColor = theme.textPrimary;
        nameButton->defaultColor = selected ? theme.surfaceSelected : theme.fieldBg;
        nameButton->borderColor = theme.fieldBorder;
        row->AddChild(nameButton);
        row->AddChild(SettingsUI::MakeButton("x", [this, name]() {
            if (!effectPopup.IsOpen()) AudioAttenuationRegistry::Get().Remove(name);
        }));
    }

    SettingsUI::Spacer(page, 6.0f);
    SettingsUI::Label(page, "New attenuation");
    SplitRowElement* addRow = SettingsUI::MakeRow(page, { 0.0f, 64.0f }, 22.0f, SettingsUI::kListWidth);
    newAttenuationField = SettingsUI::MakeTextField("Name (optional)");
    newAttenuationField->text = newAttenuationName;
    newAttenuationField->onTextChanged = [this](const std::string& text) { newAttenuationName = text; };
    addRow->AddChild(newAttenuationField);
    addRow->AddChild(SettingsUI::MakeButton("+ Add", [this]() {
        if (effectPopup.IsOpen()) return;
        AudioAttenuationRegistry& live = AudioAttenuationRegistry::Get();
        std::string name = newAttenuationName;
        if (name.empty()) {
            name = "Attenuation";
            for (int n = 2; live.Find(name); n++) name = "Attenuation " + std::to_string(n);
        }
        if (live.Add(name)) {
            selectedAttenuation = name;
            newAttenuationName.clear();
            if (newAttenuationField) newAttenuationField->text.clear();
        }
    }));

    if (selectedAttenuation.empty()) return;
    const AudioAttenuationDef* def = registry.Find(selectedAttenuation);
    if (!def) return;
    const std::string attenuationName = selectedAttenuation;

    SettingsUI::Spacer(page, 10.0f);
    TextElement* renameField = SettingsUI::MakeTextField("");
    renameField->text = selectedAttenuation;
    renameField->onTextCommitted = [this](const std::string& text) {
        AudioAttenuationRegistry& live = AudioAttenuationRegistry::Get();
        if (!selectedAttenuation.empty() && text != selectedAttenuation && live.Rename(selectedAttenuation, text)) selectedAttenuation = text;
        else layout.Invalidate();
    };
    SettingsUI::AddFormRow(page, "Name", renameField);
    SettingsUI::Description(page, "Renaming does not update components that already use it.", false, SettingsUI::kFormIndent);

    const AudioAttenuationSettings settings = AudioAttenuationSchema::MakeSettings(*def);
    std::string section;
    for (const AttenuationParamDef& param : AudioAttenuationSchema::All()) {
        if ((param.id == "curve" || param.id == "min_distance" || param.id == "max_distance") && !settings.distanceEnabled) continue;
        if ((param.id == "spatial_blend" || param.id == "pan_strength") && !settings.spatialization) continue;
        if (param.section == "Occlusion" && param.id != "occlusion" && !settings.occlusion) continue;
        if (param.section != section) {
            section = param.section;
            SettingsUI::Spacer(page, section == "Volume" ? 4.0f : 10.0f);
            SettingsUI::Heading(page, section, "");
        }
        const std::string paramId = param.id;
        switch (param.kind) {
            case AttenuationParamKind::Bool: {
                CheckBoxElement* box = SettingsUI::MakeCheckBox([attenuationName, paramId](bool checked) {
                    AudioAttenuationRegistry::Get().SetValue(attenuationName, paramId, checked ? 1.0f : 0.0f);
                });
                box->checked = AudioAttenuationSchema::ValueOf(*def, param) >= 0.5f;
                SettingsUI::AddFormRow(page, param.label, box, 18.0f, 18.0f);
                break;
            }
            case AttenuationParamKind::Float: {
                AudioEffectParamDef slider;
                slider.minValue = param.minValue;
                slider.maxValue = (param.id == "min_distance" || param.id == "max_distance") ? 20000.0f : param.maxValue;
                slider.defaultValue = param.defaultValue;
                slider.unit = param.unit;
                const AttenuationParamDef paramCopy = param;
                AddSliderRow(page, param.label, slider,
                    [attenuationName, paramCopy]() {
                        const AudioAttenuationDef* live = AudioAttenuationRegistry::Get().Find(attenuationName);
                        return live ? AudioAttenuationSchema::ValueOf(*live, paramCopy) : 0.0f;
                    },
                    [attenuationName, paramId](float value) { AudioAttenuationRegistry::Get().SetValue(attenuationName, paramId, value, false); },
                    []() { AudioAttenuationRegistry::Get().Save(); });
                break;
            }
            case AttenuationParamKind::Choice: {
                const AttenuationParamDef paramCopy = param;
                AddChoiceRow(page, param.label,
                    [attenuationName, paramCopy]() {
                        const AudioAttenuationDef* live = AudioAttenuationRegistry::Get().Find(attenuationName);
                        if (!live || paramCopy.choices.empty()) return std::string();
                        int index = std::clamp((int)AudioAttenuationSchema::ValueOf(*live, paramCopy), 0, (int)paramCopy.choices.size() - 1);
                        return paramCopy.choices[(size_t)index];
                    },
                    [this, paramCopy, paramId](DropdownFieldElement* field) {
                        std::vector<ChoiceOption> choices;
                        for (const std::string& choice : paramCopy.choices) choices.push_back({ choice, true, "" });
                        Rectangle r = field->lastResolvedRect;
                        effectPopup.Open({ r.x, r.y + r.height }, r.width, choices);
                        effectPopupMode = EffectPopupMode::AttenuationChoice;
                        effectPopupParam = paramId;
                    });
                break;
            }
            case AttenuationParamKind::EffectName: {
                const AttenuationParamDef paramCopy = param;
                AddChoiceRow(page, param.label,
                    [attenuationName, paramCopy]() {
                        const AudioAttenuationDef* live = AudioAttenuationRegistry::Get().Find(attenuationName);
                        std::string current = live ? AudioAttenuationSchema::TextOf(*live, paramCopy) : std::string();
                        return current.empty() ? std::string("None") : current;
                    },
                    [this, paramId](DropdownFieldElement* field) {
                        effectPopupValues = AudioEffectRegistry::Get().Names();
                        std::vector<ChoiceOption> choices = { { "None", true, "" } };
                        for (const std::string& effect : effectPopupValues) choices.push_back({ effect, true, "" });
                        Rectangle r = field->lastResolvedRect;
                        effectPopup.Open({ r.x, r.y + r.height }, r.width, choices);
                        effectPopupMode = EffectPopupMode::AttenuationEffect;
                        effectPopupParam = paramId;
                    });
                break;
            }
            case AttenuationParamKind::LayerMask: {
                SettingsUI::Label(page, param.label);
                const uint32_t mask = CollisionLayers::ParseMask(AudioAttenuationSchema::TextOf(*def, param));
                auto* grid = new GridElement();
                grid->cellSpacing = 4.0f;
                int count = 0;
                for (int layerIndex : CollisionLayers::UsedIndices()) {
                    auto* cell = new SplitRowElement();
                    cell->widths = { 18.0f, 0.0f };
                    cell->gap = 6.0f;
                    cell->size = { 0.0f, 0.0f };
                    CheckBoxElement* box = SettingsUI::MakeCheckBox([attenuationName, paramId, layerIndex](bool checked) {
                        AudioAttenuationRegistry& live = AudioAttenuationRegistry::Get();
                        const AudioAttenuationDef* current = live.Find(attenuationName);
                        if (!current) return;
                        uint32_t value = 0;
                        for (const AttenuationParamDef& candidate : AudioAttenuationSchema::All()) {
                            if (candidate.id == paramId) { value = CollisionLayers::ParseMask(AudioAttenuationSchema::TextOf(*current, candidate)); break; }
                        }
                        value = checked ? (value | CollisionLayers::Bit(layerIndex)) : (value & ~CollisionLayers::Bit(layerIndex));
                        live.SetText(attenuationName, paramId, CollisionLayers::MaskToString(value));
                    });
                    box->checked = (mask & CollisionLayers::Bit(layerIndex)) != 0;
                    cell->AddChild(box);
                    TextElement* caption = SettingsUI::MakeCaption(CollisionLayers::NameAt(layerIndex));
                    caption->color = theme.textPrimary;
                    cell->AddChild(caption);
                    grid->AddChild(cell);
                    count++;
                }
                page.content->AddChild(grid);
                audioGrids.push_back({ grid, count, 150.0f, 20.0f, 180.0f });
                break;
            }
        }
    }
}

void ProjectSettingsTab::UpdateAudioPage(float contentWidth) {
    const float gridWidth = std::min(contentWidth, 760.0f);
    for (const AudioGridBinding& binding : audioGrids) {
        SettingsUI::SizeGrid(binding.grid, binding.count, gridWidth, binding.minCell, binding.rowHeight, binding.maxCell);
    }
    for (AudioSliderBinding& binding : audioSliders) {
        if (!binding.slider->IsActive() && binding.getValue) binding.slider->value = binding.getValue();
        binding.valueText->text = FormatEffectValue(binding.def, binding.slider->value);
    }
    for (AudioTextBinding& binding : audioTexts) binding.field->text = binding.getText();

    if (newEffectTypeField) {
        const std::vector<AudioEffectTypeInfo>& types = AudioEffectTypes::All();
        newEffectType = std::clamp(newEffectType, 0, (int)types.size() - 1);
        newEffectTypeField->text = types[(size_t)newEffectType].displayName;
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
