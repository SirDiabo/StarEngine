#pragma once

#include <string>
#include <utility>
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
std::vector<std::pair<std::string, std::string>> Renames(const StarMap& before, const StarMap& after);
const std::vector<ComponentDecl>& Components();
const std::vector<LevelActor>& Actors();
const LevelActor* Find(const std::string& name);
Actor* ResolveActor(const std::string& name);
Component* ResolveComponent(const std::string& idOrName);
std::string KeyFor(const Component& component);

}
