#pragma once
#include "StarMap.h"

class Actor;
class Component;

namespace WorldSpawner {
    Component* BuildComponentFromDecl(const ComponentDecl& decl);
    Actor* SpawnActorFromInstance(const ActorInstance& inst);
    void SpawnMapActors(const StarMap& map);
}
