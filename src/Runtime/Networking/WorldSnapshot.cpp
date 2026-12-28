#include "WorldSnapshot.h"
#include "ReplicationManager.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorBehavior.h"
#include "Runtime/RuntimeSpawn.h"
#include "Runtime/World.h"
#include <unordered_set>

namespace WorldSnapshots {

void Build(WorldSnapshot& out) {
    out = WorldSnapshot();
    World& world = World::Get();
    out.destroyedLevelActors = world.GetDestroyedLevelNetIds();

    uint32_t currentNetId = 0;
    ReplicatedVariableVisitor visitor = [&](const std::string& name, const std::string& value, ReplicationMode mode) {
        if (mode == ReplicationMode::Local) return;
        ReplicatedPropertyUpdate update;
        update.netId = currentNetId;
        update.variableName = name;
        update.value = value;
        out.values.push_back(std::move(update));
    };

    for (const auto& actorPtr : world.GetActors()) {
        Actor* actor = actorPtr.get();
        if (actor->GetNetId() == 0 || world.IsPendingDestroy(actor)) continue;
        if (actor->IsRuntimeSpawned()) out.spawns.push_back(RuntimeSpawn::MakeSpawnMessage(actor));
        else if (!actor->GetPlayerInfo()) out.levelActorCount++;

        ActorBehavior* behavior = actor->GetBehavior();
        if (!behavior) continue;
        currentNetId = actor->GetNetId();
        behavior->VisitReplicatedVariables(visitor);
    }
}

bool Apply(const WorldSnapshot& snapshot, std::string& error) {
    World& world = World::Get();
    uint32_t localLevelActors = 0;
    for (const auto& actorPtr : world.GetActors()) {
        Actor* actor = actorPtr.get();
        if (actor->GetNetId() != 0 && !actor->IsRuntimeSpawned() && !actor->GetPlayerInfo() && !world.IsPendingDestroy(actor)) localLevelActors++;
    }
    const uint64_t expected = (uint64_t)snapshot.levelActorCount + snapshot.destroyedLevelActors.size();
    if (localLevelActors != expected) {
        error = "the map content differs from the host's";
        return false;
    }

    std::unordered_set<uint32_t> seen;
    for (uint32_t netId : snapshot.destroyedLevelActors) {
        Actor* actor = Actor::FindByNetId(netId);
        if (!seen.insert(netId).second || !actor || actor->IsRuntimeSpawned()) {
            error = "the map content differs from the host's";
            return false;
        }
    }
    for (uint32_t netId : snapshot.destroyedLevelActors) world.DestroyActor(Actor::FindByNetId(netId));

    for (const ReplicatedActorSpawn& spawn : snapshot.spawns) {
        if (Actor::FindByNetId(spawn.netId)) continue;
        RuntimeSpawn::SpawnFromReplication(spawn);
    }
    for (const ReplicatedPropertyUpdate& value : snapshot.values) ReplicationManager::ApplyValue(value, false);
    return true;
}

}
