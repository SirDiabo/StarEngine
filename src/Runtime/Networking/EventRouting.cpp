#include "EventRouting.h"

#include <chrono>
#include <map>
#include <set>

#include "ActorSync.h"
#include "NetworkBackend.h"
#include "Runtime/Actor.h"
#include "Runtime/Players.h"
#include "raylib.h"

namespace EventRouting {

namespace {

constexpr int WarnSendsPerSecond = 20;

struct SendRate {
    std::chrono::steady_clock::time_point start;
    int sends = 0;
    bool warned = false;
};

std::map<std::pair<uint32_t, std::string>, SendRate> rates;
std::set<std::pair<uint32_t, std::string>> refused;

void CountSend(const Actor& target, const std::string& eventName) {
    SendRate& rate = rates[{ target.GetNetId(), eventName }];
    const auto now = std::chrono::steady_clock::now();
    if (now - rate.start >= std::chrono::seconds(1)) {
        rate.start = now;
        rate.sends = 0;
    }
    if (++rate.sends <= WarnSendsPerSecond || rate.warned) return;
    rate.warned = true;
    TraceLog(LOG_WARNING, "Networking: '%s' on '%s' is sent more than %d times a second, consider a replicated variable or calling it less often",
             eventName.c_str(), target.GetName().c_str(), WarnSendsPerSecond);
}

void Send(NetworkBackend& backend, const Actor& target, const std::string& eventName, bool unreliable,
          const Params& params, uint64_t connectionId) {
    CountSend(target, eventName);
    ReplicatedEventCall call;
    call.netId = target.GetNetId();
    call.eventName = eventName;
    call.params = params;
    call.reliable = !unreliable;
    call.targetConnectionId = connectionId;
    backend.SendEventCall(call, false);
}

uint64_t RemoteOwner(Actor& target) {
    const Actor* owner = target.GetOwnerPlayer();
    const PlayerInfo* info = owner ? owner->GetPlayerInfo() : nullptr;
    return info && !info->isLocal ? info->connectionId : 0;
}

}

bool Route(Actor* target, const std::string& eventName, ReplicationMode mode, bool unreliable, const Params& params) {
    NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
    if (!backend || !target || !IsEventMode(mode) || !ActorSync::CanSync(target)) return true;

    if (backend->IsHost()) {
        if (mode == ReplicationMode::RunOnServer) return true;
        if (mode == ReplicationMode::RunOnAll) {
            Send(*backend, *target, eventName, unreliable, params, 0);
            return true;
        }
        const uint64_t owner = RemoteOwner(*target);
        if (owner == 0) return true;
        Send(*backend, *target, eventName, unreliable, params, owner);
        return false;
    }

    if (mode == ReplicationMode::RunOnOwner) {
        const Actor* owner = target->GetOwnerPlayer();
        if (owner && owner->GetPlayerInfo() && owner->GetPlayerInfo()->isLocal) return true;
    } else if (Players::IsOwnedLocally(target)) {
        Send(*backend, *target, eventName, unreliable, params, 0);
        return false;
    }
    if (refused.insert({ target->GetNetId(), eventName }).second) {
        TraceLog(LOG_WARNING, "Networking: '%s' on '%s' was not sent, a client can only call events on actors it owns",
                 eventName.c_str(), target->GetName().c_str());
    }
    return false;
}

void Receive(const ReplicatedEventCall& call, bool isHost) {
    Actor* actor = Actor::FindByNetId(call.netId);
    if (!actor) return;
    ActorBehavior* behavior = actor->GetBehavior();
    ReplicationMode mode = ReplicationMode::Local;
    if (!behavior || !behavior->FindEventReplication(call.eventName, mode) || !IsEventMode(mode)) return;

    if (isHost) {
        if (!Players::IsOwnedBy(actor, call.sourceConnectionId)) return;
        NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
        if (!backend) return;
        const bool unreliable = behavior->IsEventUnreliable(call.eventName);
        if (mode == ReplicationMode::RunOnAll) Send(*backend, *actor, call.eventName, unreliable, call.params, 0);
        if (mode == ReplicationMode::RunOnOwner) {
            const uint64_t owner = RemoteOwner(*actor);
            if (owner != 0) {
                Send(*backend, *actor, call.eventName, unreliable, call.params, owner);
                return;
            }
        }
    } else if (mode == ReplicationMode::RunOnServer) {
        return;
    }

    behavior->OnCustomEvent(actor, call.eventName, call.params);
}

}
