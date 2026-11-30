#pragma once
#include "Core/Widgets/ButtonElement.h"
#include "Core/AudioEffectTypes.h"
#include "Core/Widgets/WidgetElement.h"
#include <functional>
#include <string>
#include <vector>

class TextElement;
class VerticalBoxElement;
class GridElement;
class CheckBoxElement;

class SettingsButtonElement : public ButtonElement {
public:
    const char* GetClassName() const override { return "SettingsButtonElement"; }
    std::string GetObjectKind() const override { return "SettingsButtonElement"; }

    std::string label;
    Color textColor{ 220, 220, 220, 255 };
    Color accentColor{ 100, 160, 230, 255 };
    Color borderColor{ 0, 0, 0, 0 };
    bool active = false;
    bool leftAccentBar = false;
    bool leftAligned = false;
    int fontSize = 11;

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
};

class ColorSwatchRowElement : public ButtonElement {
public:
    const char* GetClassName() const override { return "ColorSwatchRowElement"; }
    std::string GetObjectKind() const override { return "ColorSwatchRowElement"; }

    std::string label;
    Color labelColor{ 150, 150, 160, 255 };
    Color value{ 255, 255, 255, 255 };
    Color swatchBorder{ 70, 70, 80, 255 };
    Color swatchBorderHovered{ 220, 220, 220, 255 };

    Rectangle SwatchRect() const;

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
};

class WrappedTextElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "WrappedTextElement"; }
    std::string GetObjectKind() const override { return "WrappedTextElement"; }

    std::string text;
    Color color{ 150, 150, 160, 255 };
    int fontSize = 10;
    float lineHeight = 14.0f;
    float indent = 0.0f;

    void FitToWidth(float width);

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;

private:
    std::vector<std::string> lines;
    std::string fittedText;
    float fittedWidth = -1.0f;
};

class SeparatorElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "SeparatorElement"; }
    std::string GetObjectKind() const override { return "SeparatorElement"; }

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
};

class SplitRowElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "SplitRowElement"; }
    std::string GetObjectKind() const override { return "SplitRowElement"; }

    std::vector<float> widths;
    float gap = 4.0f;
    float maxWidth = 0.0f;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override;
};

class DropdownFieldElement : public ButtonElement {
public:
    const char* GetClassName() const override { return "DropdownFieldElement"; }
    std::string GetObjectKind() const override { return "DropdownFieldElement"; }

    std::string text;
    Color textColor{ 220, 220, 220, 255 };
    Color borderColor{ 80, 80, 85, 255 };
    Color arrowColor{ 150, 150, 160, 255 };
    bool showArrow = true;

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
};

class IconPreviewElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "IconPreviewElement"; }
    std::string GetObjectKind() const override { return "IconPreviewElement"; }

    const Texture2D* texture = nullptr;
    Color backgroundColor{ 35, 35, 40, 255 };
    Color borderColor{ 80, 80, 85, 255 };

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
};

class ParamSliderElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "ParamSliderElement"; }
    std::string GetObjectKind() const override { return "ParamSliderElement"; }

    AudioEffectParamDef def;
    float value = 0.0f;
    std::function<void(float)> onChanged;
    std::function<void()> onReleased;

    bool IsActive() const { return active; }

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;

private:
    float ToT(float v) const;
    float FromT(float t) const;
    bool active = false;
};

class StepperRowElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "StepperRowElement"; }
    std::string GetObjectKind() const override { return "StepperRowElement"; }

    static StepperRowElement* Create(const std::string& label, std::function<void(float)> onStep, std::function<void(const std::string&)> onCommit);

    TextElement* valueText = nullptr;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override;
};

namespace SettingsUI {

constexpr float kLabelWidth = 190.0f;
constexpr float kControlWidth = 260.0f;
constexpr float kNumberWidth = 96.0f;
constexpr float kFormGap = 12.0f;
constexpr float kFormIndent = kLabelWidth + kFormGap;
constexpr float kListWidth = 420.0f;

struct Page {
    VerticalBoxElement* content = nullptr;
    std::vector<WrappedTextElement*>* wrapped = nullptr;
};

void Heading(Page& page, const std::string& title, const std::string& subtitle);
void Label(Page& page, const std::string& text);
WrappedTextElement* Description(Page& page, const std::string& text, bool warning = false, float indent = 0.0f);
void Spacer(Page& page, float height);
void FitWrapped(const std::vector<WrappedTextElement*>& texts, float width);

SettingsButtonElement* MakeButton(const std::string& label, std::function<void()> onClick);
DropdownFieldElement* MakeDropdown(std::function<void()> onClick);
DropdownFieldElement* MakeReadOnlyField();
TextElement* MakeTextField(const std::string& placeholder, bool numeric = false);
CheckBoxElement* MakeCheckBox(std::function<void(bool)> onToggled);
TextElement* MakeCaption(const std::string& text, float fontSize = 11.0f);
SplitRowElement* MakeRow(Page& page, std::vector<float> widths, float height = 22.0f, float maxWidth = 0.0f);
SplitRowElement* AddFormRow(Page& page, const std::string& label, WidgetElement* control, float controlWidth = kControlWidth, float height = 22.0f);
void SizeGrid(GridElement* grid, int itemCount, float contentWidth, float minCellWidth, float rowHeight, float maxCellWidth = 0.0f);

}
