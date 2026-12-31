#include "PropertyPanel.h"
#include "Core/Widgets/WidgetElement.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "Core/Widgets/TextElement.h"
#include "Core/Widgets/ButtonElement.h"
#include "Core/Widgets/CheckBoxElement.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

float AdaptiveLabelWidth(float baseWidth, float rowWidth, float uiScale) {
    float minWidth = baseWidth * uiScale;
    float maxWidth = 160.0f * uiScale;
    return std::max(minWidth, std::min(maxWidth, rowWidth * 0.4f));
}

Rectangle CenterControlVertically(const WidgetElement* child, Rectangle rect, float uiScale) {
    if (child->size.y <= 0.0f) return rect;
    float height = std::min(child->size.y * uiScale, rect.height);
    rect.y += (rect.height - height) * 0.5f;
    rect.height = height;
    return rect;
}

class LabeledRow : public WidgetElement {
public:
    float labelWidth = 90.0f;
    bool hasTrailing = false;
    bool valueThenSlider = false;
    float trailingWidth = 20.0f;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override {
        float lw = AdaptiveLabelWidth(labelWidth, ownRect.width, uiScale);
        float tw = trailingWidth * uiScale;
        float gap = 4.0f * uiScale;
        const int trailingIndex = valueThenSlider ? 3 : 2;
        if (hasTrailing && childIndex == trailingIndex) return { ownRect.x + ownRect.width - tw, ownRect.y, tw, ownRect.height };
        if (childIndex == 0) return { ownRect.x + gap, ownRect.y, std::max(0.0f, lw - gap * 2.0f), ownRect.height };
        float controlX = ownRect.x + lw;
        float controlW = ownRect.width - lw - (hasTrailing ? tw + gap : 0.0f);
        if (valueThenSlider && children.size() > 1) {
            const float boxW = children[1]->size.x > 0.0f ? children[1]->size.x * uiScale : 0.0f;
            Rectangle sliderRect = (childIndex == 1)
                ? Rectangle{ controlX, ownRect.y, boxW, ownRect.height }
                : Rectangle{ controlX + boxW + gap, ownRect.y, std::max(0.0f, controlW - boxW - gap), ownRect.height };
            return CenterControlVertically(child, sliderRect, uiScale);
        }
        Rectangle rect = (child->size.x > 0.0f)
            ? Rectangle{ controlX, ownRect.y, child->size.x * uiScale, ownRect.height }
            : Rectangle{ controlX, ownRect.y, controlW, ownRect.height };
        return CenterControlVertically(child, rect, uiScale);
    }
};

class TripletRow : public WidgetElement {
public:
    int count = 3;
    bool hasTrailing = false;
    float trailingWidth = 20.0f;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override {
        float gap = 4.0f * uiScale;
        float tw = trailingWidth * uiScale;
        if (hasTrailing && childIndex == count * 2) return { ownRect.x + ownRect.width - tw, ownRect.y, tw, ownRect.height };
        float usable = ownRect.width - (hasTrailing ? tw + gap : 0.0f);
        float slotW = (usable - gap * (float)(count - 1)) / (float)count;
        int slot = childIndex / 2;
        bool isLabel = (childIndex % 2) == 0;
        float slotX = ownRect.x + (float)slot * (slotW + gap);
        float letterW = 12.0f * uiScale;
        if (isLabel) return { slotX, ownRect.y, letterW, ownRect.height };
        return { slotX + letterW, ownRect.y, slotW - letterW, ownRect.height };
    }
};

class SwatchFillElement : public WidgetElement {
public:
    Color color{ 255, 255, 255, 255 };

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override {
        Rectangle inner{ rect.x + 2.0f, rect.y + 2.0f, std::max(0.0f, rect.width - 4.0f), std::max(0.0f, rect.height - 4.0f) };
        if (color.a < 255) {
            DrawRectangleRec(inner, Color{ 205, 205, 205, 255 });
            const float cell = 5.0f * uiScale;
            int iy = 0;
            for (float y = 0.0f; y < inner.height; y += cell, iy++) {
                int ix = 0;
                for (float x = 0.0f; x < inner.width; x += cell, ix++) {
                    if (((ix + iy) & 1) == 0) continue;
                    DrawRectangleRec(Rectangle{ inner.x + x, inner.y + y, std::min(cell, inner.width - x), std::min(cell, inner.height - y) }, Color{ 140, 140, 140, 255 });
                }
            }
        }
        DrawRectangleRec(inner, color);
    }
};

class ColorRow : public WidgetElement {
public:
    float labelWidth = 90.0f;
    float swatchWidth = 28.0f;
    float swatchHeight = 16.0f;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override {
        float lw = AdaptiveLabelWidth(labelWidth, ownRect.width, uiScale);
        float sw = swatchWidth * uiScale;
        float sh = std::min(swatchHeight * uiScale, ownRect.height);
        float gap = 4.0f * uiScale;
        if (childIndex == 0) return { ownRect.x + gap, ownRect.y, std::max(0.0f, lw - gap * 2.0f), ownRect.height };
        if (childIndex == 1) return { ownRect.x + lw, ownRect.y + (ownRect.height - sh) * 0.5f, sw, sh };
        float textX = ownRect.x + lw + sw + gap;
        return { textX, ownRect.y, std::max(0.0f, ownRect.x + ownRect.width - textX), ownRect.height };
    }
};

class CellRow : public WidgetElement {
public:
    float indent = 0.0f;

protected:
    Rectangle ComputeChildRect(WidgetElement* child, Rectangle ownRect, float uiScale, int childIndex) const override {
        float gap = 4.0f * uiScale;
        int n = (int)children.size();
        float fixedTotal = 0.0f;
        int flexCount = 0;
        for (WidgetElement* c : children) {
            if (c->size.x > 0.0f) fixedTotal += c->size.x * uiScale;
            else flexCount++;
        }
        float available = ownRect.width - indent * uiScale - gap * (float)(n > 0 ? n - 1 : 0) - fixedTotal;
        float flexW = flexCount > 0 ? std::max(0.0f, available) / (float)flexCount : 0.0f;
        float x = ownRect.x + indent * uiScale;
        for (int i = 0; i < childIndex; i++) {
            float w = children[i]->size.x > 0.0f ? children[i]->size.x * uiScale : flexW;
            x += w + gap;
        }
        float w = child->size.x > 0.0f ? child->size.x * uiScale : flexW;
        return { x, ownRect.y, w, ownRect.height };
    }
};

bool RowsShapeEqual(const std::vector<PropertyRow>& a, const std::vector<PropertyRow>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].id != b[i].id || a[i].kind != b[i].kind || a[i].label != b[i].label ||
            a[i].enumOptions != b[i].enumOptions || a[i].enumDetails != b[i].enumDetails || a[i].indent != b[i].indent ||
            a[i].trailingLabel.empty() != b[i].trailingLabel.empty() || a[i].integer != b[i].integer ||
            a[i].commitOnly != b[i].commitOnly || a[i].cells.size() != b[i].cells.size()) {
            return false;
        }
        for (size_t c = 0; c < a[i].cells.size(); c++) {
            if (a[i].cells[c].kind != b[i].cells[c].kind || a[i].cells[c].width != b[i].cells[c].width) return false;
        }
    }
    return true;
}

std::string FormatColor(Color color) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d,%d,%d,%d", (int)color.r, (int)color.g, (int)color.b, (int)color.a);
    return buf;
}

bool ParseColorText(const std::string& text, Color& out) {
    size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return false;
    std::string trimmed = text.substr(first);

    if (trimmed[0] == '#') {
        std::string hex = trimmed.substr(1);
        while (!hex.empty() && std::isspace((unsigned char)hex.back())) hex.pop_back();
        if (hex.size() != 6 && hex.size() != 8) return false;
        for (char ch : hex) if (!std::isxdigit((unsigned char)ch)) return false;
        unsigned long value = strtoul(hex.c_str(), nullptr, 16);
        if (hex.size() == 6) out = Color{ (unsigned char)((value >> 16) & 0xFF), (unsigned char)((value >> 8) & 0xFF), (unsigned char)(value & 0xFF), 255 };
        else out = Color{ (unsigned char)((value >> 24) & 0xFF), (unsigned char)((value >> 16) & 0xFF), (unsigned char)((value >> 8) & 0xFF), (unsigned char)(value & 0xFF) };
        return true;
    }

    int values[4] = { 0, 0, 0, 255 };
    int count = 0;
    const char* cursor = trimmed.c_str();
    while (count < 4) {
        while (*cursor == ' ' || *cursor == ',' || *cursor == '\t') cursor++;
        if (!*cursor) break;
        char* end = nullptr;
        long parsed = strtol(cursor, &end, 10);
        if (end == cursor) return false;
        values[count++] = (int)std::max(0L, std::min(255L, parsed));
        cursor = end;
    }
    if (count < 3) return false;
    out = Color{ (unsigned char)values[0], (unsigned char)values[1], (unsigned char)values[2], (unsigned char)values[3] };
    return true;
}

std::string FormatInteger(float v) {
    return std::to_string((int)std::lround(v));
}

std::string FormatFloat(float v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.3f", v);
    std::string s = buf;
    size_t dot = s.find('.');
    if (dot != std::string::npos) {
        size_t last = s.find_last_not_of('0');
        if (last == dot) last--;
        s.erase(last + 1);
    }
    return s;
}

}

PropertyPanel::PropertyPanel() {
    root = new VerticalBoxElement();
    root->scrollEnabled = true;
    root->childSpacing = 2.0f;
}

WidgetElement* PropertyPanel::GetRootElement() const {
    return root;
}

void PropertyPanel::PollDropdown() {
    if (!enumDropdown.IsOpen()) return;
    int picked = -1;
    if (!enumDropdown.Render(picked)) return;
    if (picked < 0 || (size_t)picked >= enumDropdownOptions.size()) return;
    for (const PropertyRow& row : rows) {
        if (row.id == enumDropdownRowId && row.setString) {
            row.setString(enumDropdownOptions[(size_t)picked]);
            return;
        }
    }
}

unsigned long long PropertyPanel::ColorSignature() const {
    const Color colors[] = {
        labelColor, headerColor, readOnlyColor, fieldBg, fieldBorder, fieldEditingBorder, buttonBg, buttonHover,
        axisXColor, axisYColor, axisZColor, checkBoxColor, checkBoxHoveredColor, checkBoxBorderColor, checkBoxCheckColor,
        fieldTextColor, buttonTextColor
    };
    unsigned long long hash = 1469598103934665603ULL;
    for (const Color& c : colors) {
        const unsigned char bytes[4] = { c.r, c.g, c.b, c.a };
        for (unsigned char byte : bytes) {
            hash ^= byte;
            hash *= 1099511628211ULL;
        }
    }
    return hash;
}

void PropertyPanel::SetProperties(std::vector<PropertyRow> newRows) {
    PollDropdown();
    bool sameShape = RowsShapeEqual(rows, newRows);
    rows = std::move(newRows);
    unsigned long long signature = ColorSignature();
    if (sameShape && signature == builtColorSignature) {
        RefreshValues();
    } else {
        builtColorSignature = signature;
        RebuildRows();
    }
}

void PropertyPanel::RebuildRows() {
    root->ClearChildren();
    rowWidgets.clear();
    rowWidgets.resize(rows.size());

    auto addTrailing = [this](WidgetElement* rowElement, RowWidgets& rw, size_t i, const PropertyRow& row) {
        auto* btn = new ButtonElement();
        btn->size = { 20.0f, rowHeight };
        btn->defaultColor = row.trailingColor.a > 0 ? row.trailingColor : buttonBg;
        btn->hoveredColor = buttonHover;
        btn->selectedColor = buttonHover;
        btn->pressedColor = buttonHover;
        btn->onActivated = [this, i]() {
            if (i >= rows.size() || i >= rowWidgets.size()) return;
            if (rows[i].onTrailingPressed && rowWidgets[i].trailingButton) {
                rows[i].onTrailingPressed(rowWidgets[i].trailingButton->lastResolvedRect);
            }
        };
        auto* lbl = new TextElement();
        lbl->text = row.trailingLabel;
        lbl->fontSize = 10.0f;
        lbl->color = buttonTextColor;
        lbl->anchor = { 0.5f, 0.5f };
        lbl->pivot = { 0.5f, 0.5f };
        btn->AddChild(lbl);
        rowElement->AddChild(btn);
        rw.trailingButton = btn;
        rw.trailingLabel = lbl;
    };

    for (size_t i = 0; i < rows.size(); i++) {
        const PropertyRow& row = rows[i];
        RowWidgets& rw = rowWidgets[i];
        rw.id = row.id;
        rw.kind = row.kind;

        if (row.kind == PropertyRowKind::Header) {
            auto* header = new TextElement();
            header->text = row.label;
            header->color = headerColor;
            header->fontSize = 12.0f;
            header->anchor = { 0.0f, 0.5f };
            header->pivot = { 0.0f, 0.5f };
            header->offset = { 4.0f, 0.0f };
            header->size = { 0.0f, rowHeight };
            root->AddChild(header);
            continue;
        }

        if (row.kind == PropertyRowKind::Button) {
            auto* btn = new ButtonElement();
            btn->size = { 0.0f, rowHeight + 2.0f };
            btn->defaultColor = buttonBg;
            btn->hoveredColor = buttonHover;
            btn->selectedColor = buttonHover;
            btn->pressedColor = buttonHover;
            std::function<void()> callback = row.onButtonPressed;
            btn->onActivated = [callback]() { if (callback) callback(); };
            auto* label = new TextElement();
            label->text = row.label;
            label->fontSize = 11.0f;
            label->color = buttonTextColor;
            label->anchor = { 0.5f, 0.5f };
            label->pivot = { 0.5f, 0.5f };
            btn->AddChild(label);
            root->AddChild(btn);
            continue;
        }

        if (row.kind == PropertyRowKind::Cells) {
            auto* cellRow = new CellRow();
            cellRow->size = { 0.0f, rowHeight };
            cellRow->indent = row.indent;
            rw.cells.resize(row.cells.size());
            for (size_t c = 0; c < row.cells.size(); c++) {
                const PropertyCell& cell = row.cells[c];
                RowWidgets::CellWidgets& cw = rw.cells[c];
                if (cell.kind == PropertyCellKind::Label) {
                    auto* text = new TextElement();
                    text->fontSize = 11.0f;
                    text->anchor = { 0.0f, 0.5f };
                    text->pivot = { 0.0f, 0.5f };
                    text->offset = { 4.0f, 0.0f };
                    text->size = { cell.width, rowHeight };
                    cellRow->AddChild(text);
                    cw.text = text;
                } else if (cell.kind == PropertyCellKind::Text || cell.kind == PropertyCellKind::Number) {
                    auto* box = new TextElement();
                    box->editable = true;
                    box->allowNewlines = false;
                    box->numericOnly = (cell.kind == PropertyCellKind::Number);
                    box->fontSize = 11.0f;
                    box->backgroundColor = fieldBg;
                    box->borderColor = fieldBorder;
                    box->editingBorderColor = fieldEditingBorder;
                    box->color = fieldTextColor;
                    box->placeholder = cell.placeholder;
                    box->size = { cell.width, rowHeight };
                    box->onTextCommitted = [this, i, c](const std::string& text) {
                        if (i >= rows.size() || c >= rows[i].cells.size()) return;
                        const PropertyCell& current = rows[i].cells[c];
                        if (current.kind == PropertyCellKind::Number) {
                            if (current.onNumber) current.onNumber((float)atof(text.c_str()));
                        } else if (current.onText) {
                            current.onText(text);
                        }
                    };
                    cellRow->AddChild(box);
                    cw.text = box;
                } else {
                    auto* btn = new ButtonElement();
                    btn->size = { cell.width, rowHeight };
                    btn->defaultColor = cell.color.a > 0 ? cell.color : buttonBg;
                    btn->hoveredColor = buttonHover;
                    btn->selectedColor = buttonHover;
                    btn->pressedColor = buttonHover;
                    btn->onActivated = [this, i, c]() {
                        if (i >= rows.size() || c >= rows[i].cells.size() || i >= rowWidgets.size() || c >= rowWidgets[i].cells.size()) return;
                        const PropertyCell& current = rows[i].cells[c];
                        ButtonElement* self = rowWidgets[i].cells[c].button;
                        if (current.onPressed && self) current.onPressed(self->lastResolvedRect);
                    };
                    auto* label = new TextElement();
                    label->fontSize = 11.0f;
                    label->color = buttonTextColor;
                    label->anchor = { 0.5f, 0.5f };
                    label->pivot = { 0.5f, 0.5f };
                    btn->AddChild(label);
                    cellRow->AddChild(btn);
                    cw.button = btn;
                    cw.buttonLabel = label;
                }
            }
            root->AddChild(cellRow);
            continue;
        }

        if (row.kind == PropertyRowKind::Color) {
            auto* colorRow = new ColorRow();
            colorRow->size = { 0.0f, rowHeight };
            colorRow->labelWidth = labelWidth;

            auto* colorLabel = new TextElement();
            colorLabel->text = row.label;
            colorLabel->color = labelColor;
            colorLabel->fontSize = 11.0f;
            colorLabel->anchor = { 0.0f, 0.5f };
            colorLabel->pivot = { 0.0f, 0.5f };
            colorLabel->offset = { 4.0f, 0.0f };
            colorLabel->truncateToRect = true;
            colorRow->AddChild(colorLabel);

            auto* swatch = new ButtonElement();
            swatch->size = { colorRow->swatchWidth, colorRow->swatchHeight };
            swatch->defaultColor = fieldBorder;
            swatch->hoveredColor = labelColor;
            swatch->selectedColor = labelColor;
            swatch->pressedColor = labelColor;
            swatch->onActivated = [this, i]() {
                if (i >= rows.size() || i >= rowWidgets.size() || !rowWidgets[i].swatchButton) return;
                if (onColorFieldClicked) onColorFieldClicked(rows[i].id, rows[i].colorValue, rowWidgets[i].swatchButton->lastResolvedRect);
            };
            auto* fill = new SwatchFillElement();
            fill->size = { colorRow->swatchWidth, colorRow->swatchHeight };
            swatch->AddChild(fill);
            colorRow->AddChild(swatch);

            auto* colorBox = new TextElement();
            colorBox->editable = true;
            colorBox->allowNewlines = false;
            colorBox->fontSize = 11.0f;
            colorBox->backgroundColor = fieldBg;
            colorBox->borderColor = fieldBorder;
            colorBox->editingBorderColor = fieldEditingBorder;
            colorBox->color = fieldTextColor;
            colorBox->placeholder = row.colorHasAlpha ? "r,g,b,a or #RRGGBBAA" : "r,g,b or #RRGGBB";
            colorBox->size = { 0.0f, rowHeight };
            colorBox->onTextCommitted = [this, i](const std::string& text) {
                if (i >= rows.size() || !rows[i].setColor) return;
                Color parsed;
                if (!ParseColorText(text, parsed)) return;
                if (!rows[i].colorHasAlpha) parsed.a = 255;
                rows[i].setColor(parsed);
            };
            colorRow->AddChild(colorBox);

            rw.swatchButton = swatch;
            rw.swatchFill = fill;
            rw.textField = colorBox;
            root->AddChild(colorRow);
            continue;
        }

        if (row.kind == PropertyRowKind::Vec3 || row.kind == PropertyRowKind::Vec2 || row.kind == PropertyRowKind::Vec4) {
            int count = (row.kind == PropertyRowKind::Vec4) ? 4 : (row.kind == PropertyRowKind::Vec3) ? 3 : 2;
            bool isVec4 = (row.kind == PropertyRowKind::Vec4);

            auto* label = new TextElement();
            label->text = row.label;
            label->color = labelColor;
            label->fontSize = 10.0f;
            label->anchor = { 0.0f, 0.0f };
            label->pivot = { 0.0f, 0.0f };
            label->offset = { 4.0f, 0.0f };
            label->size = { 0.0f, 14.0f };
            root->AddChild(label);

            auto* triplet = new TripletRow();
            triplet->count = count;
            triplet->size = { 0.0f, rowHeight };
            triplet->hasTrailing = !row.trailingLabel.empty();

            const char* axisNames[4] = { "X", "Y", "Z", "W" };
            Color axisColors[4] = { axisXColor, axisYColor, axisZColor, labelColor };
            TextElement** boxes[4] = { &rw.vecX, &rw.vecY, &rw.vecZ, &rw.vecW };

            for (int a = 0; a < count; a++) {
                auto* axisLabel = new TextElement();
                axisLabel->text = (a < (int)row.axisLabels.size()) ? row.axisLabels[a] : std::string(axisNames[a]);
                axisLabel->color = axisColors[a];
                axisLabel->fontSize = 10.0f;
                axisLabel->anchor = { 0.0f, 0.5f };
                axisLabel->pivot = { 0.0f, 0.5f };
                triplet->AddChild(axisLabel);

                auto* box = new TextElement();
                box->editable = true;
                box->allowNewlines = false;
                box->numericOnly = true;
                box->fontSize = 11.0f;
                box->backgroundColor = fieldBg;
                box->borderColor = fieldBorder;
                box->editingBorderColor = fieldEditingBorder;
                box->color = fieldTextColor;
                box->size = { 0.0f, rowHeight };
                std::function<void(float, float, float)> setVec3 = row.setVec3;
                int axisIndex = a;
                if (isVec4) {
                    box->onTextChanged = [this, i, axisIndex](const std::string& text) {
                        if (i >= rowWidgets.size() || i >= rows.size() || !rows[i].setVec4) return;
                        TextElement* sources[4] = { rowWidgets[i].vecX, rowWidgets[i].vecY, rowWidgets[i].vecZ, rowWidgets[i].vecW };
                        float values[4];
                        for (int k = 0; k < 4; k++) {
                            values[k] = sources[k] ? (float)atof(sources[k]->text.c_str()) : 0.0f;
                        }
                        values[axisIndex] = (float)atof(text.c_str());
                        rows[i].setVec4(values[0], values[1], values[2], values[3]);
                    };
                } else {
                    box->onTextChanged = [this, i, setVec3, axisIndex](const std::string& text) {
                        if (i >= rowWidgets.size()) return;
                        float x = rowWidgets[i].vecX ? (float)atof(rowWidgets[i].vecX->text.c_str()) : 0.0f;
                        float y = rowWidgets[i].vecY ? (float)atof(rowWidgets[i].vecY->text.c_str()) : 0.0f;
                        float z = rowWidgets[i].vecZ ? (float)atof(rowWidgets[i].vecZ->text.c_str()) : 0.0f;
                        if (axisIndex == 0) x = (float)atof(text.c_str());
                        if (axisIndex == 1) y = (float)atof(text.c_str());
                        if (axisIndex == 2) z = (float)atof(text.c_str());
                        if (setVec3) setVec3(x, y, z);
                    };
                }
                triplet->AddChild(box);
                *boxes[a] = box;
            }
            if (triplet->hasTrailing) addTrailing(triplet, rw, i, row);
            root->AddChild(triplet);
            continue;
        }

        auto* rowBox = new LabeledRow();
        rowBox->size = { 0.0f, rowHeight };
        rowBox->labelWidth = labelWidth;
        rowBox->hasTrailing = !row.trailingLabel.empty();

        auto* label = new TextElement();
        label->text = row.label;
        label->color = labelColor;
        label->fontSize = 11.0f;
        label->anchor = { 0.0f, 0.5f };
        label->pivot = { 0.0f, 0.5f };
        label->offset = { 4.0f, 0.0f };
        label->truncateToRect = true;
        rowBox->AddChild(label);

        switch (row.kind) {
            case PropertyRowKind::ReadOnlyText: {
                auto* value = new TextElement();
                value->color = readOnlyColor;
                value->fontSize = 11.0f;
                value->anchor = { 0.0f, 0.5f };
                value->pivot = { 0.0f, 0.5f };
                value->size = { 0.0f, rowHeight };
                rowBox->AddChild(value);
                rw.textField = value;
                break;
            }
            case PropertyRowKind::String:
            case PropertyRowKind::Float: {
                auto* box = new TextElement();
                box->editable = true;
                box->allowNewlines = false;
                box->numericOnly = (row.kind == PropertyRowKind::Float);
                box->fontSize = 11.0f;
                box->backgroundColor = fieldBg;
                box->borderColor = fieldBorder;
                box->editingBorderColor = fieldEditingBorder;
                box->color = fieldTextColor;
                box->size = { 0.0f, rowHeight };
                box->placeholder = row.placeholder;
                std::function<void(const std::string&)> setString = row.setString;
                std::function<void(float)> setFloat = row.setFloat;
                bool isFloat = (row.kind == PropertyRowKind::Float);
                bool isInteger = row.integer;
                if (row.commitOnly && !isFloat) {
                    box->onTextCommitted = [this, i](const std::string& text) {
                        if (i < rows.size() && rows[i].setString) rows[i].setString(text);
                    };
                } else {
                    box->onTextChanged = [setString, setFloat, isFloat, isInteger](const std::string& text) {
                        if (isFloat) {
                            float value = (float)atof(text.c_str());
                            if (isInteger) value = std::round(value);
                            if (setFloat) setFloat(value);
                        } else if (setString) {
                            setString(text);
                        }
                    };
                }
                rowBox->AddChild(box);
                rw.textField = box;
                break;
            }
            case PropertyRowKind::Slider: {
                rowBox->valueThenSlider = true;
                auto* slider = new SliderElement();
                slider->size = { 0.0f, rowHeight };
                slider->trackColor = fieldBg;
                slider->borderColor = fieldBorder;
                slider->fillColor = checkBoxCheckColor;
                slider->handleColor = checkBoxCheckColor;
                slider->minValue = 0.0f;
                slider->maxValue = 1.0f;
                slider->onValueChanged = [this, i](float t) {
                    if (i >= rows.size() || !rows[i].setFloat) return;
                    const PropertyRow& current = rows[i];
                    t = std::clamp(t, 0.0f, 1.0f);
                    float value = current.logScale && current.sliderMin > 0.0f
                        ? current.sliderMin * std::pow(current.sliderMax / current.sliderMin, t)
                        : current.sliderMin + t * (current.sliderMax - current.sliderMin);
                    if (current.integer) value = std::round(value);
                    current.setFloat(value);
                };
                auto* box = new TextElement();
                box->editable = true;
                box->allowNewlines = false;
                box->numericOnly = true;
                box->fontSize = 11.0f;
                box->backgroundColor = fieldBg;
                box->borderColor = fieldBorder;
                box->editingBorderColor = fieldEditingBorder;
                box->color = fieldTextColor;
                box->size = { 64.0f, rowHeight };
                box->onTextChanged = [this, i](const std::string& text) {
                    if (i >= rows.size() || !rows[i].setFloat) return;
                    float value = (float)atof(text.c_str());
                    if (rows[i].integer) value = std::round(value);
                    rows[i].setFloat(value);
                };
                rowBox->AddChild(box);
                rowBox->AddChild(slider);
                rw.slider = slider;
                rw.textField = box;
                break;
            }
            case PropertyRowKind::Bool: {
                auto* check = new CheckBoxElement();
                check->size = { rowHeight - 4.0f, rowHeight - 4.0f };
                check->boxColor = checkBoxColor;
                check->hoveredBoxColor = checkBoxHoveredColor;
                check->borderColor = checkBoxBorderColor;
                check->checkColor = checkBoxCheckColor;
                std::function<void(bool)> setBool = row.setBool;
                check->onToggled = [setBool](bool value) { if (setBool) setBool(value); };
                rowBox->AddChild(check);
                rw.checkBox = check;
                break;
            }
            case PropertyRowKind::Asset: {
                auto* btn = new ButtonElement();
                btn->size = { 0.0f, rowHeight };
                btn->defaultColor = fieldBg;
                btn->hoveredColor = buttonHover;
                btn->selectedColor = buttonHover;
                btn->pressedColor = buttonHover;
                std::string rowId = row.id;
                std::string extension = row.assetExtension;
                btn->onActivated = [this, rowId, extension]() {
                    if (onAssetFieldClicked) onAssetFieldClicked(rowId, extension, GetMousePosition());
                };
                auto* value = new TextElement();
                value->fontSize = 11.0f;
                value->color = fieldTextColor;
                value->anchor = { 0.0f, 0.5f };
                value->pivot = { 0.0f, 0.5f };
                value->offset = { 4.0f, 0.0f };
                value->size = { 0.0f, rowHeight - 2.0f };
                btn->AddChild(value);
                rowBox->AddChild(btn);
                rw.assetOrEnumButton = btn;
                rw.assetOrEnumLabel = value;
                break;
            }
            case PropertyRowKind::Enum: {
                auto* btn = new ButtonElement();
                btn->size = { 0.0f, rowHeight };
                btn->defaultColor = fieldBg;
                btn->hoveredColor = buttonHover;
                btn->selectedColor = buttonHover;
                btn->pressedColor = buttonHover;
                btn->onActivated = [this, i]() {
                    if (i >= rows.size() || i >= rowWidgets.size()) return;
                    const PropertyRow& current = rows[i];
                    if (current.enumOptions.empty() || !current.setString) return;
                    if (current.dropdown) {
                        std::vector<ChoiceOption> choices;
                        for (size_t o = 0; o < current.enumOptions.size(); o++) {
                            choices.push_back({ current.enumOptions[o], true, "", o < current.enumDetails.size() ? current.enumDetails[o] : std::string() });
                        }
                        const Rectangle r = rowWidgets[i].assetOrEnumButton ? rowWidgets[i].assetOrEnumButton->lastResolvedRect : Rectangle{ GetMousePosition().x, GetMousePosition().y, 160.0f, 0.0f };
                        enumDropdownOptions = current.enumOptions;
                        enumDropdownRowId = current.id;
                        enumDropdown.Open({ r.x, r.y + r.height }, std::max(r.width, current.enumDetails.empty() ? 140.0f : 300.0f), choices);
                        return;
                    }
                    long idx = -1;
                    for (size_t o = 0; o < current.enumOptions.size(); o++) {
                        if (current.enumOptions[o] == current.stringValue) { idx = (long)o; break; }
                    }
                    idx = (idx + 1) % (long)current.enumOptions.size();
                    current.setString(current.enumOptions[(size_t)idx]);
                };
                auto* value = new TextElement();
                value->fontSize = 11.0f;
                value->color = fieldTextColor;
                value->anchor = { 0.0f, 0.5f };
                value->pivot = { 0.0f, 0.5f };
                value->offset = { 4.0f, 0.0f };
                value->size = { 0.0f, rowHeight - 2.0f };
                btn->AddChild(value);
                rowBox->AddChild(btn);
                rw.assetOrEnumButton = btn;
                rw.assetOrEnumLabel = value;
                break;
            }
            default: break;
        }

        if (rowBox->hasTrailing) addTrailing(rowBox, rw, i, row);
        root->AddChild(rowBox);
    }

    const std::vector<WidgetElement*>& rootChildren = root->GetChildren();
    for (size_t k = 0; k < rootChildren.size(); k++) {
        rootChildren[k]->margin = { paddingX, k == 0 ? paddingTop : 0.0f, paddingX, 0.0f };
    }

    RefreshValues();
}

void PropertyPanel::RefreshValues() {
    for (size_t i = 0; i < rows.size() && i < rowWidgets.size(); i++) {
        const PropertyRow& row = rows[i];
        RowWidgets& rw = rowWidgets[i];

        switch (row.kind) {
            case PropertyRowKind::ReadOnlyText:
                if (rw.textField) rw.textField->text = row.stringValue;
                break;
            case PropertyRowKind::String:
                if (rw.textField && !rw.textField->isEditing) rw.textField->text = row.stringValue;
                break;
            case PropertyRowKind::Float:
                if (rw.textField && !rw.textField->isEditing) rw.textField->text = row.integer ? FormatInteger(row.floatValue) : FormatFloat(row.floatValue);
                break;
            case PropertyRowKind::Slider:
                if (rw.slider) {
                    float t = row.logScale && row.sliderMin > 0.0f
                        ? std::log(std::max(row.floatValue, row.sliderMin) / row.sliderMin) / std::log(row.sliderMax / row.sliderMin)
                        : (row.floatValue - row.sliderMin) / std::max(0.000001f, row.sliderMax - row.sliderMin);
                    rw.slider->value = std::clamp(t, 0.0f, 1.0f);
                }
                if (rw.textField && !rw.textField->isEditing) rw.textField->text = row.integer ? FormatInteger(row.floatValue) : FormatFloat(row.floatValue);
                break;
            case PropertyRowKind::Bool:
                if (rw.checkBox) rw.checkBox->checked = row.boolValue;
                break;
            case PropertyRowKind::Vec3:
                if (rw.vecX && !rw.vecX->isEditing) rw.vecX->text = FormatFloat(row.vec3[0]);
                if (rw.vecY && !rw.vecY->isEditing) rw.vecY->text = FormatFloat(row.vec3[1]);
                if (rw.vecZ && !rw.vecZ->isEditing) rw.vecZ->text = FormatFloat(row.vec3[2]);
                break;
            case PropertyRowKind::Vec2:
                if (rw.vecX && !rw.vecX->isEditing) rw.vecX->text = FormatFloat(row.vec3[0]);
                if (rw.vecY && !rw.vecY->isEditing) rw.vecY->text = FormatFloat(row.vec3[1]);
                break;
            case PropertyRowKind::Vec4:
                if (rw.vecX && !rw.vecX->isEditing) rw.vecX->text = FormatFloat(row.vec4[0]);
                if (rw.vecY && !rw.vecY->isEditing) rw.vecY->text = FormatFloat(row.vec4[1]);
                if (rw.vecZ && !rw.vecZ->isEditing) rw.vecZ->text = FormatFloat(row.vec4[2]);
                if (rw.vecW && !rw.vecW->isEditing) rw.vecW->text = FormatFloat(row.vec4[3]);
                break;
            case PropertyRowKind::Color:
                if (rw.swatchFill) {
                    Color shown = row.colorValue;
                    if (!row.colorHasAlpha) shown.a = 255;
                    static_cast<SwatchFillElement*>(rw.swatchFill)->color = shown;
                }
                if (rw.textField && !rw.textField->isEditing) {
                    std::string formatted = FormatColor(row.colorValue);
                    if (!row.colorHasAlpha) formatted = formatted.substr(0, formatted.rfind(','));
                    rw.textField->text = formatted;
                }
                break;
            case PropertyRowKind::Asset:
            case PropertyRowKind::Enum:
                if (rw.assetOrEnumLabel) rw.assetOrEnumLabel->text = row.stringValue;
                if (rw.assetOrEnumButton && row.iconColor.a > 0) rw.assetOrEnumButton->defaultColor = row.iconColor;
                break;
            case PropertyRowKind::Cells:
                for (size_t c = 0; c < row.cells.size() && c < rw.cells.size(); c++) {
                    const PropertyCell& cell = row.cells[c];
                    RowWidgets::CellWidgets& cw = rw.cells[c];
                    if (cw.text) {
                        if (cell.kind == PropertyCellKind::Label) {
                            cw.text->text = cell.text;
                            cw.text->color = cell.textColor.a > 0 ? cell.textColor : labelColor;
                        } else if (!cw.text->isEditing) {
                            cw.text->text = (cell.kind == PropertyCellKind::Number)
                                ? (cell.integer ? FormatInteger(cell.number) : FormatFloat(cell.number))
                                : cell.text;
                        }
                    }
                    if (cw.button) {
                        cw.button->defaultColor = cell.color.a > 0 ? cell.color : buttonBg;
                        if (cw.buttonLabel) {
                            cw.buttonLabel->text = cell.text;
                            cw.buttonLabel->color = cell.textColor.a > 0 ? cell.textColor : buttonTextColor;
                        }
                    }
                }
                break;
            default:
                break;
        }

        if (rw.trailingButton) {
            rw.trailingButton->defaultColor = row.trailingColor.a > 0 ? row.trailingColor : buttonBg;
            if (rw.trailingLabel) rw.trailingLabel->text = row.trailingLabel;
        }
    }
}
