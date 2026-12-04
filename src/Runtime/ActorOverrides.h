#pragma once
#include "ComponentDecl.h"
#include "StarMap.h"
#include <string>
#include <vector>

namespace ActorOverrides {

constexpr const char* kPositionKey = "@Position";
constexpr const char* kRotationKey = "@Rotation";
constexpr const char* kScaleKey = "@Scale";

ComponentDecl Resolve(const ComponentDecl& base, const ActorInstance& inst);
std::vector<ComponentDecl> ResolveAll(const std::vector<ComponentDecl>& components, const ActorInstance& inst);

bool HasAny(const ActorInstance& inst, const ComponentDecl& base);
bool HasField(const ActorInstance& inst, const ComponentDecl& base, const std::string& key);
bool HasArray(const ActorInstance& inst, const ComponentDecl& base, const std::string& key);
bool HasTransform(const ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey);

void SetField(ActorInstance& inst, const ComponentDecl& base, const std::string& key,
              const std::string& value, const std::string& baseValue);
void SetArray(ActorInstance& inst, const ComponentDecl& base, const std::string& key,
              const std::vector<std::string>& values, const std::vector<std::string>& baseValues);
void SetTransform(ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey, float x, float y, float z);

void ClearField(ActorInstance& inst, const ComponentDecl& base, const std::string& key);
void ClearArray(ActorInstance& inst, const ComponentDecl& base, const std::string& key);
void ClearTransform(ActorInstance& inst, const ComponentDecl& base, const std::string& transformKey);
void ClearComponent(ActorInstance& inst, const ComponentDecl& base);

const VariableOverride* FindVariable(const ActorInstance& inst, const std::string& name);
void SetVariable(ActorInstance& inst, const std::string& name, const std::string& value, const std::string& defaultValue);
void SetVariableArray(ActorInstance& inst, const std::string& name, const std::vector<std::string>& values,
                      const std::vector<std::string>& defaults);
void ClearVariable(ActorInstance& inst, const std::string& name);

}
