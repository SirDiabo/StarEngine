#pragma once
#include "Core/ClassSignature.h"
#include <istream>
#include <ostream>
#include <string>
#include <vector>

class WidgetElement;
class Widget;
class IBehaviorContent;
struct SpawnVariable;
struct ExposedVariable;

struct WidgetAssetData {
    std::string assetName;
    std::string parentClass = "Widget";
    float uiScale = 1.0f;
    bool forceNativeResolution = false;
    std::string programmingInterface;
    WidgetElement* rootElement = nullptr;
    IBehaviorContent* behaviorContent = nullptr;
};

namespace WidgetAsset {
    bool SaveWidgetAsset(const std::string& path, const WidgetAssetData& data);
    bool LoadWidgetAsset(const std::string& path, WidgetAssetData& outData);
    bool WriteWidgetAsset(std::ostream& out, const WidgetAssetData& data, bool includeBehavior = true);
    bool ReadWidgetAsset(std::istream& in, WidgetAssetData& outData, bool loadBehavior = true);
    std::string SerializeWidgetAsset(const WidgetAssetData& data, bool includeBehavior = true);
    bool DeserializeWidgetAsset(const std::string& text, WidgetAssetData& outData, bool loadBehavior = true);
    Widget* InstantiateWidget(const std::string& path, bool withBehavior = true);
    void AttachWidgetBehavior(Widget* widget, const std::string& path, const std::vector<SpawnVariable>* variables = nullptr);
    std::vector<ExposedVariable> GetExposedVariables(const std::string& path);
    ClassSignature GetSignature(const std::string& path);
}
