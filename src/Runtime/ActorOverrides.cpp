#include "ActorOverrides.h"
#include "Core/SafeParse.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ActorOverrides {

namespace {

bool Matches(const ComponentOverride& ovr, const ComponentDecl& base) {
    if (!ovr.componentId.empty()) return ovr.componentId == base.id;
    return !ovr.componentName.empty() && ovr.componentName == base.name;
}

const ComponentOverride* FindOverride(const ActorInstance& inst, const ComponentDecl& base) {
    for (const ComponentOverride& ovr : inst.overrides) {
        if (Matches(ovr, base)) return &ovr;
    }
    return nullptr;
}

ComponentOverride& EnsureOverride(ActorInstance& inst, const ComponentDecl& base) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (!Matches(ovr, base)) continue;
        ovr.componentId = base.id;
        ovr.componentName = base.name;
        return ovr;
    }
    inst.overrides.emplace_back();
    inst.overrides.back().componentId = base.id;
    inst.overrides.back().componentName = base.name;
    return inst.overrides.back();
}

void PruneEmpty(ActorInstance& inst) {
    inst.overrides.erase(std::remove_if(inst.overrides.begin(), inst.overrides.end(),
        [](const ComponentOverride& ovr) { return ovr.fields.empty() && ovr.arrayFields.empty(); }), inst.overrides.end());
}

std::string FormatVec3(float x, float y, float z) {
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%.9g,%.9g,%.9g", x, y, z);
    return buffer;
}

bool ParseVec3(const std::string& text, float& x, float& y, float& z) {
    size_t first = text.find(',');
    size_t second = first == std::string::npos ? std::string::npos : text.find(',', first + 1);
    if (second == std::string::npos) return false;
    x = SafeParse::ToFloat(text.substr(0, first));
    y = SafeParse::ToFloat(text.substr(first + 1, second - first - 1));
    z = SafeParse::ToFloat(text.substr(second + 1));
    return true;
}

void BaseTransform(const ComponentDecl& base, const std::string& key, float& x, float& y, float& z) {
    if (key == kPositionKey) { x = base.posX; y = base.posY; z = base.posZ; }
    else if (key == kRotationKey) { x = base.rotX; y = base.rotY; z = base.rotZ; }
    else { x = base.scaleX; y = base.scaleY; z = base.scaleZ; }
}

void ApplyTransform(ComponentDecl& out, const std::string& key, const std::string& value) {
    float x = 0, y = 0, z = 0;
    if (!ParseVec3(value, x, y, z)) return;
    if (key == kPositionKey) { out.posX = x; out.posY = y; out.posZ = z; }
    else if (key == kRotationKey) { out.rotX = x; out.rotY = y; out.rotZ = z; }
    else if (key == kScaleKey) { out.scaleX = x; out.scaleY = y; out.scaleZ = z; }
}

bool IsTransformKey(const std::string& key) {
    return key == kPositionKey || key == kRotationKey || key == kScaleKey;
}

}

ComponentDecl Resolve(const ComponentDecl& base, const ActorInstance& inst) {
    ComponentDecl out = base;
    const ComponentOverride* ovr = FindOverride(inst, base);
    if (!ovr) return out;
    for (const auto& kv : ovr->fields) {
        if (IsTransformKey(kv.first)) ApplyTransform(out, kv.first, kv.second);
        else out.fields[kv.first] = kv.second;
    }
    for (const auto& kv : ovr->arrayFields) out.arrayFields[kv.first] = kv.second;
    return out;
}

std::vector<ComponentDecl> ResolveAll(const std::vector<ComponentDecl>& components, const ActorInstance& inst) {
    std::vector<ComponentDecl> out;
    out.reserve(components.size());
    for (const ComponentDecl& comp : components) out.push_back(Resolve(comp, inst));
    return out;
}

bool HasAny(const ActorInstance& inst, const ComponentDecl& base) {
    return FindOverride(inst, base) != nullptr;
}

bool HasField(const ActorInstance& inst, const ComponentDecl& base, const std::string& key) {
    const ComponentOverride* ovr = FindOverride(inst, base);
    return ovr && ovr->fields.count(key) > 0;
}

bool HasArray(const ActorInstance& inst, const ComponentDecl& base, const std::string& key) {
    const ComponentOverride* ovr = FindOverride(inst, base);
    return ovr && ovr->arrayFields.count(key) > 0;
}

bool HasTransform(const ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey) {
    return HasField(inst, base, transformKey);
}

void SetField(ActorInstance& inst, const ComponentDecl& base, const std::string& key,
              const std::string& value, const std::string& baseValue) {
    if (value == baseValue) {
        ClearField(inst, base, key);
        return;
    }
    EnsureOverride(inst, base).fields[key] = value;
}

void SetArray(ActorInstance& inst, const ComponentDecl& base, const std::string& key,
              const std::vector<std::string>& values, const std::vector<std::string>& baseValues) {
    if (values == baseValues) {
        ClearArray(inst, base, key);
        return;
    }
    EnsureOverride(inst, base).arrayFields[key] = values;
}

void SetTransform(ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey, float x, float y, float z) {
    float bx = 0, by = 0, bz = 0;
    BaseTransform(base, transformKey, bx, by, bz);
    if (x == bx && y == by && z == bz) {
        ClearTransform(inst, base, transformKey);
        return;
    }
    EnsureOverride(inst, base).fields[transformKey] = FormatVec3(x, y, z);
}

void ClearField(ActorInstance& inst, const ComponentDecl& base, const std::string& key) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (Matches(ovr, base)) ovr.fields.erase(key);
    }
    PruneEmpty(inst);
}

void ClearArray(ActorInstance& inst, const ComponentDecl& base, const std::string& key) {
    for (ComponentOverride& ovr : inst.overrides) {
        if (Matches(ovr, base)) ovr.arrayFields.erase(key);
    }
    PruneEmpty(inst);
}

void ClearTransform(ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey) {
    ClearField(inst, base, transformKey);
}

const VariableOverride* FindVariable(const ActorInstance& inst, const std::string& name) {
    for (const VariableOverride& var : inst.variableOverrides) {
        if (var.name == name) return &var;
    }
    return nullptr;
}

void SetVariable(ActorInstance& inst, const std::string& name, const std::string& value, const std::string& defaultValue) {
    if (value == defaultValue) {
        ClearVariable(inst, name);
        return;
    }
    for (VariableOverride& var : inst.variableOverrides) {
        if (var.name != name) continue;
        var.isArray = false;
        var.value = value;
        var.arrayValues.clear();
        return;
    }
    VariableOverride added;
    added.name = name;
    added.value = value;
    inst.variableOverrides.push_back(added);
}

void SetVariableArray(ActorInstance& inst, const std::string& name, const std::vector<std::string>& values,
                      const std::vector<std::string>& defaults) {
    if (values == defaults) {
        ClearVariable(inst, name);
        return;
    }
    for (VariableOverride& var : inst.variableOverrides) {
        if (var.name != name) continue;
        var.isArray = true;
        var.value.clear();
        var.arrayValues = values;
        return;
    }
    VariableOverride added;
    added.name = name;
    added.isArray = true;
    added.arrayValues = values;
    inst.variableOverrides.push_back(added);
}

void ClearVariable(ActorInstance& inst, const std::string& name) {
    inst.variableOverrides.erase(std::remove_if(inst.variableOverrides.begin(), inst.variableOverrides.end(),
        [&](const VariableOverride& var) { return var.name == name; }), inst.variableOverrides.end());
}

void ClearComponent(ActorInstance& inst, const ComponentDecl& base) {
    inst.overrides.erase(std::remove_if(inst.overrides.begin(), inst.overrides.end(),
        [&](const ComponentOverride& ovr) { return Matches(ovr, base); }), inst.overrides.end());
}

}
