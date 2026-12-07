#pragma once
#include "WidgetElement.h"
#include <functional>
#include <string>
#include <vector>

class TextElement : public WidgetElement {
public:
    const char* GetClassName() const override { return "TextElement"; }
    std::string GetObjectKind() const override { return "TextElement"; }

    std::string text;
    Color color{ 255, 255, 255, 255 };
    float fontSize = 16.0f;

    bool editable = false;
    bool truncateToRect = false;
    bool numericOnly = false;
    Color backgroundColor{ 35, 35, 40, 255 };
    Color borderColor{ 80, 80, 85, 255 };
    Color editingBorderColor{ 90, 140, 220, 255 };
    Color placeholderColor{ 140, 140, 145, 255 };
    std::string placeholder;
    int maxLength = 256;
    bool isEditing = false;
    Color selectionColor{ 70, 120, 220, 130 };
    bool allowNewlines = true;
    bool selectableText = false;

    std::function<void(const std::string&)> onTextChanged;
    std::function<void(const std::string&)> onTextCommitted;
    std::function<void()> onEditCancelled;

    void StartEditing();
    void StartEditingFromNavigation();
    int ConsumeEdgeNavRequest();
    void OnConfirmed() override;
    void OnDeselected() override;

    void BeginPointerPress(Vector2 position);
    void UpdatePointer(Vector2 position) { pointer = position; }
    bool ClaimsVertical(int dy) const { return dy < 0 ? upClaimed : (dy > 0 ? downClaimed : false); }
    bool HasTextSelection() const;
    std::string GetSelectedText() const;
    void SelectAll();

protected:
    void OnDrawSelf(Rectangle rect, float uiScale) override;
    void OnTickSelf(float deltaTime, Rectangle rect, float uiScale) override;

private:
    struct View;
    struct Snapshot {
        std::string text;
        int cursor = 0;
        int anchor = 0;
    };

    void BeginEditing();
    void FinishEditingOnFocusLoss();
    void CommitEditing();
    void CancelEditing();

    View BuildView(Rectangle rect, float uiScale) const;
    Vector2 OriginOf(const View& view, int line) const;
    float CaretOffsetX(const View& view, size_t index) const;
    size_t IndexAt(const View& view, Vector2 position) const;
    void EnsureCaretVisible(Rectangle rect, float uiScale);
    void DrawTextLines(const View& view);
    void SelectionRange(size_t& from, size_t& to) const;
    void ClampCursor();
    void PushUndo(int kind);
    bool Undo();
    bool Redo();
    bool DeleteRange(size_t from, size_t to);
    bool InsertTextAtCaret(const std::string& incoming, int kind);
    bool HandleEditingKeys(Rectangle rect, float uiScale);
    void TickReadOnlySelection(Rectangle rect, float uiScale);
    void UpdateVerticalClaims();
    void MoveCaret(size_t target, bool extend);
    void MoveVertical(int direction, bool extend, const View& view);

    int cursorPos = 0;
    int selectAnchor = 0;
    float scrollX = 0.0f;
    float scrollY = 0.0f;
    float lastUiScale = 1.0f;
    float preferredX = -1.0f;
    bool selecting = false;
    bool dragMoved = false;
    bool pointerPress = false;
    bool upClaimed = false;
    bool downClaimed = false;
    Vector2 pointer{ 0.0f, 0.0f };
    Vector2 pressPointer{ 0.0f, 0.0f };
    Vector2 lastClickPosition{ 0.0f, 0.0f };
    double lastClickTime = -10.0;
    int lastEditKind = 0;
    std::vector<Snapshot> undoStack;
    std::vector<Snapshot> redoStack;
    float cursorBlinkTimer = 0.0f;
    std::string textAtEditStart;
    bool autoStarted = false;
    int edgeNavRequest = 0;

    bool dragging = false;
    int dragStartMouseX = 0;
    float dragStartValue = 0.0f;
};
