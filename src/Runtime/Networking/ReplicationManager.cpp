#include "ReplicationManager.h"
#include "EventRouting.h"
#include "NetworkBackend.h"
#include "Runtime/Actor.h"
#include "Runtime/World.h"
#include "Runtime/ActorBehavior.h"
#include <mutex>

namespace {

std::unordered_map<std::string, std::string> lastSyncedValue;
std::mutex lastSyncedValueMutex;

std::string SnapshotKey(uint32_t netId, const std::string& varName) {
    return std::to_string(netId) + ":" + varName;
}

} // namespace

void ReplicationManager::Reset() {
    std::lock_guard<std::mutex> lock(lastSyncedValueMutex);
    lastSyncedValue.clear();
}

bool ReplicationManager::ApplyValue(const ReplicatedPropertyUpdate& update, bool fromClient) {
    Actor* actor = Actor::FindByNetId(update.netId);
    if (!actor) return false;
    ActorBehavior* behavior = actor->GetBehavior();
    if (!behavior) return false;

    ReplicationMode mode = ReplicationMode::Local;
    if (!behavior->FindReplicatedVariable(update.variableName, mode)) return false;
    if (mode == ReplicationMode::Local) return false;
    if (fromClient) return false;

    behavior->SetReplicatedVariable(update.variableName, update.value);
    std::lock_guard<std::mutex> lock(lastSyncedValueMutex);
    lastSyncedValue[SnapshotKey(update.netId, update.variableName)] = update.value;
    return true;
}

void ReplicationManager::PreTick() {
    NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
    if (!backend) return;

    std::vector<ReplicatedPropertyUpdate> props;
    std::vector<ReplicatedEventCall> events;
    std::vector<uint32_t> destroys;
    backend->PollIncoming(props, events);
    backend->PollIncomingDestroys(destroys);

    bool isHost = backend->IsHost();

    for (uint32_t netId : destroys) {
        if (isHost) continue;
        if (Actor* actor = Actor::FindByNetId(netId)) World::Get().DestroyActor(actor);
    }

    if (!isHost) {
        for (const ReplicatedPropertyUpdate& update : props) ApplyValue(update, false);
    }

    for (const ReplicatedEventCall& call : events) EventRouting::Receive(call, isHost);
}

void ReplicationManager::PostTick() {
    NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
    if (!backend) return;

    if (!backend->HasAuthority()) return;

    uint32_t currentNetId = 0;
    ReplicatedVariableVisitor visitor = [&](const std::string& name, const std::string& value, ReplicationMode mode) {
        if (mode == ReplicationMode::Local) return;

        std::string key = SnapshotKey(currentNetId, name);
        {
            std::lock_guard<std::mutex> lock(lastSyncedValueMutex);
            auto it = lastSyncedValue.find(key);
            if (it != lastSyncedValue.end() && it->second == value) return;
            lastSyncedValue[key] = value;
        }

        ReplicatedPropertyUpdate update;
        update.netId = currentNetId;
        update.variableName = name;
        update.value = value;
        backend->SendPropertyUpdate(update, false);
    };

    for (const auto& actorPtr : World::Get().GetActors()) {
        Actor* actor = actorPtr.get();
        if (actor->GetNetId() == 0 || World::Get().IsPendingDestroy(actor)) continue;

        ActorBehavior* behavior = actor->GetBehavior();
        if (!behavior) continue;

        currentNetId = actor->GetNetId();
        behavior->VisitReplicatedVariables(visitor);
    }
}
