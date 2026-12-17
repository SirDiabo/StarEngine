#pragma once
#include "NetworkBackend.h"
#include <cstdint>
#include <string>
#include <vector>

struct WorldSnapshot {
    uint32_t levelActorCount = 0;
    std::vector<uint32_t> destroyedLevelActors;
    std::vector<ReplicatedActorSpawn> spawns;
    std::vector<ReplicatedPropertyUpdate> values;
};

namespace WorldSnapshots {

void Build(WorldSnapshot& out);
bool Apply(const WorldSnapshot& snapshot, std::string& error);

}
