#pragma once
#include "NetworkBackend.h"
#include <cstdint>
#include <string>
#include <vector>

struct LevelActorRef {
    uint32_t netId = 0;
    std::string persistentId;
};

struct WorldSnapshot {
    std::vector<LevelActorRef> levelActors;
    std::vector<ReplicatedActorSpawn> spawns;
    std::vector<ReplicatedPropertyUpdate> values;
};

namespace WorldSnapshots {

void Build(WorldSnapshot& out);
bool Apply(const WorldSnapshot& snapshot, std::string& error);

}
