#include "SettingsWidgets.h"
#include "UITheme.h"
#include "Core/Widgets/ScissorStack.h"
#include "Core/Widgets/TextElement.h"
#include "raylib.h"
#include <algorithm>

void SettingsButtonElement::OnDrawSelf(Rectangle rect, float uiScale) {
    ButtonElement::OnDrawSelf(rect, uiScale);
    if (borderColor.a > 0) DrawRectangleLinesEx(rect, 1, active ? accentColor : borderColor);
    if (leftAccentBar && active) DrawRectangle((int)rect.x, (int)rect.y, 3, (int)rect.height, accentColor);

    ScissorStack::Push(rect);
    int width = MeasureText(label.c_str(), fontSize);
    float x = leftAligned ? rect.x + 14.0f : rect.x + (rect.width - (float)width) * 0.5f;
    if (x < rect.x + 4.0f) x = rect.x + 4.0f;
    DrawText(label.c_str(), (int)x, (int)(rect.y + (rect.height - (float)fontSize) * 0.5f), fontSize, textColor);
    ScissorStack::Pop();
}

Rectangle ColorSwatchRowElement::SwatchRect() const {
    float size = std::max(0.0f, lastResolvedRect.height - 6.0f);
    return { lastResolvedRect.x + lastResolvedRect.width - size - 4.0f, lastResolvedRect.y + 3.0f, size, size };
}

void ColorSwatchRowElement::OnDrawSelf(Rectangle rect, float uiScale) {
    ButtonElement::OnDrawSelf(rect, uiScale);

    ScissorStack::Push(rect);
    DrawText(label.c_str(), (int)rect.x + 8, (int)(rect.y + (rect.height - 11.0f) * 0.5f), 11, labelColor);
    ScissorStack::Pop();

    float size = std::max(0.0f, rect.height - 6.0f);
    Rectangle swatch = { rect.x + rect.width - size - 4.0f, rect.y + 3.0f, size, size };
    if (value.a < 255) {
        DrawRectangleRec(swatch, Color{ 205, 205, 205, 255 });
        const float cell = 5.0f;
        int iy = 0;
        for (float y = 0.0f; y < swatch.height; y += cell, iy++) {
            int ix = 0;
            for (float x = 0.0f; x < swatch.width; x += cell, ix++) {
                if (((ix + iy) & 1) == 0) continue;
                DrawRectangleRec(Rectangle{ swatch.x + x, swatch.y + y, std::min(cell, swatch.width - x), std::min(cell, swatch.height - y) }, Color{ 140, 140, 140, 255 });
            }
        }
    }
    DrawRectangleRec(swatch, value);
    bool hovered = CheckCollisionPointRec(GetMousePosition(), swatch);
    DrawRectangleLinesEx(swatch, hovered ? 2 : 1, hovered ? swatchBorderHovered : swatchBorder);
}

StepperRowElement* StepperRowElement::Create(const std::string& label, std::function<void(float)> onStep, std::function<void(const std::string&)> onCommit) {
    const UIPalette& theme = UITheme::Get();
    auto* row = new StepperRowElement();

    auto* text = new TextElement();
    text->text = label;
    text->fontSize = 11.0f;
    text->color = theme.textSecondary;
    text->anchor = { 0.0f, 0.5f };
    text->pivot = { 0.0f, 0.5f };
    text->offset = { 4.0f, 0.0f };
    text->size = { 0.0f, 22.0f };
    row->AddChild(text);

    auto makeStep = [&](const char* glyph, float delta) {
        auto* button = new SettingsButtonElement();
        button->label = glyph;
        button->defaultColor = theme.buttonBg;
        button->hoveredColor = theme.buttonHover;
        button->pressedColor = theme.buttonPressed;
        button->selectedColor = theme.surfaceSelected;
        button->textColor = theme.buttonText;
        button->borderColor = theme.buttonBorder;
        button->accentColor = theme.buttonBorder;
        button->onActivated = [onStep, delta]() { if (onStep) onStep(delta); };
        return button;
    };
    row->AddChild(makeStep("-", -1.0f));

    auto* value = new TextElement();
    value->editable = true;
    value->numericOnly = true;
    value->fontSize = 11.0f;
    value->backgroundColor = theme.fieldBg;
    value->borderColor = theme.fieldBorder;
    value->editingBorderColor = theme.accent;
    value->color = theme.textPrimary;
    value->onTextCommitted = [onCommit](const std::string& committed) { if (onCommit) onCommit(committed); };
    row->AddChild(value);
    row->valueText = value;

    row->AddChild(makeStep("+", 1.0f));
    return row;
}

Rectangle StepperRowElement::ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const {
    const float buttonW = 24.0f * uiScale;
    const float valueW = 64.0f * uiScale;
    const float gap = 4.0f * uiScale;
    const float h = std::min(22.0f * uiScale, ownRect.height);
    const float y = ownRect.y + (ownRect.height - h) * 0.5f;
    const float right = ownRect.x + ownRect.width;
    const float plusX = right - buttonW;
    const float valueX = plusX - gap - valueW;
    const float minusX = valueX - gap - buttonW;
    if (childIndex == 0) return { ownRect.x, ownRect.y, std::max(0.0f, minusX - gap - ownRect.x), ownRect.height };
    if (childIndex == 1) return { minusX, y, buttonW, h };
    if (childIndex == 2) return { valueX, y, valueW, h };
    return { plusX, y, buttonW, h };
}
