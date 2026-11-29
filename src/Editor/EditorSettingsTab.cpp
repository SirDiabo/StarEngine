#include "EditorSettingsTab.h"
#include "MenuBar.h"
#include "SettingsWidgets.h"
#include "UITheme.h"
#include "NativeFileDialog.h"
#include "Runtime/DebugDraw.h"
#include "Core/Widgets/BoxElement.h"
#include "Core/Widgets/GridElement.h"
#include "Core/Widgets/TextElement.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

namespace {

std::string StarEngineDir() {
    return (std::filesystem::path(getenv("USERPROFILE") ? getenv("USERPROFILE") :
            (getenv("HOME") ? getenv("HOME") : ".")) / ".starengine").string();
}

void AddTitle(VerticalBoxElement* content, const char* title, const char* subtitle) {
    const UIPalette& theme = UITheme::Get();

    auto* titleText = new TextElement();
    titleText->text = title;
    titleText->fontSize = 14.0f;
    titleText->color = theme.accent;
    titleText->anchor = { 0.0f, 0.5f };
    titleText->pivot = { 0.0f, 0.5f };
    titleText->size = { 0.0f, 22.0f };
    content->AddChild(titleText);

    auto* subtitleText = new TextElement();
    subtitleText->text = subtitle;
    subtitleText->fontSize = 11.0f;
    subtitleText->color = theme.textSecondary;
    subtitleText->anchor = { 0.0f, 0.5f };
    subtitleText->pivot = { 0.0f, 0.5f };
    subtitleText->size = { 0.0f, 18.0f };
    content->AddChild(subtitleText);
}

void AddSpacer(VerticalBoxElement* content, float height) {
    auto* spacer = new WidgetElement();
    spacer->size = { 0.0f, height };
    content->AddChild(spacer);
}

SettingsButtonElement* MakeButton(const char* label, std::function<void()> onClick) {
    const UIPalette& theme = UITheme::Get();
    auto* button = new SettingsButtonElement();
    button->size = { 0.0f, 0.0f };
    button->label = label;
    button->defaultColor = theme.buttonBg;
    button->hoveredColor = theme.buttonHover;
    button->pressedColor = theme.buttonPressed;
    button->selectedColor = theme.surfaceSelected;
    button->textColor = theme.buttonText;
    button->borderColor = theme.buttonBorder;
    button->accentColor = theme.accent;
    button->onActivated = std::move(onClick);
    return button;
}

void SizeGrid(GridElement* grid, int itemCount, float contentWidth, float minCellWidth, float rowHeight) {
    const float spacing = grid->cellSpacing;
    int columns = std::max(1, (int)std::floor((contentWidth + spacing) / (minCellWidth + spacing)));
    columns = std::min(columns, std::max(1, itemCount));
    int rows = (itemCount + columns - 1) / columns;
    grid->columns = columns;
    grid->columnWidth = std::max(0.0f, (contentWidth - spacing * (float)(columns - 1)) / (float)columns);
    grid->rowHeight = rowHeight;
    grid->size = { 0.0f, rows > 0 ? (float)rows * rowHeight + (float)(rows - 1) * spacing : 0.0f };
}

}

void EditorSettingsTab::Initialize() {
    title     = "Editor Settings";
    permanent = false;
    layout.SetCategories({ "Style", "Debug" });
    layout.SetPageBuilder([this](int category, VerticalBoxElement* content) {
        presetGrid = nullptr;
        colorGrid = nullptr;
        customButton = nullptr;
        presetButtons.clear();
        colorRows.clear();
        collisionRow = nullptr;
        traceRow = nullptr;
        if (category == 0) BuildStylePage(content);
        else if (category == 1) BuildDebugPage(content);
    });
    layout.SetPageUpdater([this](int category, float contentWidth) {
        if (category == 0) UpdateStylePage(contentWidth);
        else if (category == 1) UpdateDebugPage();
    });
}

void EditorSettingsTab::Render(float x, float y, float width, float height) {
    layout.Render({ x, y, width, height });
    PollColorPicker();
}

void EditorSettingsTab::BuildStylePage(VerticalBoxElement* content) {
    AddTitle(content, "Theme", "Editor color scheme. Custom imports a theme file; you can export your own below.");

    presetGrid = new GridElement();
    presetGrid->cellSpacing = 6.0f;
    customButton = MakeButton("Custom", []() {
        std::string path = NativeFileDialog::OpenFile("Import Theme", StarEngineDir(), "StarEngine Theme", "*.startheme");
        if (!path.empty()) UITheme::ImportFromFile(path);
    });
    presetGrid->AddChild(customButton);
    for (int i = 0; i < UITheme::PresetCount(); i++) {
        SettingsButtonElement* button = MakeButton(UITheme::PresetName(i), [i]() { UITheme::SetPreset(i); });
        presetGrid->AddChild(button);
        presetButtons.push_back(button);
    }
    content->AddChild(presetGrid);

    AddSpacer(content, 14.0f);
    AddTitle(content, "Colors", "Individual overrides for the active preset. Click a swatch to edit; changed colors are marked with *.");

    colorGrid = new GridElement();
    colorGrid->cellSpacing = 4.0f;
    const UIPalette& theme = UITheme::Get();
    for (int i = 0; i < UITheme::FieldCount(); i++) {
        auto* row = new ColorSwatchRowElement();
        row->size = { 0.0f, 0.0f };
        row->label = UITheme::Field(i).name;
        row->defaultColor = theme.buttonBg;
        row->hoveredColor = theme.surfaceHover;
        row->pressedColor = theme.surfaceHover;
        row->selectedColor = theme.surfaceHover;
        row->labelColor = theme.textSecondary;
        row->swatchBorder = theme.fieldBorder;
        row->swatchBorderHovered = theme.textPrimary;
        row->onActivated = [this, i, row]() {
            if (colorPicker.IsOpen()) return;
            Rectangle swatch = row->SwatchRect();
            colorPicker.Open({ swatch.x + swatch.width, swatch.y }, UITheme::Get().*(UITheme::Field(i).member));
            editingColorField = i;
        };
        colorGrid->AddChild(row);
        colorRows.push_back(row);
    }
    content->AddChild(colorGrid);

    AddSpacer(content, 6.0f);
    auto* buttonRow = new BoxElement();
    buttonRow->axis = BoxAxis::Horizontal;
    buttonRow->childSpacing = 8.0f;
    buttonRow->size = { 0.0f, 26.0f };

    SettingsButtonElement* reset = MakeButton("Reset Colors", []() { UITheme::ClearAllOverrides(); });
    reset->size = { 130.0f, 0.0f };
    buttonRow->AddChild(reset);

    SettingsButtonElement* exportButton = MakeButton("Export Theme...", []() {
        std::string path = NativeFileDialog::SaveFile("Export Theme", StarEngineDir(), "my_theme.startheme", "StarEngine Theme", "*.startheme");
        if (path.empty()) return;
        if (path.size() < 10 || path.substr(path.size() - 10) != ".startheme") path += ".startheme";
        UITheme::ExportToFile(path);
    });
    exportButton->size = { 150.0f, 0.0f };
    buttonRow->AddChild(exportButton);
    content->AddChild(buttonRow);
    AddSpacer(content, 16.0f);
}

void EditorSettingsTab::BuildDebugPage(VerticalBoxElement* content) {
    AddTitle(content, "Debug Lines", "Thickness in screen pixels for debug drawing in the viewport.");
    AddSpacer(content, 6.0f);

    auto makeRow = [content](const char* label, float* target) {
        StepperRowElement* row = StepperRowElement::Create(label,
            [target](float delta) {
                float next = DebugDraw::ClampWidth(*target + delta);
                if (next == *target) return;
                *target = next;
                DebugDraw::SaveSettings();
            },
            [target](const std::string& text) {
                float next = DebugDraw::ClampWidth((float)atof(text.c_str()));
                if (next != *target) {
                    *target = next;
                    DebugDraw::SaveSettings();
                }
            });
        row->size = { 0.0f, 26.0f };
        content->AddChild(row);
        return row;
    };
    collisionRow = makeRow("Collision shape line width (px)", &DebugDraw::collisionShapeLineWidth);
    traceRow = makeRow("Line trace line width (px)", &DebugDraw::lineTraceLineWidth);
}

void EditorSettingsTab::UpdateStylePage(float contentWidth) {
    const UIPalette& theme = UITheme::Get();
    if (!presetGrid || !colorGrid) return;

    int active = UITheme::GetPresetIndex();
    auto styleOption = [&](SettingsButtonElement* button, bool isActive) {
        button->active = isActive;
        button->defaultColor = isActive ? theme.surfaceSelected : theme.buttonBg;
        button->selectedColor = isActive ? theme.surfaceSelected : theme.buttonHover;
        button->textColor = isActive ? theme.textPrimary : theme.textSecondary;
    };
    styleOption(customButton, active == -1);
    for (int i = 0; i < (int)presetButtons.size(); i++) styleOption(presetButtons[i], i == active);

    SizeGrid(presetGrid, (int)presetButtons.size() + 1, contentWidth, 130.0f, 26.0f);
    SizeGrid(colorGrid, (int)colorRows.size(), contentWidth, 300.0f, 26.0f);

    for (int i = 0; i < (int)colorRows.size(); i++) {
        const UIColorFieldInfo& field = UITheme::Field(i);
        ColorSwatchRowElement* row = colorRows[i];
        row->value = (colorPicker.IsOpen() && editingColorField == i) ? colorPicker.GetLiveColor() : theme.*(field.member);
        row->label = std::string(field.name) + (UITheme::HasOverride(i) ? " *" : "");
    }
}

void EditorSettingsTab::UpdateDebugPage() {
    auto show = [](StepperRowElement* row, float value) {
        if (!row || !row->valueText || row->valueText->isEditing) return;
        char text[24];
        std::snprintf(text, sizeof(text), "%.0f", value);
        row->valueText->text = text;
    };
    show(collisionRow, DebugDraw::collisionShapeLineWidth);
    show(traceRow, DebugDraw::lineTraceLineWidth);
}

void EditorSettingsTab::PollColorPicker() {
    if (colorPicker.IsOpen()) {
        Color result;
        bool confirmed = false;
        if (colorPicker.Render(result, confirmed)) {
            if (confirmed && editingColorField >= 0) UITheme::SetOverride(editingColorField, result);
            editingColorField = -1;
        }
    } else {
        editingColorField = -1;
    }
}

void EditorSettingsTab::BuildMenus(MenuBar* menuBar) {
    menuBar->SetMenus({
        { "File",   { "Save Project" } },
        { "Edit",   { } },
        { "Window", { } },
        { "Help",   { "Support", "GitHub", "About" } },
    });
}
