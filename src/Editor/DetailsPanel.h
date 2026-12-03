#pragma once
#include "Core/Panel.h"
#include "AssetPickerPopup.h"
#include "ColorPickerPopup.h"
#include "PropertyPanel.h"
#include "SearchableListPopup.h"
#include <functional>
#include <string>
#include <vector>

class Widget;

class DetailsPanel : public Panel {
public:
    void Initialize() override;
    void Render() override;
    float CacheRefreshInterval() const override { return 0.1f; }
    ~DetailsPanel() override;

    std::function<std::vector<PropertyRow>()> buildRows;
    std::function<void(const std::string& rowId, const std::string& pickedPath)> onAssetPicked;
    std::function<void()> onRenderExtras;
    std::function<void(const std::string& componentType)> onComponentTypePicked;

    void OpenAddComponentMenu();

private:
    Widget* chrome = nullptr;
    PropertyPanel* panelElement = nullptr;

    AssetPickerPopup assetPicker;
    SearchableListPopup addComponentMenu;
    std::string pendingAssetRowId;

    ColorPickerPopup colorPicker;
    std::string pendingColorRowId;
    Color colorBeforeEdit{ 255, 255, 255, 255 };
    Color lastAppliedColor{ 255, 255, 255, 255 };
};
