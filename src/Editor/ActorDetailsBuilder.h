#pragma once
#include "PropertyPanel.h"
#include "Runtime/StarMap.h"
#include <functional>
#include <vector>

std::vector<PropertyRow> BuildActorPropertyRows(
    ActorInstance& inst,
    const std::function<ActorInstance*()>& currentInstance,
    const std::function<void()>& onEdited,
    const std::function<void(const std::string& path, const std::string& ext)>& onOpenAsset,
    const std::string& selectedComponentId,
    const std::function<void(const std::string& componentId)>& onSelectComponent,
    const std::function<void()>& onAddComponent,
    const std::function<void(const std::string& componentId)>& onRemoveComponent);

bool ApplyDetailsAssetPick(ActorInstance& inst, const std::string& rowId, const std::string& pickedPath);
