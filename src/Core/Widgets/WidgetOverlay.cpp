#include "WidgetOverlay.h"
#include "Widget.h"
#include "WidgetElement.h"
#include "WidgetInput.h"
#include "OverlayPlacement.h"

namespace {

Widget* g_overlayWidget = nullptr;
Rectangle g_overlayRect{};
Rectangle g_requestedRect{};
std::function<void()> g_onClosed;
bool g_justOpened = false;
bool g_dimBackground = false;
std::function<WidgetOverlay::FrameResult()> g_drawFrame;
std::function<void()> g_onCloseRequested;

const char* kOverlayDevice = "Editor";

}

namespace WidgetOverlay {

void Open(WidgetElement* content, Vector2 anchorPos, Vector2 desiredSize, std::function<void()> onClosed, bool dimBackground) {
    Close();
    g_overlayWidget = new Widget();
    g_overlayWidget->SetRoot(content);
    g_requestedRect = { anchorPos.x, anchorPos.y, desiredSize.x, desiredSize.y };
    g_overlayRect = g_requestedRect;
    g_onClosed = onClosed;
    g_justOpened = true;
    g_dimBackground = dimBackground;
    g_drawFrame = nullptr;
    g_onCloseRequested = nullptr;
    WidgetInput::PushModal(g_overlayWidget, kOverlayDevice);
}

void OpenFramed(WidgetElement* content, Vector2 contentSize, std::function<FrameResult()> drawFrame,
                std::function<void()> onClosed, std::function<void()> onCloseRequested) {
    Open(content, { 0.0f, 0.0f }, contentSize, std::move(onClosed), false);
    g_drawFrame = std::move(drawFrame);
    g_onCloseRequested = std::move(onCloseRequested);
}

void Close() {
    if (!g_overlayWidget) return;
    Widget* closing = g_overlayWidget;
    g_overlayWidget = nullptr;
    g_drawFrame = nullptr;
    g_onCloseRequested = nullptr;
    WidgetInput::PopModal(closing, kOverlayDevice);
    delete closing;
    if (g_onClosed) {
        std::function<void()> cb = g_onClosed;
        g_onClosed = nullptr;
        cb();
    }
}

bool IsOpen() {
    return g_overlayWidget != nullptr;
}

void TickAndDraw(float deltaTime, Rectangle screenBounds) {
    if (!g_overlayWidget) return;

    if (g_drawFrame) {
        FrameResult frame = g_drawFrame();
        g_overlayRect = frame.content;
        if (frame.closeRequested) {
            std::function<void()> handler = g_onCloseRequested;
            if (handler) handler();
            else Close();
            return;
        }
        float dt = deltaTime;
        Vector2 framedMouse = GetMousePosition();
        const bool acceptFramedInput = !g_justOpened;
        g_justOpened = false;
        g_overlayWidget->Tick(dt, g_overlayRect, 1.0f);
        if (acceptFramedInput) WidgetInput::ProcessInput(g_overlayWidget, kOverlayDevice, dt, framedMouse, 1.0f);
        g_overlayWidget->Draw(g_overlayRect, 1.0f);
        return;
    }

    g_overlayRect = OverlayPlacement::FitToBounds(g_requestedRect, screenBounds);

    const bool acceptInput = !g_justOpened;
    bool closeRequested = false;
    if (acceptInput) {
        if (IsKeyPressed(KEY_ESCAPE) && !WidgetInput::IsKeyboardCaptured()) closeRequested = true;
        bool clickedOutside = (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
            && !CheckCollisionPointRec(GetMousePosition(), g_overlayRect);
        if (clickedOutside) closeRequested = true;
    }
    g_justOpened = false;

    if (closeRequested) {
        Close();
        return;
    }

    if (g_dimBackground) {
        DrawRectangle((int)screenBounds.x, (int)screenBounds.y, (int)screenBounds.width, (int)screenBounds.height, {0, 0, 0, 130});
    }

    Vector2 mouse = GetMousePosition();
    g_overlayWidget->Tick(deltaTime, g_overlayRect, 1.0f);
    if (acceptInput) WidgetInput::ProcessInput(g_overlayWidget, kOverlayDevice, deltaTime, mouse, 1.0f);
    g_overlayWidget->Draw(g_overlayRect, 1.0f);
}

}
