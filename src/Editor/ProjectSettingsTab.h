#pragma once
#include "EditorTab.h"
#include "Editor/ConfirmPopup.h"
#include "Core/Project.h"
#include "AssetPickerPopup.h"
#include "ChoicePopup.h"
#include "SettingsLayout.h"
#include "SettingsWidgets.h"
#include "Core/SaveMigration.h"
#include "Core/AudioEffectTypes.h"
#include "Core/ModuleSettingsPages.h"
#include "Core/ShadingTechniqueRegistry.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

class MenuBar;
class Widget;
class TextElement;
class GridElement;
class CheckBoxElement;
class VerticalBoxElement;
class SettingsButtonElement;
class DropdownFieldElement;
class IconPreviewElement;
class ParamSliderElement;
class WrappedTextElement;

class ProjectSettingsTab : public EditorTab {
public:
    static constexpr int kBuiltInCategoryCount = 7;

    ~ProjectSettingsTab() override;
    void Initialize() override;
    void Render(float x, float y, float width, float height) override;
    void BuildMenus(MenuBar* menuBar) override;

private:
    void RefreshFromProject();

    void BuildPage(int category, VerticalBoxElement* content);
    void UpdatePage(int category, float contentWidth);
    void PollPopups();

    void BuildGeneralPage(SettingsUI::Page& page);
    void BuildMapsPage(SettingsUI::Page& page);
    void BuildRenderingPage(SettingsUI::Page& page);
    void BuildSaveFilesPage(SettingsUI::Page& page);
    void BuildMigrationSection(SettingsUI::Page& page);
    void BuildCollisionPage(SettingsUI::Page& page);
    void BuildModuleRows(SettingsUI::Page& page, int firstRow = 0);
    void BuildNetworkingPage(SettingsUI::Page& page);
    void BuildHostedRows(SettingsUI::Page& page, const std::string& tab);
    void BuildModulePage(SettingsUI::Page& page, int pageIndex);
    void BuildModuleList(SettingsUI::Page& page, int rowIndex);
    std::string ApplyModuleList(const ModuleSettingRow& row, const ModuleSettingRow::ListEntries& entries);
    void CommitModuleListEntry(int rowIndex, int entryIndex, const std::string& text, bool isKey);
    void UpdateModuleRows();

    void UpdateGeneralPage();
    void UpdateRenderingPage();
    void UpdateSaveFilesPage(float contentWidth);
    void UpdateCollisionPage();
    void CheckStructuralChanges();
    void CommitMigrations();

    void BuildAudioPage(SettingsUI::Page& page);
    void BuildBusSection(SettingsUI::Page& page);
    void BuildEffectsSection(SettingsUI::Page& page);
    void BuildAttenuationSection(SettingsUI::Page& page);
    void UpdateAudioPage(float contentWidth);
    void NormalizeAudioSelection();
    std::string AudioSignature() const;
    void AddSliderRow(SettingsUI::Page& page, const std::string& label, const AudioEffectParamDef& def,
                      std::function<float()> getValue, std::function<void(float)> setLive, std::function<void()> save);
    DropdownFieldElement* AddChoiceRow(SettingsUI::Page& page, const std::string& label, std::function<std::string()> getText,
                                       std::function<void(DropdownFieldElement*)> onOpen);

    SettingsLayout layout;
    std::vector<WrappedTextElement*> wrapped;

    Texture2D iconPreview{};
    std::string iconPreviewSource;
    std::string iconError;
    IconPreviewElement* iconPreviewElement = nullptr;
    DropdownFieldElement* projectNameField = nullptr;
    TextElement* gameVersionField = nullptr;
    WrappedTextElement* gameVersionErrorText = nullptr;
    std::string gameVersionError;
    SettingsButtonElement* iconResetButton = nullptr;
    WrappedTextElement* iconErrorText = nullptr;

    AssetPickerPopup mapPicker;
    AssetPickerPopup gameMapPicker;
    DropdownFieldElement* mapField = nullptr;
    struct EngineSlot {
        const char* label;
        const char* base;
        std::string ProjectSettings::* value;
        DropdownFieldElement* field = nullptr;
    };
    EngineSlot slots[3] = {
        { "Game Actor", "Game", &ProjectSettings::gameActorClass },
        { "Default Mode Actor", "Mode", &ProjectSettings::modeActorClass },
        { "Default Player Actor", "Player", &ProjectSettings::playerActorClass },
    };
    ChoicePopup slotPopup;
    ConfirmPopup deleteGameActorPopup;
    int openSlot = 0;
    std::vector<std::string> slotClasses;
    std::vector<std::string> slotInterfaces;
    TextElement* gameActorName = nullptr;
    SplitRowElement* gameActorNameRow = nullptr;
    SplitRowElement* gameActorButtons = nullptr;
    WrappedTextElement* gameActorError = nullptr;
    std::string gameActorMessage;
    void OpenSlotChoices(int slot);
    void ApplySlotChoice(int choice);
    void RenameGameActor(const std::string& name);
    void DeleteGameActor();
    DropdownFieldElement* gameMapField = nullptr;

    ChoicePopup rendererPopup;
    ChoicePopup splitPopup;
    ChoicePopup shadingTypePopup;
    ChoicePopup moduleChoicePopup;
    DropdownFieldElement* rendererField = nullptr;
    DropdownFieldElement* splitField = nullptr;
    DropdownFieldElement* shadingField = nullptr;
    TextElement* renderScaleField = nullptr;
    std::vector<std::string> shadingOptionIds;
    std::string builtShadingId;
    std::vector<ModuleSettingRow> moduleRows;
    std::vector<DropdownFieldElement*> moduleChoiceFields;
    std::vector<TextElement*> moduleNumberFields;
    std::vector<CheckBoxElement*> moduleToggleBoxes;
    std::vector<TextElement*> moduleTextFields;
    std::vector<ModuleSettingsPage> modulePages;
    std::vector<ModuleSettingsPage> hostedPages;
    std::vector<std::string> categoryNames;
    int moduleChoiceRow = -1;
    std::vector<std::pair<std::string, std::string>> moduleListDrafts;
    std::string moduleListError;
    int moduleListErrorPage = -1;

    std::string saveFilesSignature;
    std::string newSaveFileName;
    TextElement* newSaveNameField = nullptr;

    std::vector<int> builtLayerIndices;
    std::string newLayerName;
    TextElement* newLayerField = nullptr;

    std::vector<SaveMigration::MigrationStep> migrationSteps;
    int migrationVersion = 1;
    int selectedMigrationStep = -1;
    bool migrationsLoaded = false;
    GridElement* migrationStepGrid = nullptr;
    int migrationStepCount = 0;
    TextElement* migrationVersionText = nullptr;

    enum class EffectPopupMode { None, NewType, ParamChoice, BusAdd, AttenuationChoice, AttenuationEffect };
    ChoicePopup effectPopup;
    EffectPopupMode effectPopupMode = EffectPopupMode::None;
    std::string effectPopupBus;
    std::string effectPopupParam;
    std::vector<std::string> effectPopupValues;
    int lastCategory = -1;

    struct AudioSliderBinding {
        ParamSliderElement* slider = nullptr;
        TextElement* valueText = nullptr;
        AudioEffectParamDef def;
        std::function<float()> getValue;
    };
    struct AudioGridBinding {
        GridElement* grid = nullptr;
        int count = 0;
        float minCell = 150.0f;
        float rowHeight = 22.0f;
        float maxCell = 0.0f;
    };
    struct AudioTextBinding {
        DropdownFieldElement* field = nullptr;
        std::function<std::string()> getText;
    };
    std::vector<AudioSliderBinding> audioSliders;
    std::vector<AudioGridBinding> audioGrids;
    std::vector<AudioTextBinding> audioTexts;
    std::string audioSignature;
    std::string selectedEffect;
    std::string selectedAttenuation;
    std::string newBusName;
    std::string newEffectName;
    std::string newAttenuationName;
    int newEffectType = 0;
    TextElement* newBusField = nullptr;
    TextElement* newEffectField = nullptr;
    TextElement* newAttenuationField = nullptr;
    DropdownFieldElement* newEffectTypeField = nullptr;
};
