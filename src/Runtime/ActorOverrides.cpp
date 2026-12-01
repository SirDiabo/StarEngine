#include "ActorOverrides.h"
#include <algorithm>

namespace ActorOverrides {

namespace {

const ComponentOverride* FindOverride(const ActorInstance& inst, const std::string& componentName) {
    for (const ComponentOverride& ovr : inst.overrides) {
        if (ovr.componentName == componentName) return &ovr;
    }
    return nullptr;
}

ComponentOverride& EnsureOverride(ActorInstance& inst, const std::string& componentName) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (ovr.componentName == componentName) return ovr;
    }
    inst.overrides.emplace_back();
    inst.overrides.back().componentName = componentName;
    return inst.overrides.back();
}

void PruneEmpty(ActorInstance& inst) {
    inst.overrides.erase(std::remove_if(inst.overrides.begin(), inst.overrides.end(),
        [](const ComponentOverride& ovr) { return ovr.fields.empty() && ovr.arrayFields.empty(); }), inst.overrides.end());
}

}

ComponentDecl Resolve(const ComponentDecl& base, const ActorInstance& inst) {
    ComponentDecl out = base;
    const ComponentOverride* ovr = FindOverride(inst, base.name);
    if (!ovr) return out;
    for (const auto& kv : ovr->fields) out.fields[kv.first] = kv.second;
    for (const auto& kv : ovr->arrayFields) out.arrayFields[kv.first] = kv.second;
    return out;
}

bool HasField(const ActorInstance& inst, const std::string& componentName, const std::string& key) {
    const ComponentOverride* ovr = FindOverride(inst, componentName);
    return ovr && ovr->fields.count(key) > 0;
}

bool HasArray(const ActorInstance& inst, const std::string& componentName, const std::string& key) {
    const ComponentOverride* ovr = FindOverride(inst, componentName);
    return ovr && ovr->arrayFields.count(key) > 0;
}

void SetField(ActorInstance& inst, const std::string& componentName, const std::string& key,
              const std::string& value, const std::string& baseValue) {
    if (value == baseValue) {
        ClearField(inst, componentName, key);
        return;
    }
    EnsureOverride(inst, componentName).fields[key] = value;
}

void SetArray(ActorInstance& inst, const std::string& componentName, const std::string& key,
              const std::vector<std::string>& values, const std::vector<std::string>& baseValues) {
    if (values == baseValues) {
        ClearArray(inst, componentName, key);
        return;
    }
    EnsureOverride(inst, componentName).arrayFields[key] = values;
}

void ClearField(ActorInstance& inst, const std::string& componentName, const std::string& key) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (ovr.componentName == componentName) ovr.fields.erase(key);
    }
    PruneEmpty(inst);
}

void ClearArray(ActorInstance& inst, const std::string& componentName, const std::string& key) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (ovr.componentName == componentName) ovr.arrayFields.erase(key);
    }
    PruneEmpty(inst);
}

void ClearComponent(ActorInstance& inst, const std::string& componentName) {
    inst.overrides.erase(std::remove_if(inst.overrides.begin(), inst.overrides.end(),
        [&](const ComponentOverride& ovr) { return ovr.componentName == componentName; }), inst.overrides.end());
}

}
