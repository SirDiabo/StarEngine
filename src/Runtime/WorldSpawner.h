#pragma once
#include "StarMap.h"
#include <functional>

class Actor;
class Component;

namespace WorldSpawner {
    Component* BuildComponentFromDecl(const ComponentDecl& decl);
    Actor* SpawnActorFromInstance(const ActorInstance& inst, const std::function<void(Actor&)>& configure = {});
    void SpawnMapActors(const StarMap& map);
}
