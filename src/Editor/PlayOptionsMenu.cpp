#include "PlayOptionsMenu.h"
#include <algorithm>
#include "PropertyPanel.h"
#include "PropertyRowBuilders.h"
#include "UITheme.h"
#include "Core/Widgets/WidgetOverlay.h"
#include "Core/Widgets/VerticalBoxElement.h"

using PropertyRows::EnumRow;
using PropertyRows::HeaderRow;
using PropertyRows::SliderRow;

static const char* const AutomaticDevice = "Automatic";

PlayOptionsMenu::PlayOptionsMenu() = default;
PlayOptionsMenu::~PlayOptionsMenu() { Close(); }

void PlayOptionsMenu::Reload() {
    const std::string path = PlayOptions::FilePath();
    if (path == loadedPath) return;
    loadedPath = path;
    options = PlayOptions();
    options.Load(path);
}

const PlayOptions& PlayOptionsMenu::Options() {
    Reload();
    return options;
}

void PlayOptionsMenu::Open(Vector2 anchor) {
    Reload();
    panel = std::make_unique<PropertyPanel>();
    panel->labelWidth = 70.0f;
    const UIPalette& theme = UITheme::Get();
    panel->labelColor = theme.textSecondary;
    panel->headerColor = theme.sectionHeader;
    panel->fieldBg = theme.fieldBg;
    panel->fieldBorder = theme.fieldBorder;
    panel->fieldEditingBorder = theme.accent;
    panel->fieldTextColor = theme.textPrimary;
    panel->buttonBg = theme.buttonBg;
    panel->buttonHover = theme.buttonHover;
    if (BoxElement* box = dynamic_cast<BoxElement*>(panel->GetRootElement())) box->backgroundColor = theme.panelBg;
    Rebuild();
    const float height = (3.0f + Players::MaxLocal) * (panel->rowHeight + 2.0f) + 8.0f;
    WidgetOverlay::Open(panel->GetRootElement(), anchor, { 260.0f, height }, [this]() { panel.reset(); });
}

void PlayOptionsMenu::Close() {
    if (IsOpen()) WidgetOverlay::Close();
}

bool PlayOptionsMenu::IsOpen() const { return panel != nullptr; }

void PlayOptionsMenu::Update() {
    if (!dirty || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) return;
    dirty = false;
    options.Save(loadedPath);
    if (panel) Rebuild();
}

void PlayOptionsMenu::Rebuild() {
    std::vector<PropertyRow> rows;
    rows.push_back(HeaderRow("local", "Local players"));
    rows.push_back(SliderRow("count", "Players", (float)options.localPlayers, 1.0f, (float)Players::MaxLocal, true, false,
        [this](float value) {
            const int count = std::clamp((int)value, 1, Players::MaxLocal);
            if (count == options.localPlayers) return;
            options.localPlayers = count;
            options.Normalize();
            dirty = true;
        }));
    for (int slot = 0; slot < options.localPlayers; slot++) {
        std::vector<std::string> choices = options.DeviceChoices(slot);
        for (std::string& choice : choices) if (choice.empty()) choice = AutomaticDevice;
        const std::string current = options.devices[slot].empty() ? AutomaticDevice : options.devices[slot];
        rows.push_back(EnumRow("device" + std::to_string(slot), "Player " + std::to_string(slot + 1), current, choices,
            [this, slot](const std::string& device) {
                options.devices[slot] = device == AutomaticDevice ? std::string() : device;
                dirty = true;
            }));
    }
    panel->SetProperties(std::move(rows));
}
