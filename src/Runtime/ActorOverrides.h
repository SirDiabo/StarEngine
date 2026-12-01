#pragma once
#include "ComponentDecl.h"
#include "StarMap.h"
#include <string>
#include <vector>

namespace ActorOverrides {

ComponentDecl Resolve(const ComponentDecl& base, const ActorInstance& inst);

bool HasField(const ActorInstance& inst, const std::string& componentName, const std::string& key);
bool HasArray(const ActorInstance& inst, const std::string& componentName, const std::string& key);

void SetField(ActorInstance& inst, const std::string& componentName, const std::string& key,
              const std::string& value, const std::string& baseValue);
void SetArray(ActorInstance& inst, const std::string& componentName, const std::string& key,
              const std::vector<std::string>& values, const std::vector<std::string>& baseValues);

void ClearField(ActorInstance& inst, const std::string& componentName, const std::string& key);
void ClearArray(ActorInstance& inst, const std::string& componentName, const std::string& key);
void ClearComponent(ActorInstance& inst, const std::string& componentName);

}
