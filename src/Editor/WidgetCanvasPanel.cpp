#include "WidgetCanvasPanel.h"
#include "WidgetEditorSession.h"
#include "Editor/UITheme.h"
#include "Core/Widgets/WidgetElement.h"
#include "Core/Widgets/SlotElement.h"
#include <algorithm>

void WidgetCanvasPanel::Initialize() {
    name = "Canvas";
}

void WidgetCanvasPanel::DrawCheckerboard() const {
    const Color light = { 148, 148, 148, 255 };
    const Color dark = { 124, 124, 124, 255 };
    const float cell = 16.0f;
    DrawRectangleRec(bounds, light);
    int iy = 0;
    for (float y = 0.0f; y < bounds.height; y += cell, iy++) {
        int ix = 0;
        for (float x = 0.0f; x < bounds.width; x += cell, ix++) {
            if (((ix + iy) & 1) == 0) continue;
            DrawRectangleRec(Rectangle{ bounds.x + x, bounds.y + y, std::min(cell, bounds.width - x), std::min(cell, bounds.height - y) }, dark);
        }
    }
}

WidgetElement* WidgetCanvasPanel::HitTest(WidgetElement* element, Vector2 point) const {
    if (!element || !element->visible) return nullptr;
    const std::vector<WidgetElement*>& children = element->GetAuthoredChildren();
    for (int i = (int)children.size() - 1; i >= 0; i--) {
        WidgetElement* hit = HitTest(children[i], point);
        if (hit) return hit;
    }
    if (CheckCollisionPointRec(point, element->lastResolvedRect)) return element;
    return nullptr;
}

void WidgetCanvasPanel::Render() {
    const UIPalette& theme = UITheme::Get();
    DrawCheckerboard();

    if (!session || !session->GetData().rootElement) {
        const char* message = "No elements yet - add one from the Palette";
        int textWidth = MeasureText(message, 14);
        Rectangle messageRect = { bounds.x + 8.0f, bounds.y + 8.0f, (float)textWidth + 16.0f, 26.0f };
        DrawRectangleRec(messageRect, theme.panelBg);
        DrawRectangleLinesEx(messageRect, 1, theme.panelBorder);
        DrawText(message, (int)messageRect.x + 8, (int)messageRect.y + 6, 14, theme.textSecondary);
        return;
    }

    WidgetElement* root = session->GetData().rootElement;
    float uiScale = session->GetData().uiScale;
    if (uiScale <= 0.0f) uiScale = 1.0f;

    root->Tick(0.0f, bounds, uiScale);
    SlotElement::showPlaceholders = true;
    root->Draw(bounds, uiScale);
    SlotElement::showPlaceholders = false;

    Vector2 mouse = GetMousePosition();
    bool insideCanvas = CheckCollisionPointRec(mouse, bounds);

    if (insideCanvas && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        WidgetElement* hit = HitTest(root, mouse);
        session->SetSelectedElement(hit);
        if (hit) {
            dragging = true;
            dragStartMouse = mouse;
            dragStartOffset = hit->offset;
        }
    }

    if (dragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            WidgetElement* selected = session->GetSelectedElement();
            if (selected) {
                Vector2 delta = { (mouse.x - dragStartMouse.x) / uiScale, (mouse.y - dragStartMouse.y) / uiScale };
                selected->offset = { dragStartOffset.x + delta.x, dragStartOffset.y + delta.y };
                session->MarkDirty();
            }
        } else {
            dragging = false;
        }
    }

    WidgetElement* selected = session->GetSelectedElement();
    if (selected) {
        DrawRectangleLinesEx(selected->lastResolvedRect, 2.0f, theme.accent);
    }
}
