#pragma once
#include "UITheme.h"
#include "raylib.h"
#include <functional>
#include <string>
#include <vector>

class Widget;
class WidgetElement;
class VerticalBoxElement;
class SettingsButtonElement;

class SettingsLayout {
public:
    using PageBuilder = std::function<void(int category, VerticalBoxElement* content)>;
    using PageUpdater = std::function<void(int category, float contentWidth)>;

    ~SettingsLayout();

    void SetCategories(const std::vector<std::string>& names);
    void SetPageBuilder(PageBuilder builder) { buildPage = std::move(builder); }
    void SetPageUpdater(PageUpdater updater) { updatePage = std::move(updater); }
    void Invalidate() { pageDirty = true; }

    int Selected() const { return selected; }
    void Render(Rectangle area);

private:
    void BuildShell();
    void DestroyShell();

    std::vector<std::string> categories;
    int selected = 0;
    int builtCategory = -1;
    bool pageDirty = true;

    PageBuilder buildPage;
    PageUpdater updatePage;

    UITheme::Stamp themeStamp;
    Widget* chrome = nullptr;
    WidgetElement* root = nullptr;
    VerticalBoxElement* sidebar = nullptr;
    VerticalBoxElement* content = nullptr;
    std::vector<SettingsButtonElement*> categoryButtons;
};
