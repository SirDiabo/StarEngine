#include "EventRouting.h"

#include <chrono>
#include <cstdlib>
#include <map>
#include <set>

#include "ActorSync.h"
#include "NetworkBackend.h"
#include "ReplicationManager.h"
#include "Core/ObjectRefRegistry.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorBehavior.h"
#include "Runtime/Components/Component.h"
#include "Runtime/World.h"
#include "Runtime/EngineClasses.h"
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

constexpr char RefMark = '\x01';

bool LooksLikeRef(const std::string& value) {
    std::string kind;
    unsigned int id = 0;
    return ObjectRefRegistry::TryDecode(value, kind, id) || std::strtoul(value.c_str(), nullptr, 10) != 0;
}

std::string PackRef(const std::string& value) {
    std::string kind;
    unsigned int id = 0;
    if (!ObjectRefRegistry::TryDecode(value, kind, id)) id = (unsigned int)std::strtoul(value.c_str(), nullptr, 10);
    Object* object = ObjectRefRegistry::Get().Resolve(id);
    std::string declId;
    if (const Component* component = dynamic_cast<const Component*>(object)) {
        declId = component->GetDeclId();
        if (declId.empty()) return std::string();
        object = component->GetOwningActor();
    }
    const Actor* actor = dynamic_cast<const Actor*>(object);
    if (!actor) return std::string();
    std::string packed(1, RefMark);
    if (actor->GetNetId() != 0) packed += "n" + std::to_string(actor->GetNetId());
    else if (!actor->IsRuntimeSpawned() && !actor->GetPersistentId().empty()) packed += "l" + actor->GetPersistentId();
    else return std::string();
    if (!declId.empty()) packed += RefMark + declId;
    return packed;
}

Actor* FindPacked(const std::string& key) {
    if (key.size() < 2) return nullptr;
    const std::string id = key.substr(1);
    if (key[0] == 'n') return Actor::FindByNetId((uint32_t)std::strtoul(id.c_str(), nullptr, 10));
    if (key[0] != 'l') return nullptr;
    for (const auto& actor : World::Get().GetActors()) {
        if (actor->GetNetId() == 0 && !actor->IsRuntimeSpawned() && actor->GetPersistentId() == id) return actor.get();
    }
    return nullptr;
}

std::string UnpackRef(const std::string& value) {
    const size_t split = value.find(RefMark, 1);
    Actor* actor = FindPacked(value.substr(1, split == std::string::npos ? std::string::npos : split - 1));
    if (!actor) return std::string();
    const Object* object = actor;
    if (split != std::string::npos) {
        const std::string declId = value.substr(split + 1);
        object = nullptr;
        for (const Component* component : actor->GetComponents()) {
            if (component->GetDeclId() == declId) {
                object = component;
                break;
            }
        }
    }
    return object ? ObjectRefRegistry::Encode(object->GetObjectKind(), object->GetObjectId()) : std::string();
}

Params Translate(ActorBehavior* behavior, const std::string& eventName, const Params& params, bool incoming) {
    Params out = params;
    if (!behavior) return out;
    const std::vector<EventParamKind> kinds = behavior->DescribeEventParams(eventName, params);
    for (size_t n = 0; n < out.size() && n < kinds.size(); n++) {
        std::string& value = out[n].second;
        if (kinds[n] == EventParamKind::ObjectList) value.clear();
        if (kinds[n] != EventParamKind::Object || value.empty()) continue;
        if (incoming && value[0] == RefMark) value = UnpackRef(value);
        else if (LooksLikeRef(value)) value = incoming ? std::string() : PackRef(value);
    }
    return out;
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

    const auto wire = [&] { return Translate(target->GetBehavior(), eventName, params, false); };

    if (backend->IsHost()) {
        if (mode == ReplicationMode::RunOnServer) return true;
        if (mode == ReplicationMode::RunOnAll) {
            ReplicationManager::PostTick();
            Send(*backend, *target, eventName, unreliable, wire(), 0);
            return true;
        }
        const uint64_t owner = RemoteOwner(*target);
        if (owner == 0) return true;
        ReplicationManager::PostTick();
        Send(*backend, *target, eventName, unreliable, wire(), owner);
        return false;
    }

    if (World::Get().IsHostOnlyCopy(target)) {
        if (refused.insert({ target->GetNetId(), eventName }).second) {
            TraceLog(LOG_WARNING, "Networking: '%s' was not sent, only the host can call events on the game mode", eventName.c_str());
        }
        return false;
    }

    const Actor* ownerPlayer = target->GetOwnerPlayer();
    if (mode == ReplicationMode::RunOnOwner && ownerPlayer && ownerPlayer->GetPlayerInfo() && ownerPlayer->GetPlayerInfo()->isLocal) return true;
    const bool anyone = target->GetBehavior() && target->GetBehavior()->IsEventAnyone(eventName);
    if (anyone || (mode != ReplicationMode::RunOnOwner && Players::IsOwnedLocally(target))) {
        Send(*backend, *target, eventName, unreliable, wire(), 0);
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
        if (actor->GetEngineRole() == EngineClasses::ModeActor) return;
        if (!behavior->IsEventAnyone(call.eventName) && !Players::IsOwnedBy(actor, call.sourceConnectionId)) return;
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

    behavior->OnCustomEvent(actor, call.eventName, Translate(behavior, call.eventName, call.params, true));
}

}
