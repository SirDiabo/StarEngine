#include "Players.h"

#include <vector>

#include "Actor.h"
#include "ActorClassCache.h"
#include "Core/Project.h"
#include "EngineClasses.h"
#include "Core/ObjectRefRegistry.h"
#include "StarMap.h"
#include "World.h"
#include "WorldSpawner.h"

namespace Players {

namespace {

Actor* FindPlayer(int id) {
    for (const auto& actor : World::Get().GetActors()) {
        if (actor->GetPlayerInfo() && actor->GetPlayerInfo()->id == id) return actor.get();
    }
    return nullptr;
}

void Fire(const char* eventName, Actor* player) {
    Actor* mode = World::Get().GetEngineActor(EngineClasses::ModeActor);
    if (!mode || !mode->GetBehavior()) return;
    mode->GetBehavior()->OnCustomEvent(mode, eventName, { { "Player", ObjectRefRegistry::Encode(player->GetObjectKind(), player->GetObjectId()) } });
}

}

Actor* Join(const PlayerInfo& info) {
    if (FindPlayer(info.id)) return FindPlayer(info.id);
    Actor* mode = World::Get().GetEngineActor(EngineClasses::ModeActor);
    if (!mode) return nullptr;

    std::string classPath = mode->GetPlayerClass();
    if (classPath.empty()) classPath = Project::Get().GetSettings().playerActorClass;
    ActorClassCache& classes = ActorClassCache::Get();
    if (!EngineClasses::IsProjectClassRef(classPath) || !classes.GetOrLoad(classPath)
        || classes.EngineBaseOf(classPath) != EngineClasses::PlayerActor) classPath.clear();

    ActorInstance instance;
    instance.className = EngineClasses::Actor;
    instance.classAssetPath = classPath;
    instance.actorKind = EngineClasses::PlayerActor;
    instance.name = info.name;
    Actor* player = WorldSpawner::SpawnActorFromInstance(instance, [&info](Actor& actor) {
        actor.SetEngineRole(EngineClasses::PlayerActor);
        actor.SetPlayerInfo(info);
    });
    Fire("PlayerJoin", player);
    return player;
}

void Leave(int id) {
    Actor* player = FindPlayer(id);
    if (!player) return;
    Fire("PlayerLeave", player);
    World::Get().DestroyActor(player);
}

}
