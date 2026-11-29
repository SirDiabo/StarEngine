#include "SettingsLayout.h"
#include "SettingsWidgets.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "Core/Widgets/Widget.h"
#include "Core/Widgets/WidgetInput.h"
#include <algorithm>

namespace {

constexpr float kSidebarWidth = 180.0f;
constexpr float kCategoryHeight = 30.0f;
constexpr float kContentPadX = 24.0f;
constexpr float kContentPadY = 16.0f;

}

SettingsLayout::~SettingsLayout() {
    DestroyShell();
}

void SettingsLayout::DestroyShell() {
    delete chrome;
    chrome = nullptr;
    root = nullptr;
    sidebar = nullptr;
    content = nullptr;
    categoryButtons.clear();
}

void SettingsLayout::SetCategories(const std::vector<std::string>& names) {
    categories = names;
    if (selected >= (int)categories.size()) selected = 0;
    DestroyShell();
    pageDirty = true;
}

void SettingsLayout::BuildShell() {
    themeStamp.Mark();
    chrome = new Widget();
    root = new WidgetElement();
    chrome->SetRoot(root);

    sidebar = new VerticalBoxElement();
    sidebar->childSpacing = 0.0f;
    root->AddChild(sidebar);

    categoryButtons.clear();
    for (int i = 0; i < (int)categories.size(); i++) {
        auto* button = new SettingsButtonElement();
        button->label = categories[i];
        button->size = { 0.0f, kCategoryHeight };
        button->leftAccentBar = true;
        button->leftAligned = true;
        button->onActivated = [this, i]() { selected = i; };
        sidebar->AddChild(button);
        categoryButtons.push_back(button);
    }

    content = new VerticalBoxElement();
    content->scrollEnabled = true;
    content->childSpacing = 6.0f;
    root->AddChild(content);
    pageDirty = true;
}

void SettingsLayout::Render(Rectangle area) {
    const UIPalette& theme = UITheme::Get();

    float keptScroll = 0.0f;
    if (chrome && themeStamp.Outdated()) {
        keptScroll = content->scrollOffset;
        DestroyShell();
        BuildShell();
        content->scrollOffset = keptScroll;
    }
    if (!chrome) BuildShell();

    if (pageDirty || builtCategory != selected) {
        if (builtCategory != selected) content->scrollOffset = 0.0f;
        content->ClearChildren();
        if (buildPage) buildPage(selected, content);
        builtCategory = selected;
        pageDirty = false;
    }

    const float sidebarWidth = std::min(kSidebarWidth, area.width * 0.4f);
    const float contentWidth = std::max(0.0f, area.width - sidebarWidth - kContentPadX * 2.0f);

    sidebar->offset = { 0.0f, 0.0f };
    sidebar->size = { sidebarWidth, area.height };
    sidebar->backgroundColor = theme.tabBar;
    content->offset = { sidebarWidth + kContentPadX, kContentPadY };
    content->size = { contentWidth, std::max(0.0f, area.height - kContentPadY * 2.0f) };

    for (int i = 0; i < (int)categoryButtons.size(); i++) {
        SettingsButtonElement* button = categoryButtons[i];
        bool active = i == selected;
        button->active = active;
        button->defaultColor = active ? theme.surfaceSelected : theme.tabBar;
        button->hoveredColor = theme.surfaceHover;
        button->pressedColor = theme.buttonPressed;
        button->selectedColor = active ? theme.surfaceSelected : theme.surfaceHover;
        button->textColor = active ? theme.textPrimary : theme.textSecondary;
        button->accentColor = theme.accent;
    }

    if (updatePage) updatePage(selected, contentWidth);

    DrawRectangleRec(area, theme.panelBg);

    float dt = GetFrameTime();
    chrome->Tick(dt, area, 1.0f);
    WidgetInput::ProcessInput(chrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    chrome->Draw(area, 1.0f);

    DrawRectangleLinesEx(area, 1, theme.panelBorder);
}
