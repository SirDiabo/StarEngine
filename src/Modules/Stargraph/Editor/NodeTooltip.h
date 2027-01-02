#pragma once
#include "raylib.h"
#include <string>

class NodeTooltip {
public:
    void Begin() { hovered.clear(); }
    void Hover(const std::string& nodeId, const std::string& text) {
        hovered = nodeId;
        message = text;
    }
    void Draw(Rectangle area, Vector2 mouse);

private:
    std::string hovered;
    std::string shown;
    std::string message;
    double since = 0.0;
};
