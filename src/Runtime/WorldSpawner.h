#pragma once
#include <cstdint>
#include "StarMap.h"
#include <functional>

class Actor;
class Component;

namespace WorldSpawner {
    Component* BuildComponentFromDecl(const ComponentDecl& decl);
    Actor* SpawnActorFromInstance(const ActorInstance& inst, const std::function<void(Actor&)>& configure = {});
    void SpawnMapActors(const StarMap& map, bool authority = true);
    bool SpawnDeferred(const std::string& persistentId, uint32_t netId);
    void SpawnAllDeferred();
}
