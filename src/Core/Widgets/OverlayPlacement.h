#pragma once
#include "raylib.h"

namespace OverlayPlacement {

inline Rectangle FitToBounds(Rectangle rect, Rectangle bounds) {
    if (rect.width > bounds.width) rect.width = bounds.width;
    if (rect.height > bounds.height) rect.height = bounds.height;
    if (rect.x + rect.width > bounds.x + bounds.width) rect.x = bounds.x + bounds.width - rect.width;
    if (rect.y + rect.height > bounds.y + bounds.height) rect.y = bounds.y + bounds.height - rect.height;
    if (rect.x < bounds.x) rect.x = bounds.x;
    if (rect.y < bounds.y) rect.y = bounds.y;
    return rect;
}

}
