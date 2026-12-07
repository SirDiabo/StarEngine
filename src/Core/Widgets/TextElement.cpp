#include "TextElement.h"
#include "Widget.h"
#include "WidgetFont.h"
#include "Core/TextEditing.h"
#include "Core/Utf8.h"
#include "WidgetInput.h"
#include "ScissorStack.h"
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

std::string FormatDragValue(float v) {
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

bool ShiftHeld() {
    return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
}

bool CommandHeld() {
    const bool control = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)
        || IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
    const bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    return control && !alt;
}

bool KeyRepeated(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

enum EditKind { KindNone = 0, KindTyping = 1, KindBackspace = 2, KindDelete = 3, KindOther = 4 };

const size_t kUndoLimit = 100;
const size_t kClipboardLimit = 1u << 20;

}

struct TextElement::View {
    Font font{};
    float size = 16.0f;
    float spacing = 1.6f;
    float lineHeight = 20.0f;
    float padding = 4.0f;
    Rectangle rect{ 0.0f, 0.0f, 0.0f, 0.0f };
    std::vector<TextEditing::Line> lines;
};

TextElement::View TextElement::BuildView(Rectangle rect, float uiScale) const {
    View view;
    view.font = WidgetFont::Get();
    view.size = fontSize * uiScale;
    view.spacing = view.size / 10.0f;
    view.lineHeight = view.size * 1.25f;
    view.padding = 4.0f * uiScale;
    view.rect = rect;
    view.lines = TextEditing::SplitLines(text);
    return view;
}

float TextElement::CaretOffsetX(const View& view, size_t index) const {
    if (index > text.size()) index = text.size();
    const int lineIndex = TextEditing::LineOf(view.lines, index);
    const TextEditing::Line& line = view.lines[lineIndex];
    if (index <= line.start) return 0.0f;
    const std::string piece = text.substr(line.start, index - line.start);
    return MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
}

Vector2 TextElement::OriginOf(const View& view, int line) const {
    const TextEditing::Line& l = view.lines[line];
    if (editable) {
        const float sx = isEditing ? scrollX : 0.0f;
        const float x = view.rect.x + view.padding - sx;
        if (view.lines.size() <= 1) return { x, view.rect.y + (view.rect.height - view.size) * 0.5f };
        const float sy = isEditing ? scrollY : 0.0f;
        return { x, view.rect.y + view.padding - sy + view.lineHeight * (float)line };
    }
    const float totalHeight = view.lineHeight * (float)(view.lines.size() - 1) + view.size;
    const std::string piece = text.substr(l.start, l.end - l.start);
    const float width = MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
    return { view.rect.x + (view.rect.width - width) * pivot.x,
             view.rect.y + (view.rect.height - totalHeight) * pivot.y + view.lineHeight * (float)line };
}

size_t TextElement::IndexAt(const View& view, Vector2 position) const {
    int lineIndex = 0;
    if (view.lines.size() > 1) {
        const float firstY = OriginOf(view, 0).y;
        lineIndex = (int)std::floor((position.y - firstY) / view.lineHeight);
        lineIndex = std::max(0, std::min(lineIndex, (int)view.lines.size() - 1));
    }
    const TextEditing::Line& line = view.lines[lineIndex];
    const float localX = position.x - OriginOf(view, lineIndex).x;
    if (localX <= 0.0f) return line.start;

    float previousWidth = 0.0f;
    size_t index = line.start;
    while (index < line.end) {
        size_t next = TextEditing::NextCodepoint(text, index);
        if (next > line.end) next = line.end;
        const std::string piece = text.substr(line.start, next - line.start);
        const float width = MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
        if (width >= localX) return (localX - previousWidth < width - localX) ? index : next;
        previousWidth = width;
        index = next;
    }
    return line.end;
}

void TextElement::ClampCursor() {
    cursorPos = std::max(0, std::min(cursorPos, (int)text.size()));
    selectAnchor = std::max(0, std::min(selectAnchor, (int)text.size()));
}

void TextElement::SelectionRange(size_t& from, size_t& to) const {
    const int size = (int)text.size();
    const int a = std::max(0, std::min(cursorPos, size));
    const int b = std::max(0, std::min(selectAnchor, size));
    from = (size_t)std::min(a, b);
    to = (size_t)std::max(a, b);
}

bool TextElement::HasTextSelection() const {
    size_t from = 0, to = 0;
    SelectionRange(from, to);
    return to > from;
}

std::string TextElement::GetSelectedText() const {
    size_t from = 0, to = 0;
    SelectionRange(from, to);
    return text.substr(from, to - from);
}

void TextElement::SelectAll() {
    selectAnchor = 0;
    cursorPos = (int)text.size();
    cursorBlinkTimer = 0.0f;
    preferredX = -1.0f;
    lastEditKind = KindNone;
}

void TextElement::BeginEditing() {
    isEditing = true;
    autoStarted = false;
    edgeNavRequest = 0;
    textAtEditStart = text;
    cursorPos = (int)text.size();
    selectAnchor = cursorPos;
    cursorBlinkTimer = 0.0f;
    scrollX = 0.0f;
    scrollY = 0.0f;
    preferredX = -1.0f;
    selecting = false;
    lastEditKind = KindNone;
    undoStack.clear();
    redoStack.clear();
}

void TextElement::CommitEditing() {
    isEditing = false;
    autoStarted = false;
    selecting = false;
    selectAnchor = cursorPos;
    if (onTextCommitted) onTextCommitted(text);
}

void TextElement::CancelEditing() {
    text = textAtEditStart;
    isEditing = false;
    autoStarted = false;
    selecting = false;
    cursorPos = std::min(cursorPos, (int)text.size());
    selectAnchor = cursorPos;
    if (onEditCancelled) onEditCancelled();
}

void TextElement::StartEditing() {
    if (!editable) return;
    if (!isEditing) BeginEditing();
}

void TextElement::FinishEditingOnFocusLoss() {
    if (autoStarted && text == textAtEditStart) {
        isEditing = false;
        autoStarted = false;
        selecting = false;
        selectAnchor = cursorPos;
        return;
    }
    CommitEditing();
}

void TextElement::StartEditingFromNavigation() {
    if (!editable || disabled || isEditing) return;
    BeginEditing();
    autoStarted = true;
}

int TextElement::ConsumeEdgeNavRequest() {
    int request = edgeNavRequest;
    edgeNavRequest = 0;
    return request;
}

void TextElement::BeginPointerPress(Vector2 position) {
    pointer = position;
    pointerPress = true;
}

void TextElement::OnConfirmed() {
    WidgetElement::OnConfirmed();
    const bool fromPointer = pointerPress;
    pointerPress = false;
    if (disabled) return;
    if (!editable && !selectableText) return;

    const bool wasEditing = isEditing;
    if (editable && !isEditing) BeginEditing();

    if (!fromPointer) {
        if (editable && numericOnly) {
            dragging = true;
            dragMoved = false;
            dragStartMouseX = GetMouseX();
            dragStartValue = (float)atof(text.c_str());
        }
        return;
    }

    const double now = GetTime();
    const bool doubleClick = (now - lastClickTime) < 0.35
        && std::fabs(pointer.x - lastClickPosition.x) < 4.0f
        && std::fabs(pointer.y - lastClickPosition.y) < 4.0f;
    lastClickTime = doubleClick ? -10.0 : now;
    lastClickPosition = pointer;
    cursorBlinkTimer = 0.0f;
    preferredX = -1.0f;
    lastEditKind = KindNone;

    if (doubleClick) {
        SelectAll();
        selecting = false;
        dragging = false;
        return;
    }

    pressPointer = pointer;
    dragMoved = false;
    if (editable && numericOnly) {
        dragging = true;
        dragStartMouseX = GetMouseX();
        dragStartValue = (float)atof(text.c_str());
        return;
    }

    const View view = BuildView(lastResolvedRect, lastUiScale);
    const int index = (int)IndexAt(view, pointer);
    cursorPos = index;
    if (!(ShiftHeld() && wasEditing)) selectAnchor = index;
    selecting = true;
}

void TextElement::OnDeselected() {
    if (isEditing) FinishEditingOnFocusLoss();
    dragging = false;
    selecting = false;
    pointerPress = false;
    selectAnchor = cursorPos;
    WidgetElement::OnDeselected();
}

void TextElement::PushUndo(int kind) {
    const bool coalesce = kind == lastEditKind && (kind == KindTyping || kind == KindBackspace || kind == KindDelete);
    lastEditKind = kind;
    if (coalesce) return;
    undoStack.push_back({ text, cursorPos, selectAnchor });
    if (undoStack.size() > kUndoLimit) undoStack.erase(undoStack.begin());
    redoStack.clear();
}

bool TextElement::Undo() {
    if (undoStack.empty()) return false;
    redoStack.push_back({ text, cursorPos, selectAnchor });
    const Snapshot snapshot = undoStack.back();
    undoStack.pop_back();
    text = snapshot.text;
    cursorPos = snapshot.cursor;
    selectAnchor = snapshot.anchor;
    ClampCursor();
    lastEditKind = KindNone;
    return true;
}

bool TextElement::Redo() {
    if (redoStack.empty()) return false;
    undoStack.push_back({ text, cursorPos, selectAnchor });
    const Snapshot snapshot = redoStack.back();
    redoStack.pop_back();
    text = snapshot.text;
    cursorPos = snapshot.cursor;
    selectAnchor = snapshot.anchor;
    ClampCursor();
    lastEditKind = KindNone;
    return true;
}

bool TextElement::DeleteRange(size_t from, size_t to) {
    if (to <= from || from >= text.size()) return false;
    to = std::min(to, text.size());
    text.erase(from, to - from);
    cursorPos = (int)from;
    selectAnchor = cursorPos;
    return true;
}

bool TextElement::InsertTextAtCaret(const std::string& incoming, int kind) {
    size_t from = 0, to = 0;
    SelectionRange(from, to);
    std::string base = text;
    base.erase(from, to - from);
    const size_t limit = maxLength > 0 ? (size_t)maxLength : 0;
    const size_t room = limit > base.size() ? limit - base.size() : 0;
    const std::string accepted = TextEditing::FilterInsert(incoming, base, from, numericOnly, allowNewlines && !numericOnly, room);
    if (accepted.empty()) return false;
    PushUndo(kind);
    text = base;
    text.insert(from, accepted);
    cursorPos = (int)(from + accepted.size());
    selectAnchor = cursorPos;
    preferredX = -1.0f;
    return true;
}

void TextElement::MoveCaret(size_t target, bool extend) {
    cursorPos = (int)std::min(target, text.size());
    if (!extend) selectAnchor = cursorPos;
    preferredX = -1.0f;
    cursorBlinkTimer = 0.0f;
    lastEditKind = KindNone;
}

void TextElement::MoveVertical(int direction, bool extend, const View& view) {
    const int lineIndex = TextEditing::LineOf(view.lines, (size_t)cursorPos);
    const int target = lineIndex + direction;
    if (target < 0 || target >= (int)view.lines.size()) {
        if (extend) MoveCaret(direction < 0 ? 0 : text.size(), true);
        return;
    }
    const float wanted = preferredX >= 0.0f ? preferredX : CaretOffsetX(view, (size_t)cursorPos);
    const TextEditing::Line& line = view.lines[target];
    size_t index = line.start;
    float previousWidth = 0.0f;
    while (index < line.end) {
        size_t next = TextEditing::NextCodepoint(text, index);
        if (next > line.end) next = line.end;
        const std::string piece = text.substr(line.start, next - line.start);
        const float width = MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
        if (width >= wanted) {
            if (!(wanted - previousWidth < width - wanted)) index = next;
            break;
        }
        previousWidth = width;
        index = next;
    }
    MoveCaret(index, extend);
    preferredX = wanted;
}

void TextElement::UpdateVerticalClaims() {
    if (!IsKeyDown(KEY_UP)) upClaimed = false;
    if (!IsKeyDown(KEY_DOWN)) downClaimed = false;
    const std::vector<TextEditing::Line> lines = TextEditing::SplitLines(text);
    const int lineIndex = TextEditing::LineOf(lines, (size_t)cursorPos);
    const bool shift = ShiftHeld();
    if (shift || (lines.size() > 1 && lineIndex > 0)) upClaimed = true;
    if (shift || (lines.size() > 1 && lineIndex < (int)lines.size() - 1)) downClaimed = true;
}

bool TextElement::HandleEditingKeys(Rectangle rect, float uiScale) {
    bool changed = false;
    const bool shift = ShiftHeld();
    const bool command = CommandHeld();

    int codepoint;
    while ((codepoint = GetCharPressed()) != 0) {
        if (command) continue;
        if (InsertTextAtCaret(Utf8::Encode(codepoint), KindTyping)) changed = true;
    }

    if (command) {
        if (IsKeyPressed(KEY_A)) SelectAll();
        if (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_INSERT)) {
            if (HasTextSelection()) SetClipboardText(GetSelectedText().c_str());
        }
        if (IsKeyPressed(KEY_X)) {
            if (HasTextSelection()) {
                SetClipboardText(GetSelectedText().c_str());
                size_t from = 0, to = 0;
                SelectionRange(from, to);
                PushUndo(KindOther);
                if (DeleteRange(from, to)) changed = true;
            }
        }
        if (IsKeyPressed(KEY_V)) {
            const char* clip = GetClipboardText();
            if (clip) {
                size_t length = 0;
                while (length < kClipboardLimit && clip[length]) length++;
                if (InsertTextAtCaret(std::string(clip, length), KindOther)) changed = true;
            }
        }
        if (IsKeyPressed(KEY_Z) && !shift) {
            if (Undo()) changed = true;
        } else if ((IsKeyPressed(KEY_Z) && shift) || IsKeyPressed(KEY_Y)) {
            if (Redo()) changed = true;
        }
    } else {
        if (shift && IsKeyPressed(KEY_INSERT)) {
            const char* clip = GetClipboardText();
            if (clip) {
                size_t length = 0;
                while (length < kClipboardLimit && clip[length]) length++;
                if (InsertTextAtCaret(std::string(clip, length), KindOther)) changed = true;
            }
        }
        if (shift && IsKeyPressed(KEY_DELETE) && HasTextSelection()) {
            SetClipboardText(GetSelectedText().c_str());
            size_t from = 0, to = 0;
            SelectionRange(from, to);
            PushUndo(KindOther);
            if (DeleteRange(from, to)) changed = true;
            return changed;
        }
    }

    if (KeyRepeated(KEY_BACKSPACE)) {
        size_t from = 0, to = 0;
        SelectionRange(from, to);
        if (to > from) {
            PushUndo(KindOther);
            if (DeleteRange(from, to)) changed = true;
        } else if (cursorPos > 0) {
            PushUndo(KindBackspace);
            const size_t start = command ? TextEditing::WordLeft(text, (size_t)cursorPos) : TextEditing::PrevCodepoint(text, (size_t)cursorPos);
            if (DeleteRange(start, (size_t)cursorPos)) changed = true;
        }
        preferredX = -1.0f;
    }
    if (KeyRepeated(KEY_DELETE) && !shift) {
        size_t from = 0, to = 0;
        SelectionRange(from, to);
        if (to > from) {
            PushUndo(KindOther);
            if (DeleteRange(from, to)) changed = true;
        } else if (cursorPos < (int)text.size()) {
            PushUndo(KindDelete);
            const size_t end = command ? TextEditing::WordRight(text, (size_t)cursorPos) : TextEditing::NextCodepoint(text, (size_t)cursorPos);
            if (DeleteRange((size_t)cursorPos, end)) changed = true;
        }
        preferredX = -1.0f;
    }

    if (KeyRepeated(KEY_LEFT)) {
        size_t from = 0, to = 0;
        SelectionRange(from, to);
        if (!shift && to > from && !command) {
            MoveCaret(from, false);
        } else if (cursorPos == 0 && !shift && !command) {
            edgeNavRequest = -1;
            cursorBlinkTimer = 0.0f;
        } else {
            const size_t target = command ? TextEditing::WordLeft(text, (size_t)cursorPos) : TextEditing::PrevCodepoint(text, (size_t)cursorPos);
            MoveCaret(target, shift);
        }
    }
    if (KeyRepeated(KEY_RIGHT)) {
        size_t from = 0, to = 0;
        SelectionRange(from, to);
        if (!shift && to > from && !command) {
            MoveCaret(to, false);
        } else if (cursorPos >= (int)text.size() && !shift && !command) {
            edgeNavRequest = 1;
            cursorBlinkTimer = 0.0f;
        } else {
            const size_t target = command ? TextEditing::WordRight(text, (size_t)cursorPos) : TextEditing::NextCodepoint(text, (size_t)cursorPos);
            MoveCaret(target, shift);
        }
    }

    const View view = BuildView(rect, uiScale);
    if (KeyRepeated(KEY_UP)) {
        if (view.lines.size() > 1 || shift) MoveVertical(-1, shift, view);
    }
    if (KeyRepeated(KEY_DOWN)) {
        if (view.lines.size() > 1 || shift) MoveVertical(1, shift, view);
    }

    if (IsKeyPressed(KEY_HOME)) {
        const size_t target = command ? 0 : view.lines[TextEditing::LineOf(view.lines, (size_t)cursorPos)].start;
        MoveCaret(target, shift);
    }
    if (IsKeyPressed(KEY_END)) {
        const size_t target = command ? text.size() : view.lines[TextEditing::LineOf(view.lines, (size_t)cursorPos)].end;
        MoveCaret(target, shift);
    }

    return changed;
}

void TextElement::EnsureCaretVisible(Rectangle rect, float uiScale) {
    const View view = BuildView(rect, uiScale);
    const float viewWidth = std::max(1.0f, rect.width - view.padding * 2.0f);
    float widest = 0.0f;
    for (const TextEditing::Line& line : view.lines) {
        const std::string piece = text.substr(line.start, line.end - line.start);
        widest = std::max(widest, MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x);
    }
    if (widest <= viewWidth) {
        scrollX = 0.0f;
    } else {
        const float caretX = CaretOffsetX(view, (size_t)cursorPos);
        if (caretX - scrollX > viewWidth) scrollX = caretX - viewWidth;
        if (caretX < scrollX) scrollX = caretX;
        scrollX = std::max(0.0f, std::min(scrollX, widest - viewWidth + 2.0f));
    }

    if (view.lines.size() > 1) {
        const float viewHeight = std::max(1.0f, rect.height - view.padding * 2.0f);
        const int lineIndex = TextEditing::LineOf(view.lines, (size_t)cursorPos);
        const float top = view.lineHeight * (float)lineIndex;
        const float bottom = top + view.lineHeight;
        if (top < scrollY) scrollY = top;
        if (bottom > scrollY + viewHeight) scrollY = bottom - viewHeight;
        scrollY = std::max(0.0f, scrollY);
    } else {
        scrollY = 0.0f;
    }
}

void TextElement::TickReadOnlySelection(Rectangle rect, float uiScale) {
    ClampCursor();
    const bool pressedOutside = (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE))
        && !CheckCollisionPointRec(GetMousePosition(), rect);
    if (pressedOutside) {
        selectAnchor = cursorPos;
        selecting = false;
    }

    if (selecting) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const View view = BuildView(rect, uiScale);
            cursorPos = (int)IndexAt(view, pointer);
        } else {
            selecting = false;
        }
    }

    const bool focused = owningWidget && owningWidget->currentSelection == this && WidgetInput::WidgetHasKeyboard(owningWidget);
    if (focused && CommandHeld()) {
        if (IsKeyPressed(KEY_A)) SelectAll();
        if ((IsKeyPressed(KEY_C) || IsKeyPressed(KEY_INSERT)) && HasTextSelection()) {
            SetClipboardText(GetSelectedText().c_str());
        }
    }
}

void TextElement::OnTickSelf(float deltaTime, Rectangle rect, float uiScale) {
    selectable = editable || selectableText;
    lastUiScale = uiScale;
    if (!editable) {
        if (selectableText) TickReadOnlySelection(rect, uiScale);
        return;
    }
    if (!isEditing) { dragging = false; selecting = false; return; }
    WidgetInput::MarkKeyboardCaptured();
    ClampCursor();

    bool pressedOutside = (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE))
        && !CheckCollisionPointRec(GetMousePosition(), rect);
    if (pressedOutside) {
        FinishEditingOnFocusLoss();
        return;
    }

    if (dragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            int dx = GetMouseX() - dragStartMouseX;
            if (std::abs(dx) >= 3) dragMoved = true;
            float delta = dx * 0.1f;
            float scale = 1.0f;
            if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) scale = 0.1f;
            if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) scale = 10.0f;
            std::string formatted = FormatDragValue(dragStartValue + delta * scale);
            if (formatted != text) {
                text = formatted;
                cursorPos = (int)text.size();
                selectAnchor = cursorPos;
                cursorBlinkTimer = 0.0f;
                if (onTextChanged) onTextChanged(text);
            }
        } else {
            dragging = false;
            if (!dragMoved) {
                const View view = BuildView(rect, uiScale);
                cursorPos = (int)IndexAt(view, pressPointer);
                selectAnchor = cursorPos;
                cursorBlinkTimer = 0.0f;
            }
        }
    }

    if (selecting) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const View view = BuildView(rect, uiScale);
            const int index = (int)IndexAt(view, pointer);
            if (index != cursorPos) {
                cursorPos = index;
                cursorBlinkTimer = 0.0f;
                preferredX = -1.0f;
            }
        } else {
            selecting = false;
        }
    }

    cursorBlinkTimer += deltaTime;
    if (cursorBlinkTimer > 1.0f) cursorBlinkTimer -= 1.0f;

    UpdateVerticalClaims();
    const bool changed = HandleEditingKeys(rect, uiScale);

    const bool shift = ShiftHeld();
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        if (shift && allowNewlines && !numericOnly) {
            if (InsertTextAtCaret("\n", KindOther)) {
                cursorBlinkTimer = 0.0f;
                if (onTextChanged) onTextChanged(text);
            }
            EnsureCaretVisible(rect, uiScale);
            return;
        }
        CommitEditing();
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE)) {
        CancelEditing();
        return;
    }

    if (changed) {
        cursorBlinkTimer = 0.0f;
        if (onTextChanged) onTextChanged(text);
    }
    ClampCursor();
    EnsureCaretVisible(rect, uiScale);
}

void TextElement::DrawTextLines(const View& view) {
    const bool singleLine = view.lines.size() <= 1;
    size_t selFrom = 0, selTo = 0;
    SelectionRange(selFrom, selTo);
    const bool showSelection = selTo > selFrom && (isEditing || selectableText);

    for (int i = 0; i < (int)view.lines.size(); i++) {
        const TextEditing::Line& line = view.lines[i];
        const Vector2 origin = OriginOf(view, i);

        if (showSelection) {
            const size_t lineLimit = line.end + (line.end < text.size() ? 1 : 0);
            const size_t lo = std::max(selFrom, line.start);
            const size_t hi = std::min(selTo, lineLimit);
            if (hi > lo) {
                const size_t visibleLo = std::min(lo, line.end);
                const size_t visibleHi = std::min(hi, line.end);
                float x0 = 0.0f, x1 = 0.0f;
                if (visibleLo > line.start) {
                    const std::string piece = text.substr(line.start, visibleLo - line.start);
                    x0 = MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
                }
                if (visibleHi > line.start) {
                    const std::string piece = text.substr(line.start, visibleHi - line.start);
                    x1 = MeasureTextEx(view.font, piece.c_str(), view.size, view.spacing).x;
                }
                if (hi > line.end) x1 += view.size * 0.35f;
                float top = origin.y;
                float height = view.lineHeight;
                if (singleLine && editable) {
                    top = view.rect.y + view.padding * 0.75f;
                    height = view.rect.height - view.padding * 1.5f;
                }
                DrawRectangleRec({ origin.x + x0, top, x1 - x0, height }, selectionColor);
            }
        }

        if (line.end > line.start) {
            const std::string piece = text.substr(line.start, line.end - line.start);
            DrawTextEx(view.font, piece.c_str(), origin, view.size, view.spacing, color);
        }
    }
}

void TextElement::OnDrawSelf(Rectangle rect, float uiScale) {
    Font font = WidgetFont::Get();
    float scaledSize = fontSize * uiScale;
    float spacing = scaledSize / 10.0f;

    if (!editable) {
        if (selectableText) {
            ScissorStack::Push(rect);
            const View view = BuildView(rect, uiScale);
            DrawTextLines(view);
            ScissorStack::Pop();
            return;
        }
        std::string shown = text;
        Vector2 textSize = MeasureTextEx(font, shown.c_str(), scaledSize, spacing);
        if (truncateToRect && textSize.x > rect.width) {
            const std::string ellipsis = "...";
            while (!shown.empty()) {
                while (!shown.empty() && ((unsigned char)shown.back() & 0xC0) == 0x80) shown.pop_back();
                if (!shown.empty()) shown.pop_back();
                textSize = MeasureTextEx(font, (shown + ellipsis).c_str(), scaledSize, spacing);
                if (textSize.x <= rect.width) break;
            }
            shown += ellipsis;
        }
        float drawX = rect.x + (rect.width - textSize.x) * pivot.x;
        float drawY = rect.y + (rect.height - textSize.y) * pivot.y;
        DrawTextEx(font, shown.c_str(), {drawX, drawY}, scaledSize, spacing, color);
        return;
    }

    DrawRectangleRec(rect, backgroundColor);
    Color border = (isEditing || interactionState == WidgetInteractionState::Selected) ? editingBorderColor : borderColor;
    DrawRectangleLinesEx(rect, 1.0f, border);

    float padding = 4.0f * uiScale;
    ScissorStack::Push(rect);

    const View view = BuildView(rect, uiScale);
    if (text.empty() && !isEditing && !placeholder.empty()) {
        DrawTextEx(font, placeholder.c_str(), {rect.x + padding, rect.y + (rect.height - scaledSize) * 0.5f},
                   scaledSize, spacing, placeholderColor);
    } else {
        DrawTextLines(view);
    }

    if (isEditing && cursorBlinkTimer < 0.5f) {
        const size_t caret = (size_t)std::max(0, std::min(cursorPos, (int)text.size()));
        const int lineIndex = TextEditing::LineOf(view.lines, caret);
        const Vector2 origin = OriginOf(view, lineIndex);
        const float cursorX = origin.x + CaretOffsetX(view, caret);
        float top = rect.y + 3.0f * uiScale;
        float bottom = rect.y + rect.height - 3.0f * uiScale;
        if (view.lines.size() > 1) {
            top = origin.y;
            bottom = origin.y + view.lineHeight;
        }
        DrawLineEx({cursorX, top}, {cursorX, bottom}, 1.0f, color);
    }

    ScissorStack::Pop();
}
