#include "DockArea.h"
#include "PanelCache.h"
#include "raylib.h"
#include "UITheme.h"
#include "Core/ProfilerRender.h"
#include "Core/SafeParse.h"
#include "Core/Widgets/WidgetInput.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

static const float FLOAT_HEADER_H = 22.0f;
static const float DRAG_THRESHOLD = 6.0f;
static const float FLOAT_EDGE_GRAB = 5.0f;
static const float FLOAT_CORNER_GRAB = 12.0f;
static const float FLOAT_MIN_W = 160.0f;
static const float FLOAT_MIN_H = 100.0f;

static int FloatResizeEdgesAt(Rectangle b, Vector2 m) {
    if (!CheckCollisionPointRec(m, b)) return 0;
    bool left   = m.x < b.x + FLOAT_EDGE_GRAB;
    bool right  = m.x > b.x + b.width - FLOAT_EDGE_GRAB;
    bool top    = m.y < b.y + FLOAT_EDGE_GRAB;
    bool bottom = m.y > b.y + b.height - FLOAT_EDGE_GRAB;
    bool cornerX = m.x < b.x + FLOAT_CORNER_GRAB || m.x > b.x + b.width - FLOAT_CORNER_GRAB;
    bool cornerY = m.y < b.y + FLOAT_CORNER_GRAB || m.y > b.y + b.height - FLOAT_CORNER_GRAB;
    int edges = 0;
    if (left || (cornerX && (top || bottom) && m.x < b.x + b.width * 0.5f)) edges |= 1;
    if (right || (cornerX && (top || bottom) && m.x >= b.x + b.width * 0.5f)) edges |= 2;
    if (top || (cornerY && (left || right) && m.y < b.y + b.height * 0.5f)) edges |= 4;
    if (bottom || (cornerY && (left || right) && m.y >= b.y + b.height * 0.5f)) edges |= 8;
    return edges;
}

static int FloatResizeCursor(int edges) {
    if (edges == 1 || edges == 2) return MOUSE_CURSOR_RESIZE_EW;
    if (edges == 4 || edges == 8) return MOUSE_CURSOR_RESIZE_NS;
    if (edges == 5 || edges == 10) return MOUSE_CURSOR_RESIZE_NWSE;
    return MOUSE_CURSOR_RESIZE_NESW;
}

static bool DockAreaCloseButton(Rectangle r, bool& outHovered) {
    Vector2 mp = GetMousePosition();
    const UIPalette& theme = UITheme::Get();
    outHovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mp, r);
    if (outHovered) DrawRectangleRec(r, theme.danger);
    Color textColor = outHovered ? theme.buttonText : theme.textSecondary;
    int textW = MeasureText("x", 10);
    DrawText("x", (int)(r.x + (r.width - textW) / 2.0f), (int)(r.y + (r.height - 10) / 2.0f), 10, textColor);
    return outHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// Setup

void DockArea::SetPanels(const std::vector<Panel*>& p) {
    panels = p;
}

Panel* DockArea::GetPanel(const std::string& name) const {
    for (Panel* p : panels)
        if (p->GetName() == name) return p;
    return nullptr;
}

void DockArea::ResetInteraction() {
    activeSplitter     = nullptr;
    pendingDrag        = false;
    pendingDragPanel.clear();
    pendingDragNode    = nullptr;
    dragging           = false;
    dragPanelName.clear();
    dragSourceNode     = nullptr;
    dragFloatingSource = nullptr;
}

void DockArea::SetDefaultLayout(std::unique_ptr<DockNode> r) {
    ResetInteraction();
    root = std::move(r);
    floating.clear();
}

std::unique_ptr<DockNode> DockArea::TakeLayout() {
    ResetInteraction();
    return std::move(root);
}

// Layout pass

void DockArea::LayoutNode(DockNode* node, Rectangle area) {
    node->bounds = area;
    if (node->IsLeaf()) return;

    Rectangle a = area, b = area;
    if (node->type == DockNode::Type::SplitH) {
        a.width = (area.width - DOCK_SPLITTER_SIZE) * node->splitRatio;
        b.x     = area.x + a.width + DOCK_SPLITTER_SIZE;
        b.width = area.width - a.width - DOCK_SPLITTER_SIZE;
    } else {
        a.height = (area.height - DOCK_SPLITTER_SIZE) * node->splitRatio;
        b.y      = area.y + a.height + DOCK_SPLITTER_SIZE;
        b.height = area.height - a.height - DOCK_SPLITTER_SIZE;
    }
    LayoutNode(node->first.get(),  a);
    LayoutNode(node->second.get(), b);
}

// Main render: panel content only, no overlays

void DockArea::RenderPanel(Panel* panel, bool cacheable) {
    const void* previousScope = WidgetInput::GetInputScope();
    WidgetInput::SetInputScope(panel);
    {
        PROFILE_RENDER_SCOPE_DYN(std::string("Panel: ") + panel->GetName());
        if (!cacheable || !PanelCache::TryDraw(panel)) {
            panel->Render();
            if (cacheable) PanelCache::Capture(panel);
        }
    }
    WidgetInput::SetInputScope(previousScope);
}

Panel* DockArea::FindPanelByOwner(const void* owner) const {
    if (!owner) return nullptr;
    for (Panel* p : panels) {
        if (static_cast<const void*>(p) == owner) return p;
    }
    for (const FloatingPanel& fp : floating) {
        if (static_cast<const void*>(fp.panel) == owner) return fp.panel;
    }
    return nullptr;
}

Panel* DockArea::FindPanelAt(Vector2 pos) const {
    for (int i = (int)floating.size() - 1; i >= 0; i--) {
        const FloatingPanel& fp = floating[i];
        if (fp.panel && fp.panel->IsVisible() && CheckCollisionPointRec(pos, fp.bounds)) return fp.panel;
    }
    if (!CheckCollisionPointRec(pos, lastArea)) return nullptr;

    if (!maximizedPanelName.empty()) {
        Panel* p = GetPanel(maximizedPanelName);
        return (p && p->IsVisible()) ? p : nullptr;
    }

    DockNode* leaf = FindLeafAt(pos);
    if (!leaf || leaf->panelNames.empty()) return nullptr;
    int idx = leaf->activeTab;
    if (idx < 0 || idx >= (int)leaf->panelNames.size()) idx = 0;
    Panel* p = GetPanel(leaf->panelNames[idx]);
    return (p && p->IsVisible()) ? p : nullptr;
}

void DockArea::UpdateFocus() {
    const std::string device = WidgetInput::kEditorDevice;
    double now = GetTime();
    bool resumed = (now - lastRenderTime) > 0.25;
    lastRenderTime = now;

    if (resumed) {
        pendingDrag     = false;
        pendingDragNode = nullptr;
        activeSplitter  = nullptr;
    }

    if (WidgetInput::HasModal(device)) return;

    bool pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT)
        || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)
        || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
    if (pressed) {
        Panel* hit = FindPanelAt(GetMousePosition());
        if (hit) {
            focusedPanel = hit;
            WidgetInput::ClaimOwnerFocus(hit, device);
        }
        return;
    }

    Panel* owned = FindPanelByOwner(WidgetInput::GetFocusOwner(device));
    if (owned) {
        focusedPanel = owned;
        return;
    }

    if (resumed && focusedPanel && FindPanelByOwner(focusedPanel)) {
        WidgetInput::ClaimOwnerFocus(focusedPanel, device);
    }
}

void DockArea::Render(Rectangle area) {
    lastArea = area;
    if (!root) return;
    UpdateFocus();
    // Reset cursor each frame; hover checks below will override if still applicable.
    if (!dragging && !pendingDrag && !activeSplitter)
        SetMouseCursor(MOUSE_CURSOR_DEFAULT);

    if (!maximizedPanelName.empty()) {
        Panel* p = GetPanel(maximizedPanelName);
        if (p && p->IsVisible()) {
            const UIPalette& theme = UITheme::Get();
            Rectangle bar = { area.x, area.y, area.width, DOCK_TAB_HEIGHT };
            DrawRectangleRec(bar, theme.tabBar);
            std::string maxLabel = p->IsDirty() ? (std::string(p->GetName()) + " *") : p->GetName();
            DrawText(maxLabel.c_str(), (int)bar.x + 10, (int)bar.y + 5, 11, theme.textPrimary);

            Rectangle content = area;
            content.y      += DOCK_TAB_HEIGHT;
            content.height -= DOCK_TAB_HEIGHT;
            p->bounds = content;
            RenderPanel(p);
            return;
        }
        maximizedPanelName.clear();
    }

    LayoutNode(root.get(), area);
    RenderNode(root.get());
}

// Overlays: floating panels, drag ghost, drop highlights
// Called by the editor after Render() but before the menu bar popup,
// so these appear above panel content but below the menu.

void DockArea::RenderOverlays() {
    Vector2 mouse = GetMousePosition();

    if (!dragging && !pendingDrag && !WidgetInput::HasModal(WidgetInput::kEditorDevice)
        && (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE))) {
        for (int i = (int)floating.size() - 1; i >= 0; i--) {
            const FloatingPanel& cand = floating[i];
            if (!cand.panel || !cand.panel->IsVisible() || !CheckCollisionPointRec(mouse, cand.bounds)) continue;
            if (i != (int)floating.size() - 1) std::rotate(floating.begin() + i, floating.begin() + i + 1, floating.end());
            break;
        }
    }

    const FloatingPanel* topFloating = nullptr;
    for (int i = (int)floating.size() - 1; i >= 0; i--) {
        const FloatingPanel& cand = floating[i];
        if (cand.panel && cand.panel->IsVisible() && CheckCollisionPointRec(mouse, cand.bounds)) { topFloating = &cand; break; }
    }
    FloatingPanel* movingFloating = nullptr;
    int cursorEdges = 0;
    for (FloatingPanel& fp : floating) {
        Panel* p = fp.panel;
        if (!p || !p->IsVisible()) continue;

        const UIPalette& theme = UITheme::Get();

        Rectangle full    = fp.bounds;
        WidgetInput::AddOccluder(full, p);
        WidgetInput::SetInputScope(p);
        Rectangle header  = { full.x, full.y, full.width, FLOAT_HEADER_H };
        Rectangle content = { full.x, full.y + FLOAT_HEADER_H,
                               full.width, full.height - FLOAT_HEADER_H };

        DrawRectangleRec(full, theme.panelBg);
        DrawRectangleLinesEx(full, 1, theme.panelBorder);
        DrawRectangleRec(header, theme.buttonBg);
        std::string headerLabel = p->IsDirty() ? (std::string(p->GetName()) + " *") : p->GetName();
        DrawText(headerLabel.c_str(), (int)header.x + 8,
                 (int)(header.y + (header.height - 11) / 2.0f), 11, theme.tabText);

        Rectangle closeRect = { full.x + full.width - 20, full.y + 3, 16, 16 };
        bool closeHov = false;
        if (DockAreaCloseButton(closeRect, closeHov))
            p->SetVisible(false);

        if (!dragging && !pendingDrag) {
            if (fp.resizeEdges) {
                if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                    float dx = mouse.x - fp.resizeStartMouse.x;
                    float dy = mouse.y - fp.resizeStartMouse.y;
                    Rectangle sb = fp.resizeStartBounds;
                    Rectangle nb = sb;
                    if (fp.resizeEdges & 1) { nb.x = std::min(sb.x + dx, sb.x + sb.width - FLOAT_MIN_W); nb.width = sb.x + sb.width - nb.x; }
                    if (fp.resizeEdges & 2) nb.width = std::max(FLOAT_MIN_W, sb.width + dx);
                    if (fp.resizeEdges & 4) { nb.y = std::min(sb.y + dy, sb.y + sb.height - FLOAT_MIN_H); nb.height = sb.y + sb.height - nb.y; }
                    if (fp.resizeEdges & 8) nb.height = std::max(FLOAT_MIN_H, sb.height + dy);
                    fp.bounds = nb;
                    cursorEdges = fp.resizeEdges;
                } else {
                    fp.resizeEdges = 0;
                }
            } else if (fp.draggingHeader) {
                if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                    fp.bounds.x = mouse.x - fp.dragOffset.x;
                    fp.bounds.y = mouse.y - fp.dragOffset.y;
                    movingFloating = &fp;
                } else {
                    fp.draggingHeader = false;
                    DockNode* dropNode = nullptr;
                    DropZone dropZone = DropZone::None;
                    bool dropOnTabBar = false;
                    if (FloatingDropTarget(mouse, &fp, dropNode, dropZone, dropOnTabBar)) {
                        dragging           = true;
                        dragPanelName      = p->GetName();
                        dragSourceNode     = nullptr;
                        dragFloatingSource = &fp;
                        dragPos            = mouse;
                    }
                }
            } else if (&fp == topFloating && !WidgetInput::IsMouseBlocked() && !closeHov) {
                int edges = FloatResizeEdgesAt(full, mouse);
                if (edges) cursorEdges = edges;
                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    if (edges) {
                        fp.resizeEdges = edges;
                        fp.resizeStartBounds = fp.bounds;
                        fp.resizeStartMouse = mouse;
                    } else if (CheckCollisionPointRec(mouse, header)) {
                        fp.draggingHeader = true;
                        fp.dragOffset = { mouse.x - full.x, mouse.y - full.y };
                    }
                }
            }
        }

        p->bounds = content;
        RenderPanel(p, false);
    }
    WidgetInput::SetInputScope(nullptr);

    if (movingFloating) {
        DockNode* dropNode = nullptr;
        DropZone dropZone = DropZone::None;
        bool dropOnTabBar = false;
        if (FloatingDropTarget(mouse, movingFloating, dropNode, dropZone, dropOnTabBar)) {
            if (dropOnTabBar) {
                Rectangle tabBar = { dropNode->bounds.x, dropNode->bounds.y, dropNode->bounds.width, DOCK_TAB_HEIGHT };
                DrawRectangleRec(tabBar, UITheme::Get().dropZone);
                DrawRectangleLinesEx(tabBar, 2, UITheme::Get().dropBorder);
            } else {
                DrawDropHighlight(dropNode, dropZone);
            }
        }
    }

    if (cursorEdges) {
        SetMouseCursor(FloatResizeCursor(cursorEdges));
        floatCursorSet = true;
    } else if (floatCursorSet) {
        SetMouseCursor(MOUSE_CURSOR_DEFAULT);
        floatCursorSet = false;
    }

    // Pending drag: wait for mouse to move past threshold before committing to drag.
    if (pendingDrag) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float dx = mouse.x - pendingDragOrigin.x;
            float dy = mouse.y - pendingDragOrigin.y;
            if (dx * dx + dy * dy > DRAG_THRESHOLD * DRAG_THRESHOLD) {
                dragging           = true;
                dragPanelName      = pendingDragPanel;
                dragSourceNode     = pendingDragNode;
                dragFloatingSource = nullptr;
                pendingDrag        = false;
            }
        } else {
            pendingDrag = false;
        }
    }

    // Active drag: drop highlights and ghost.
    if (dragging) {
        dragPos = mouse;

        DockNode* target = FindLeafAt(mouse);
        if (target && target != dragSourceNode) {
            Rectangle tabBar = { target->bounds.x, target->bounds.y,
                                 target->bounds.width, DOCK_TAB_HEIGHT };
            if (CheckCollisionPointRec(mouse, tabBar)) {
                DrawRectangleRec(tabBar, UITheme::Get().dropZone);
                DrawRectangleLinesEx(tabBar, 2, UITheme::Get().dropBorder);
            } else {
                DropZone zone = GetDropZone(target->bounds, mouse);
                if (zone != DropZone::None)
                    DrawDropHighlight(target, zone);
            }
        }

        DrawRectangle((int)mouse.x - 40, (int)mouse.y - 8, 80, 18, { 60, 100, 180, 160 });
        DrawText(dragPanelName.c_str(), (int)mouse.x - 36, (int)mouse.y - 5, 11, WHITE);

        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
            EndDrag(mouse);
    }
}

// Node render

void DockArea::RenderNode(DockNode* node) {
    if (node->IsLeaf()) {
        RenderTabBar(node);
        if (!node->panelNames.empty()) {
            int idx = node->activeTab;
            if (idx < 0 || idx >= (int)node->panelNames.size()) idx = 0;
            Panel* p = GetPanel(node->panelNames[idx]);
            if (p && p->IsVisible()) {
                Rectangle content = node->bounds;
                content.y      += DOCK_TAB_HEIGHT;
                content.height -= DOCK_TAB_HEIGHT;
                p->bounds = content;
                RenderPanel(p);
            }
        }
    } else {
        RenderSplitter(node);
        RenderNode(node->first.get());
        RenderNode(node->second.get());
    }
}

// Tab bar

void DockArea::RenderTabBar(DockNode* node) {
    const UIPalette& theme = UITheme::Get();

    Rectangle bar = { node->bounds.x, node->bounds.y, node->bounds.width, DOCK_TAB_HEIGHT };
    DrawRectangleRec(bar, theme.tabBar);

    Vector2 mouse = GetMousePosition();
    float tabX = bar.x;
    const float tabPad = 10.0f;
    const float closeW = 14.0f;

    for (int i = 0; i < (int)node->panelNames.size(); i++) {
        const std::string& pname = node->panelNames[i];
        Panel* tabPanel = GetPanel(pname);
        std::string label = (tabPanel && tabPanel->IsDirty()) ? (pname + " *") : pname;
        float textW = (float)MeasureText(label.c_str(), 11);
        float tabW  = textW + tabPad * 2 + closeW + 4;

        Rectangle tabRect = { tabX, bar.y, tabW, bar.height };
        bool hovered = CheckCollisionPointRec(mouse, tabRect);
        bool active  = (i == node->activeTab);

        DrawRectangleRec(tabRect, active ? theme.surfaceSelected : (hovered ? theme.surfaceHover : theme.tabBar));
        DrawRectangle((int)tabRect.x, (int)(tabRect.y + tabRect.height - 1), (int)tabRect.width, 1,
                      active ? theme.accent : Color{ 55, 55, 60, 255 });
        DrawText(label.c_str(), (int)(tabX + tabPad),
                 (int)(bar.y + (bar.height - 11) / 2.0f), 11, theme.tabText);

        Rectangle closeRect = { tabX + tabW - closeW - 3, bar.y + (bar.height - closeW) / 2.0f, closeW, closeW };
        bool closeHov = false;
        bool closeClicked = DockAreaCloseButton(closeRect, closeHov);

        if (closeClicked) {
            SetPanelVisible(pname, false);
            if (node->activeTab >= (int)node->panelNames.size())
                node->activeTab = (int)node->panelNames.size() - 1;
        } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hovered && !closeHov &&
                   !dragging && !pendingDrag && !WidgetInput::IsMouseBlocked()) {
            node->activeTab   = i;
            pendingDrag       = true;
            pendingDragPanel  = pname;
            pendingDragNode   = node;
            pendingDragOrigin = mouse;
        }

        tabX += tabW;
    }
}

// Splitter

void DockArea::RenderSplitter(DockNode* node) {
    bool horiz = (node->type == DockNode::Type::SplitH);
    Rectangle splitter;
    if (horiz) {
        float x = node->first->bounds.x + node->first->bounds.width;
        splitter = { x, node->bounds.y, DOCK_SPLITTER_SIZE, node->bounds.height };
    } else {
        float y = node->first->bounds.y + node->first->bounds.height;
        splitter = { node->bounds.x, y, node->bounds.width, DOCK_SPLITTER_SIZE };
    }

    Vector2 mouse = GetMousePosition();
    bool hovered = CheckCollisionPointRec(mouse, splitter);

    const UIPalette& theme = UITheme::Get();
    DrawRectangleRec(splitter, (hovered || activeSplitter == node) ? theme.splitterHover : theme.splitter);

    if ((hovered || activeSplitter == node) && !dragging && !pendingDrag)
        SetMouseCursor(horiz ? MOUSE_CURSOR_RESIZE_EW : MOUSE_CURSOR_RESIZE_NS);

    if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !dragging && !pendingDrag && !WidgetInput::IsMouseBlocked()) {
        activeSplitter       = node;
        splitterDragStart    = mouse;
        splitterRatioAtStart = node->splitRatio;
    }

    if (activeSplitter == node) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float delta, total;
            if (horiz) {
                delta = mouse.x - splitterDragStart.x;
                total = node->bounds.width - DOCK_SPLITTER_SIZE;
            } else {
                delta = mouse.y - splitterDragStart.y;
                total = node->bounds.height - DOCK_SPLITTER_SIZE;
            }
            float newRatio = splitterRatioAtStart + delta / total;
            float minRatio = DOCK_MIN_SIZE / total;
            node->splitRatio = std::max(minRatio, std::min(1.0f - minRatio, newRatio));
        } else {
            activeSplitter = nullptr;
            SetMouseCursor(MOUSE_CURSOR_DEFAULT);
        }
    }
}

// Drag and drop

void DockArea::EndDrag(Vector2 mousePos) {
    dragging = false;
    SetMouseCursor(MOUSE_CURSOR_DEFAULT);

    DockNode* target = FindLeafAt(mousePos);

    if (target && target != dragSourceNode) {
        Rectangle tabBar = { target->bounds.x, target->bounds.y,
                             target->bounds.width, DOCK_TAB_HEIGHT };
        // Drop onto another tab bar - merge as a new tab.
        if (CheckCollisionPointRec(mousePos, tabBar)) {
            RemoveFromSource();
            PruneEmptyNodes(root);
            target = FindLeafAt(mousePos);
            if (!target && root && root->IsLeaf()) target = root.get();
            if (target) ReattachToNode(target, dragPanelName, DropZone::Center);
            FinishReattach();
            return;
        }

        // Drop onto a content zone - split.
        DropZone zone = GetDropZone(target->bounds, mousePos);
        if (zone != DropZone::None) {
            RemoveFromSource();
            PruneEmptyNodes(root);
            target = FindLeafAt(mousePos);
            if (!target && root && root->IsLeaf()) target = root.get();
            if (target) ReattachToNode(target, dragPanelName, zone);
            FinishReattach();
            return;
        }
    }

    // Released outside any valid target - become floating.
    if (dragFloatingSource) {
        dragFloatingSource = nullptr;
    } else {
        if (dragSourceNode) {
            DetachFromNode(dragSourceNode, dragPanelName);
            PruneEmptyNodes(root);
        }
        Panel* p = GetPanel(dragPanelName);
        if (p) {
            FloatingPanel fp;
            fp.panel  = p;
            fp.bounds = { mousePos.x - 150, mousePos.y - 10, 400, 300 };
            p->SetVisible(true);
            floating.push_back(fp);
        }
    }

    dragSourceNode     = nullptr;
    dragFloatingSource = nullptr;
}

void DockArea::RemoveFromSource() {
    if (dragFloatingSource) {
        dragFloatingSource->panel->SetVisible(false);
        floating.erase(
            std::remove_if(floating.begin(), floating.end(),
                [this](const FloatingPanel& fp) { return &fp == dragFloatingSource; }),
            floating.end());
        dragFloatingSource = nullptr;
    } else if (dragSourceNode) {
        DetachFromNode(dragSourceNode, dragPanelName);
        dragSourceNode = nullptr;
    }
}

void DockArea::FinishReattach() {
    Panel* p = GetPanel(dragPanelName);
    if (p) p->SetVisible(true);
    dragSourceNode     = nullptr;
    dragFloatingSource = nullptr;
}

void DockArea::DetachFromNode(DockNode* node, const std::string& panelName) {
    auto& names = node->panelNames;
    names.erase(std::remove(names.begin(), names.end(), panelName), names.end());
    if (node->activeTab >= (int)names.size())
        node->activeTab = (int)names.size() - 1;
    if (node->activeTab < 0) node->activeTab = 0;
}

void DockArea::ReattachToNode(DockNode* node, const std::string& panelName, DropZone zone) {
    if (zone == DropZone::Center) {
        node->panelNames.push_back(panelName);
        node->activeTab = (int)node->panelNames.size() - 1;
        return;
    }

    auto newLeaf = std::make_unique<DockNode>();
    newLeaf->panelNames = { panelName };
    newLeaf->activeTab  = 0;
    newLeaf->type       = DockNode::Type::Leaf;

    auto existingLeaf = std::make_unique<DockNode>();
    existingLeaf->panelNames = node->panelNames;
    existingLeaf->activeTab  = node->activeTab;
    existingLeaf->type       = DockNode::Type::Leaf;

    node->panelNames.clear();

    bool newFirst    = (zone == DropZone::Left || zone == DropZone::Top);
    node->type       = (zone == DropZone::Left || zone == DropZone::Right)
                       ? DockNode::Type::SplitH : DockNode::Type::SplitV;
    node->splitRatio = 0.5f;
    node->first      = newFirst ? std::move(newLeaf) : std::move(existingLeaf);
    node->second     = newFirst ? std::move(existingLeaf) : std::move(newLeaf);
}

void DockArea::PruneEmptyNodes(std::unique_ptr<DockNode>& nodePtr) {
    if (!nodePtr) return;
    if (nodePtr->IsLeaf()) return;

    PruneEmptyNodes(nodePtr->first);
    PruneEmptyNodes(nodePtr->second);

    bool firstEmpty  = nodePtr->first  && nodePtr->first->IsLeaf()  && nodePtr->first->panelNames.empty();
    bool secondEmpty = nodePtr->second && nodePtr->second->IsLeaf() && nodePtr->second->panelNames.empty();

    if (firstEmpty  || !nodePtr->first)  { auto t = std::move(nodePtr->second); nodePtr = std::move(t); }
    else if (secondEmpty || !nodePtr->second) { auto t = std::move(nodePtr->first);  nodePtr = std::move(t); }
}

DockNode* DockArea::FindLeafAt(Vector2 pos, DockNode* node) const {
    if (!node) node = root.get();
    if (!node || !CheckCollisionPointRec(pos, node->bounds)) return nullptr;
    if (node->IsLeaf()) return node;
    DockNode* r = FindLeafAt(pos, node->first.get());
    return r ? r : FindLeafAt(pos, node->second.get());
}

DockNode* DockArea::FindNodeContaining(const std::string& panelName, DockNode* node) const {
    if (!node) node = root.get();
    if (!node) return nullptr;
    if (node->IsLeaf()) {
        for (const auto& n : node->panelNames)
            if (n == panelName) return node;
        return nullptr;
    }
    DockNode* r = FindNodeContaining(panelName, node->first.get());
    return r ? r : FindNodeContaining(panelName, node->second.get());
}

bool DockArea::FloatingDropTarget(Vector2 mouse, const FloatingPanel* moving, DockNode*& node, DropZone& zone, bool& onTabBar) const {
    node = nullptr;
    zone = DropZone::None;
    onTabBar = false;
    if (!root || !maximizedPanelName.empty()) return false;
    if (!CheckCollisionPointRec(mouse, lastArea)) return false;
    for (const FloatingPanel& other : floating) {
        if (&other == moving || !other.panel || !other.panel->IsVisible()) continue;
        if (CheckCollisionPointRec(mouse, other.bounds)) return false;
    }
    DockNode* target = FindLeafAt(mouse);
    if (!target) return false;
    Rectangle tabBar = { target->bounds.x, target->bounds.y, target->bounds.width, DOCK_TAB_HEIGHT };
    if (CheckCollisionPointRec(mouse, tabBar)) {
        node = target;
        onTabBar = true;
        return true;
    }
    DropZone z = GetDropZone(target->bounds, mouse);
    if (z == DropZone::None || z == DropZone::Center) return false;
    node = target;
    zone = z;
    return true;
}

DropZone DockArea::GetDropZone(Rectangle area, Vector2 pos) const {
    Rectangle content = { area.x, area.y + DOCK_TAB_HEIGHT,
                          area.width, area.height - DOCK_TAB_HEIGHT };
    if (!CheckCollisionPointRec(pos, content)) return DropZone::None;
    float pct = DOCK_DROP_ZONE_PCT;
    if (pos.x < content.x + content.width  * pct)         return DropZone::Left;
    if (pos.x > content.x + content.width  * (1.0f - pct)) return DropZone::Right;
    if (pos.y < content.y + content.height * pct)         return DropZone::Top;
    if (pos.y > content.y + content.height * (1.0f - pct)) return DropZone::Bottom;
    return DropZone::Center;
}

void DockArea::DrawDropHighlight(DockNode* target, DropZone zone) const {
    Rectangle r = target->bounds;
    Rectangle c = { r.x, r.y + DOCK_TAB_HEIGHT, r.width, r.height - DOCK_TAB_HEIGHT };
    float hw = c.width * 0.5f, hh = c.height * 0.5f;

    Rectangle h = c;
    switch (zone) {
        case DropZone::Left:   h = { c.x,       c.y,      hw, c.height }; break;
        case DropZone::Right:  h = { c.x + hw,  c.y,      hw, c.height }; break;
        case DropZone::Top:    h = { c.x,        c.y,      c.width, hh  }; break;
        case DropZone::Bottom: h = { c.x,        c.y + hh, c.width, hh  }; break;
        case DropZone::Center: h = c; break;
        default: return;
    }
    DrawRectangleRec(h, UITheme::Get().dropZone);
    DrawRectangleLinesEx(h, 2, UITheme::Get().dropBorder);
}

// Visibility

void DockArea::SetPanelVisible(const std::string& name, bool visible) {
    Panel* p = GetPanel(name);
    if (!p) return;

    if (!visible) {
        p->SetVisible(false);
        DockNode* node = FindNodeContaining(name);
        if (node) { DetachFromNode(node, name); PruneEmptyNodes(root); }
        floating.erase(std::remove_if(floating.begin(), floating.end(),
            [&](const FloatingPanel& fp) { return fp.panel == p; }), floating.end());
        return;
    }

    p->SetVisible(true);
    if (FindNodeContaining(name)) return;
    for (auto& fp : floating) if (fp.panel == p) return;

    if (root && root->IsLeaf()) {
        root->panelNames.push_back(name);
        root->activeTab = (int)root->panelNames.size() - 1;
    } else {
        FloatingPanel fp;
        fp.panel  = p;
        fp.bounds = CascadedFloatingBounds(400.0f, 300.0f);
        floating.push_back(fp);
    }
}

Rectangle DockArea::CascadedFloatingBounds(float width, float height) const {
    const float step = 28.0f;
    const int maxSteps = 12;
    for (int k = 0; k < maxSteps; k++) {
        Rectangle candidate = { lastArea.x + 100.0f + step * k, lastArea.y + 100.0f + step * k, width, height };
        bool taken = false;
        for (const FloatingPanel& other : floating) {
            if (!other.panel || !other.panel->IsVisible()) continue;
            if (std::fabs(other.bounds.x - candidate.x) < step * 0.5f && std::fabs(other.bounds.y - candidate.y) < step * 0.5f) {
                taken = true;
                break;
            }
        }
        if (!taken) return candidate;
    }
    return { lastArea.x + 100.0f, lastArea.y + 100.0f, width, height };
}

void DockArea::OpenFloating(const std::string& name, Vector2 size) {
    Panel* p = GetPanel(name);
    if (!p) return;
    p->SetVisible(true);
    if (FindNodeContaining(name)) return;
    for (const FloatingPanel& fp : floating) if (fp.panel == p) return;

    Rectangle area = lastArea;
    if (area.width <= 0.0f || area.height <= 0.0f) area = { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
    FloatingPanel fp;
    fp.panel = p;
    fp.bounds = { area.x + (area.width - size.x) * 0.5f, area.y + (area.height - size.y) * 0.5f, size.x, size.y };
    floating.push_back(fp);
}

bool DockArea::IsPanelVisible(const std::string& name) const {
    Panel* p = GetPanel(name);
    return p && p->IsVisible();
}

// Layout serialization

static void SaveNode(const DockNode* node,
                     std::unordered_map<std::string, std::string>& out,
                     const std::string& prefix) {
    if (!node) return;
    out[prefix + ".type"] = std::to_string((int)node->type);
    if (node->IsLeaf()) {
        std::string tabs;
        for (size_t i = 0; i < node->panelNames.size(); i++) {
            if (i) tabs += ",";
            tabs += node->panelNames[i];
        }
        out[prefix + ".tabs"]      = tabs;
        out[prefix + ".activeTab"] = std::to_string(node->activeTab);
    } else {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.4f", node->splitRatio);
        out[prefix + ".splitRatio"] = buf;
        SaveNode(node->first.get(),  out, prefix + ".0");
        SaveNode(node->second.get(), out, prefix + ".1");
    }
}

static std::unique_ptr<DockNode> LoadNode(
    const std::unordered_map<std::string, std::string>& in,
    const std::string& prefix) {
    auto it = in.find(prefix + ".type");
    if (it == in.end()) return nullptr;

    auto node  = std::make_unique<DockNode>();
    node->type = (DockNode::Type)SafeParse::ToInt(it->second);

    if (node->IsLeaf()) {
        auto itTabs = in.find(prefix + ".tabs");
        if (itTabs != in.end() && !itTabs->second.empty()) {
            std::string s = itTabs->second;
            size_t pos = 0;
            while (pos < s.size()) {
                size_t comma = s.find(',', pos);
                if (comma == std::string::npos) comma = s.size();
                node->panelNames.push_back(s.substr(pos, comma - pos));
                pos = comma + 1;
            }
        }
        auto itTab = in.find(prefix + ".activeTab");
        if (itTab != in.end()) node->activeTab = SafeParse::ToInt(itTab->second);
    } else {
        auto itR = in.find(prefix + ".splitRatio");
        if (itR != in.end()) node->splitRatio = SafeParse::ToFloat(itR->second);
        node->first  = LoadNode(in, prefix + ".0");
        node->second = LoadNode(in, prefix + ".1");
    }
    return node;
}

void DockArea::SaveLayout(std::unordered_map<std::string, std::string>& out,
                           const std::string& prefix) const {
    SaveNode(root.get(), out, prefix);
}

void DockArea::LoadLayout(const std::unordered_map<std::string, std::string>& in,
                           const std::string& prefix) {
    ResetInteraction();
    floating.clear();
    auto loaded = LoadNode(in, prefix);
    if (loaded) root = std::move(loaded);
    for (Panel* panel : panels) {
        if (!FindNodeContaining(panel->GetName())) panel->SetVisible(false);
    }
}

void DockArea::SaveLayoutTree(const DockNode* node,
                               std::unordered_map<std::string, std::string>& out,
                               const std::string& prefix) {
    SaveNode(node, out, prefix);
}

std::unique_ptr<DockNode> DockArea::LoadLayoutTree(
    const std::unordered_map<std::string, std::string>& in,
    const std::string& prefix) {
    return LoadNode(in, prefix);
}
