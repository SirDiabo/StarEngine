#pragma once

#include <string>
#include <vector>

#include "ComponentDecl.h"

class Actor;
class Component;
class StarMap;

namespace LevelReferences {

struct LevelActor {
    std::string name;
    std::string persistentId;
    std::string classPath;
};

void Build(const StarMap& map);
const std::vector<ComponentDecl>& Components();
const std::vector<LevelActor>& Actors();
const LevelActor* Find(const std::string& name);
Actor* ResolveActor(const std::string& name);
Component* ResolveComponent(const std::string& idOrName);
std::string KeyFor(const Component& component);

}
