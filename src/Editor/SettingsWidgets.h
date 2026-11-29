#pragma once
#include "Core/Widgets/ButtonElement.h"
#include "Core/Widgets/WidgetElement.h"
#include <functional>
#include <string>

class TextElement;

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

class StepperRowElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "StepperRowElement"; }
    std::string GetObjectKind() const override { return "StepperRowElement"; }

    static StepperRowElement* Create(const std::string& label, std::function<void(float)> onStep, std::function<void(const std::string&)> onCommit);

    TextElement* valueText = nullptr;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override;
};
