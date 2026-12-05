#include "SaveActorDialog.h"
#include "PropertyPanel.h"
#include "PropertyRowBuilders.h"
#include "UITheme.h"
#include "Core/AssetSavePath.h"
#include "Core/Widgets/Widget.h"
#include "Core/Widgets/WidgetInput.h"
#include "raylib.h"
#include <algorithm>

SaveActorDialog& SaveActorDialog::Get() {
    static SaveActorDialog instance;
    return instance;
}

void SaveActorDialog::Open(const std::string& dialogTitle, const std::string& defaultName, const std::string& defaultFolder,
                           const std::vector<std::string>& availableInterfaces, ConfirmCallback confirmCallback,
                           const std::string& assetExtension) {
    if (active) return;
    title = dialogTitle;
    extension = assetExtension;
    values.name = defaultName;
    values.folder = AssetSavePath::NormalizeFolder(defaultFolder);
    values.interfaceName = availableInterfaces.empty() ? std::string() : availableInterfaces.front();
    interfaces = availableInterfaces;
    error.clear();
    onConfirm = std::move(confirmCallback);
    active = true;
    window.ResetPosition();
}

void SaveActorDialog::Finish(bool confirmed) {
    if (confirmed) {
        error = AssetSavePath::Validate(values.name, values.folder);
        if (error.empty() && onConfirm) {
            std::string callbackError;
            if (!onConfirm(values, callbackError)) error = callbackError.empty() ? std::string("Could not save the actor.") : callbackError;
        }
        if (!error.empty()) return;
    }
    WidgetInput::PopModal(this, WidgetInput::kEditorDevice);
    WidgetInput::SetInputScope(nullptr);
    active = false;
    onConfirm = nullptr;
}

std::vector<PropertyRow> SaveActorDialog::BuildRows() {
    using namespace PropertyRows;
    std::vector<PropertyRow> rows;
    rows.push_back(StringRow("name", "Name", values.name, [this](const std::string& v) { values.name = v; error.clear(); }));
    rows.push_back(StringRow("folder", "Folder", values.folder, [this](const std::string& v) {
        values.folder = AssetSavePath::NormalizeFolder(v);
        error.clear();
    }, "Content folder"));
    if (interfaces.size() > 1) {
        rows.push_back(EnumRow("interface", "Interface", values.interfaceName, interfaces, [this](const std::string& v) { values.interfaceName = v; }));
    } else if (interfaces.size() == 1) {
        rows.push_back(ReadOnlyRow("interface", "Interface", values.interfaceName));
    }
    rows.push_back(ReadOnlyRow("path", "Saves To", AssetSavePath::RelativeTarget(values.name, values.folder, extension)));
    if (!error.empty()) rows.push_back(ReadOnlyRow("error", "Error", error));

    PropertyRow buttons;
    buttons.id = "buttons";
    buttons.kind = PropertyRowKind::Cells;
    PropertyCell cancel;
    cancel.kind = PropertyCellKind::Button;
    cancel.text = "Cancel";
    cancel.onPressed = [this](Rectangle) { Finish(false); };
    PropertyCell save;
    save.kind = PropertyCellKind::Button;
    save.text = "Save";
    save.onPressed = [this](Rectangle) { Finish(true); };
    buttons.cells = { cancel, save };
    rows.push_back(buttons);
    return rows;
}

void SaveActorDialog::EnsureChrome() {
    if (chrome) return;
    chrome = new Widget();
    panel = new PropertyPanel();
    chrome->SetRoot(panel->GetRootElement());
}

void SaveActorDialog::Render() {
    if (!active) return;
    EnsureChrome();

    const UIPalette& theme = UITheme::Get();
    panel->labelColor = theme.textSecondary;
    panel->headerColor = theme.sectionHeader;
    panel->readOnlyColor = { 110, 110, 118, 255 };
    panel->fieldBg = theme.fieldBg;
    panel->fieldBorder = theme.fieldBorder;
    panel->fieldEditingBorder = theme.accent;
    panel->buttonBg = theme.buttonBg;
    panel->buttonHover = theme.buttonHover;
    panel->checkBoxColor = theme.fieldBg;
    panel->checkBoxHoveredColor = theme.surfaceHover;
    panel->checkBoxBorderColor = theme.fieldBorder;
    panel->fieldTextColor = theme.textPrimary;
    panel->buttonTextColor = theme.buttonText;
    panel->checkBoxCheckColor = theme.accent;

    std::vector<PropertyRow> rows = BuildRows();
    panel->SetProperties(rows);

    const float boxWidth = 420.0f;
    float bodyHeight = (float)rows.size() * panel->rowHeight + 40.0f;
    bodyHeight = std::min(bodyHeight, (float)GetScreenHeight() - 40.0f - PopupWindow::kHeaderHeight);

    PopupWindow::Frame frame = window.Draw(title, { boxWidth, bodyHeight }, PopupWindow::Options());
    Rectangle body = { frame.content.x + 6.0f, frame.content.y + 6.0f, boxWidth - 12.0f, bodyHeight - 6.0f };

    WidgetInput::PushModal(this, WidgetInput::kEditorDevice);
    WidgetInput::SetInputScope(this);
    float dt = GetFrameTime();
    chrome->Tick(dt, body, 1.0f);
    WidgetInput::ProcessInput(chrome, WidgetInput::kEditorDevice, dt, GetMousePosition(), 1.0f);
    chrome->Draw(body, 1.0f);
    WidgetInput::SetInputScope(nullptr);

    if (active && frame.closeRequested) Finish(false);
}
