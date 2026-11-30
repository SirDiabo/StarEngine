#pragma once
#include "EditorTab.h"
#include "SettingsLayout.h"
#include "ColorPickerPopup.h"
#include <vector>

class MenuBar;
class GridElement;
class VerticalBoxElement;
class SettingsButtonElement;
class ColorSwatchRowElement;
class StepperRowElement;
class WrappedTextElement;

class EditorSettingsTab : public EditorTab {
public:
    void Initialize() override;
    void Render(float x, float y, float width, float height) override;
    void BuildMenus(MenuBar* menuBar) override;

private:
    void BuildStylePage(VerticalBoxElement* content);
    void BuildDebugPage(VerticalBoxElement* content);
    void UpdateStylePage(float contentWidth);
    void UpdateDebugPage(float contentWidth);
    void PollColorPicker();

    SettingsLayout layout;
    std::vector<WrappedTextElement*> wrapped;

    GridElement* presetGrid = nullptr;
    GridElement* colorGrid = nullptr;
    SettingsButtonElement* customButton = nullptr;
    std::vector<SettingsButtonElement*> presetButtons;
    std::vector<ColorSwatchRowElement*> colorRows;
    StepperRowElement* collisionRow = nullptr;
    StepperRowElement* traceRow = nullptr;

    ColorPickerPopup colorPicker;
    int editingColorField = -1;
};
