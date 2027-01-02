#include "NodeTooltip.h"
#include <algorithm>
#include <vector>

void NodeTooltip::Draw(Rectangle area, Vector2 mouse) {
    if (hovered != shown) {
        shown = hovered;
        since = GetTime();
    }
    if (shown.empty() || message.empty() || GetTime() - since < 1.0) return;

    constexpr int kSize = 14;
    constexpr float kMaxWidth = 340.0f;
    std::vector<std::string> lines(1);
    size_t start = 0;
    while (start < message.size()) {
        size_t end = message.find(' ', start);
        if (end == std::string::npos) end = message.size();
        const std::string word = message.substr(start, end - start);
        const std::string joined = lines.back().empty() ? word : lines.back() + " " + word;
        if (!lines.back().empty() && MeasureText(joined.c_str(), kSize) > kMaxWidth) lines.push_back(word);
        else lines.back() = joined;
        start = end + 1;
    }

    float width = 0.0f;
    for (const std::string& line : lines) width = std::max(width, (float)MeasureText(line.c_str(), kSize));
    width += 16.0f;
    const float height = lines.size() * (kSize + 4.0f) + 12.0f;
    const float x = std::max(area.x + 4.0f, std::min(mouse.x + 12.0f, area.x + area.width - width - 4.0f));
    float y = mouse.y + 20.0f;
    if (y + height > area.y + area.height) y = mouse.y - height - 8.0f;
    DrawRectangle((int)x, (int)y, (int)width, (int)height, { 32, 34, 40, 245 });
    DrawRectangleLinesEx({ x, y, width, height }, 1.0f, { 90, 96, 110, 255 });
    for (size_t i = 0; i < lines.size(); i++) {
        DrawText(lines[i].c_str(), (int)(x + 8.0f), (int)(y + 8.0f + i * (kSize + 4.0f)), kSize, { 224, 228, 236, 255 });
    }
}
