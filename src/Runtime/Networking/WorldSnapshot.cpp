#include "WorldSnapshot.h"
#include "Runtime/WorldSpawner.h"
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
        else if (!actor->IsEngineObject()) out.levelActors.push_back({ actor->GetNetId(), actor->GetPersistentId() });

        ActorBehavior* behavior = actor->GetBehavior();
        if (!behavior) continue;
        currentNetId = actor->GetNetId();
        behavior->VisitReplicatedVariables(visitor);
    }
}

bool Apply(const WorldSnapshot& snapshot, std::string& error) {
    std::unordered_set<uint32_t> seen;
    for (const LevelActorRef& level : snapshot.levelActors) {
        if (level.netId == 0 || !seen.insert(level.netId).second || Actor::FindByNetId(level.netId)
            || !WorldSpawner::SpawnDeferred(level.persistentId, level.netId)) {
            error = "the map content differs from the host's";
            return false;
        }
    }

    for (const ReplicatedActorSpawn& spawn : snapshot.spawns) {
        if (Actor::FindByNetId(spawn.netId)) continue;
        RuntimeSpawn::SpawnFromReplication(spawn);
    }
    for (const ReplicatedPropertyUpdate& value : snapshot.values) ReplicationManager::ApplyValue(value, false);
    return true;
}

}
