#include "SettingsWidgets.h"
#include "UITheme.h"
#include "Core/Widgets/ScissorStack.h"
#include "Core/Widgets/WidgetInput.h"
#include "Core/Widgets/CheckBoxElement.h"
#include "Core/Widgets/GridElement.h"
#include "Core/Widgets/TextElement.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "PopupWindow.h"
#include "raylib.h"
#include <algorithm>
#include <cmath>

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

void WrappedTextElement::FitToWidth(float width) {
    width = std::max(width, 40.0f);
    if (text == fittedText && width == fittedWidth) return;
    fittedText = text;
    fittedWidth = width;
    lines = PopupWindow::WrapText(text, fontSize, std::max(40.0f, width - indent));
    size.y = (float)lines.size() * lineHeight + 2.0f;
}

void WrappedTextElement::OnDrawSelf(Rectangle rect, float uiScale) {
    float y = rect.y + 1.0f;
    for (const std::string& line : lines) {
        DrawText(line.c_str(), (int)(rect.x + indent), (int)y, fontSize, color);
        y += lineHeight;
    }
}

void SeparatorElement::OnDrawSelf(Rectangle rect, float uiScale) {
    DrawRectangleRec({ rect.x, rect.y, rect.width, 1.0f }, UITheme::Get().panelBorder);
}

Rectangle SplitRowElement::ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const {
    const int count = (int)GetChildren().size();
    if (maxWidth > 0.0f) ownRect.width = std::min(ownRect.width, maxWidth * uiScale);
    float fixedTotal = 0.0f;
    int flexCount = 0;
    for (int i = 0; i < count; i++) {
        float w = i < (int)widths.size() ? widths[i] : 0.0f;
        if (w > 0.0f) fixedTotal += w * uiScale;
        else flexCount++;
    }
    const float gapPx = gap * uiScale;
    const float free = ownRect.width - fixedTotal - gapPx * (float)std::max(0, count - 1);
    const float flexWidth = flexCount > 0 ? std::max(0.0f, free / (float)flexCount) : 0.0f;

    float x = ownRect.x;
    for (int i = 0; i < count; i++) {
        float w = i < (int)widths.size() ? widths[i] : 0.0f;
        float actual = w > 0.0f ? std::min(w * uiScale, ownRect.width) : flexWidth;
        if (i == childIndex) return { x, ownRect.y, actual, ownRect.height };
        x += actual + gapPx;
    }
    return ownRect;
}

void DropdownFieldElement::OnDrawSelf(Rectangle rect, float uiScale) {
    ButtonElement::OnDrawSelf(rect, uiScale);
    DrawRectangleLinesEx(rect, 1, borderColor);

    ScissorStack::Push(rect);
    DrawText(text.c_str(), (int)rect.x + 6, (int)(rect.y + (rect.height - 12.0f) * 0.5f), 12, textColor);
    ScissorStack::Pop();

    if (showArrow) {
        float cx = rect.x + rect.width - 12.0f;
        float cy = rect.y + rect.height * 0.5f;
        DrawTriangle({ cx - 4.0f, cy - 2.0f }, { cx, cy + 3.0f }, { cx + 4.0f, cy - 2.0f }, arrowColor);
    }
}

float ParamSliderElement::ToT(float v) const {
    const bool logScale = def.minValue > 0.0f && def.maxValue / def.minValue >= 40.0f;
    float t = logScale ? std::log(std::max(v, def.minValue) / def.minValue) / std::log(def.maxValue / def.minValue)
                       : (v - def.minValue) / (def.maxValue - def.minValue);
    return std::clamp(t, 0.0f, 1.0f);
}

float ParamSliderElement::FromT(float t) const {
    const bool logScale = def.minValue > 0.0f && def.maxValue / def.minValue >= 40.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    float v = logScale ? def.minValue * std::pow(def.maxValue / def.minValue, t) : def.minValue + t * (def.maxValue - def.minValue);
    return AudioEffectTypes::ClampParam(def, v);
}

void ParamSliderElement::OnDrawSelf(Rectangle rect, float uiScale) {
    const UIPalette& theme = UITheme::Get();
    const Rectangle track = { rect.x, rect.y + (rect.height - 12.0f) * 0.5f, rect.width, 12.0f };
    const Rectangle hit = { track.x - 4.0f, track.y - 5.0f, track.width + 8.0f, track.height + 10.0f };
    const Vector2 mouse = GetMousePosition();
    const std::vector<Rectangle>& clipStack = ScissorStack::Stack();
    const bool insideClip = clipStack.empty() || CheckCollisionPointRec(mouse, clipStack.back());
    const bool hovered = !WidgetInput::IsMouseBlocked() && insideClip && CheckCollisionPointRec(mouse, hit);

    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !active) active = true;
    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        value = def.defaultValue;
        if (onChanged) onChanged(value);
        if (onReleased) onReleased();
    }
    if (active) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float next = FromT((mouse.x - track.x) / track.width);
            if (next != value) {
                value = next;
                if (onChanged) onChanged(value);
            }
        } else {
            active = false;
            if (onReleased) onReleased();
        }
    }

    DrawRectangleRec(track, theme.fieldBg);
    DrawRectangleLinesEx(track, 1, theme.fieldBorder);
    const float t = ToT(value);
    DrawRectangleRec({ track.x + 1.0f, track.y + 1.0f, (track.width - 2.0f) * t, track.height - 2.0f }, Fade(theme.accent, 0.55f));
    DrawRectangleRec({ track.x + (track.width - 4.0f) * t, track.y - 2.0f, 4.0f, track.height + 4.0f }, hovered || active ? theme.textPrimary : theme.accent);
}

void IconPreviewElement::OnDrawSelf(Rectangle rect, float uiScale) {
    DrawRectangleRec(rect, backgroundColor);
    DrawRectangleLinesEx(rect, 1, borderColor);
    if (texture && texture->id != 0) {
        DrawTexturePro(*texture, { 0, 0, (float)texture->width, (float)texture->height },
                       { rect.x + 4, rect.y + 4, rect.width - 8, rect.height - 8 }, { 0, 0 }, 0.0f, WHITE);
    }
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
    value->allowNewlines = false;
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

namespace SettingsUI {

void Heading(Page& page, const std::string& title, const std::string& subtitle) {
    const UIPalette& theme = UITheme::Get();
    auto* titleText = new TextElement();
    titleText->text = title;
    titleText->fontSize = 14.0f;
    titleText->color = theme.sectionHeader;
    titleText->anchor = { 0.0f, 0.5f };
    titleText->pivot = { 0.0f, 0.5f };
    titleText->size = { 0.0f, 24.0f };
    page.content->AddChild(titleText);

    auto* separator = new SeparatorElement();
    separator->size = { 0.0f, 1.0f };
    page.content->AddChild(separator);

    if (!subtitle.empty()) Description(page, subtitle);
}

void Label(Page& page, const std::string& text) {
    page.content->AddChild(MakeCaption(text));
}

WrappedTextElement* Description(Page& page, const std::string& text, bool warning, float indent) {
    const UIPalette& theme = UITheme::Get();
    auto* element = new WrappedTextElement();
    element->text = text;
    element->indent = indent;
    element->color = warning ? theme.accent : theme.textSecondary;
    element->size = { 0.0f, 16.0f };
    page.content->AddChild(element);
    if (page.wrapped) page.wrapped->push_back(element);
    return element;
}

void Spacer(Page& page, float height) {
    auto* spacer = new WidgetElement();
    spacer->size = { 0.0f, height };
    page.content->AddChild(spacer);
}

void FitWrapped(const std::vector<WrappedTextElement*>& texts, float width) {
    for (WrappedTextElement* element : texts) element->FitToWidth(width);
}

SettingsButtonElement* MakeButton(const std::string& label, std::function<void()> onClick) {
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

DropdownFieldElement* MakeDropdown(std::function<void()> onClick) {
    const UIPalette& theme = UITheme::Get();
    auto* field = new DropdownFieldElement();
    field->size = { 0.0f, 22.0f };
    field->defaultColor = theme.fieldBg;
    field->hoveredColor = theme.surfaceHover;
    field->pressedColor = theme.surfaceHover;
    field->selectedColor = theme.surfaceHover;
    field->textColor = theme.textPrimary;
    field->borderColor = theme.fieldBorder;
    field->arrowColor = theme.textSecondary;
    field->onActivated = std::move(onClick);
    return field;
}

DropdownFieldElement* MakeReadOnlyField() {
    const UIPalette& theme = UITheme::Get();
    DropdownFieldElement* field = MakeDropdown(nullptr);
    field->hoveredColor = theme.fieldBg;
    field->pressedColor = theme.fieldBg;
    field->selectedColor = theme.fieldBg;
    field->showArrow = false;
    return field;
}

TextElement* MakeTextField(const std::string& placeholder, bool numeric) {
    const UIPalette& theme = UITheme::Get();
    auto* field = new TextElement();
    field->size = { 0.0f, 0.0f };
    field->editable = true;
    field->allowNewlines = false;
    field->numericOnly = numeric;
    field->fontSize = 12.0f;
    field->placeholder = placeholder;
    field->backgroundColor = theme.fieldBg;
    field->borderColor = theme.fieldBorder;
    field->editingBorderColor = theme.accent;
    field->color = theme.textPrimary;
    field->placeholderColor = theme.textSecondary;
    return field;
}

CheckBoxElement* MakeCheckBox(std::function<void(bool)> onToggled) {
    const UIPalette& theme = UITheme::Get();
    auto* box = new CheckBoxElement();
    box->size = { 0.0f, 0.0f };
    box->boxColor = theme.fieldBg;
    box->hoveredBoxColor = theme.surfaceHover;
    box->borderColor = theme.fieldBorder;
    box->checkColor = theme.accent;
    box->onToggled = std::move(onToggled);
    return box;
}

TextElement* MakeCaption(const std::string& text, float fontSize) {
    const UIPalette& theme = UITheme::Get();
    auto* caption = new TextElement();
    caption->text = text;
    caption->fontSize = fontSize;
    caption->color = theme.textSecondary;
    caption->anchor = { 0.0f, 0.5f };
    caption->pivot = { 0.0f, 0.5f };
    caption->size = { 0.0f, 18.0f };
    return caption;
}

SplitRowElement* MakeRow(Page& page, std::vector<float> widths, float height, float maxWidth) {
    auto* row = new SplitRowElement();
    row->widths = std::move(widths);
    row->maxWidth = maxWidth;
    row->size = { 0.0f, height };
    page.content->AddChild(row);
    return row;
}

SplitRowElement* AddFormRow(Page& page, const std::string& label, WidgetElement* control, float controlWidth, float height) {
    SplitRowElement* row = MakeRow(page, { kLabelWidth, controlWidth }, height);
    row->gap = kFormGap;
    row->AddChild(MakeCaption(label, 11.0f));
    row->AddChild(control);
    return row;
}

void SizeGrid(GridElement* grid, int itemCount, float contentWidth, float minCellWidth, float rowHeight, float maxCellWidth) {
    const float spacing = grid->cellSpacing;
    int columns = std::max(1, (int)std::floor((contentWidth + spacing) / (minCellWidth + spacing)));
    columns = std::min(columns, std::max(1, itemCount));
    int rows = (itemCount + columns - 1) / columns;
    grid->columns = columns;
    float cellWidth = std::max(0.0f, (contentWidth - spacing * (float)(columns - 1)) / (float)columns);
    if (maxCellWidth > 0.0f) cellWidth = std::min(cellWidth, maxCellWidth);
    grid->columnWidth = cellWidth;
    grid->rowHeight = rowHeight;
    grid->size = { 0.0f, rows > 0 ? (float)rows * rowHeight + (float)(rows - 1) * spacing : 0.0f };
}

}
