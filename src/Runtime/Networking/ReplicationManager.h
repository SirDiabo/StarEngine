#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>

struct ReplicatedPropertyUpdate;

namespace ReplicationManager {
    void PreTick();

    void PostTick();

    void Reset();

    bool ApplyValue(const ReplicatedPropertyUpdate& update, bool fromClient);
}
