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
#include "Networking/NetworkBackend.h"
#include <algorithm>

namespace Players {

namespace {

std::vector<PlayerInfo> roster;
std::vector<Actor*> spawned;
int nextId = 0;
uint64_t nextPossession = 1;

bool HasAuthority() {
    const NetworkBackend* network = NetworkBackendRegistry::Get().GetActive();
    return !network || network->IsHost();
}

bool IsSpawned(const Actor* player) {
    return std::find(spawned.begin(), spawned.end(), player) != spawned.end();
}

PlayerInfo* FindEntry(int id) {
    for (PlayerInfo& info : roster) if (info.id == id) return &info;
    return nullptr;
}

bool IsPrimaryInfo(const PlayerInfo& info) {
    return info.isLocal && info.device.empty();
}

bool IsKnownDevice(const std::string& device) {
    if (device == "Keyboard+Mouse") return true;
    for (int pad = 0; pad < MaxLocal; pad++) {
        if (device == "Gamepad " + std::to_string(pad)) return true;
    }
    return false;
}

std::vector<std::string> DevicesOf(const PlayerInfo& info) {
    if (!info.device.empty()) return { info.device };
    std::vector<std::string> devices{ "Keyboard+Mouse" };
    for (int pad = 0; pad < MaxLocal; pad++) devices.push_back("Gamepad " + std::to_string(pad));
    for (const PlayerInfo& other : roster) {
        if (other.isLocal) devices.erase(std::remove(devices.begin(), devices.end(), other.device), devices.end());
    }
    return devices;
}

void Fire(const char* eventName, Actor* player) {
    Actor* mode = World::Get().GetEngineActor(EngineClasses::ModeActor);
    if (!mode || !mode->GetBehavior()) return;
    mode->GetBehavior()->OnCustomEvent(mode, eventName, { { "Player", ObjectRefRegistry::Encode(player->GetObjectKind(), player->GetObjectId()) } });
}

Actor* Spawn(const PlayerInfo& info) {
    Actor* mode = World::Get().GetEngineActor(EngineClasses::ModeActor);
    std::string classPath = mode ? mode->GetPlayerClass() : std::string();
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
        spawned.push_back(&actor);
    });
    Fire("PlayerJoin", player);
    return player;
}

}

void Reset() {
    roster.clear();
    spawned.clear();
    nextId = 0;
    nextPossession = 1;
}

void ReservePrimary(bool isHost) {
    for (const PlayerInfo& info : roster) if (IsPrimaryInfo(info)) return;
    PlayerInfo local;
    local.id = nextId++;
    local.isHost = isHost;
    roster.insert(roster.begin(), local);
}

void SpawnForLevel(bool isHost) {
    ReservePrimary(isHost);
    for (PlayerInfo& info : roster) if (info.isLocal) info.isHost = isHost;
    const std::vector<PlayerInfo> joining = roster;
    for (const PlayerInfo& info : joining) {
        if (!Find(info.id) && FindEntry(info.id)) Spawn(info);
    }
}

Actor* Find(int id) {
    for (Actor* player : spawned) {
        if (player->GetPlayerInfo() && player->GetPlayerInfo()->id == id) return player;
    }
    return nullptr;
}

bool IsPrimary(const Actor* player) {
    return player && player->GetPlayerInfo() && IsPrimaryInfo(*player->GetPlayerInfo());
}

bool IsJoined(const Actor* player) {
    return IsSpawned(player);
}

Actor* Join(const PlayerInfo& info) {
    if (Actor* existing = Find(info.id)) return existing;
    if (PlayerInfo* entry = FindEntry(info.id)) *entry = info;
    else roster.push_back(info);
    nextId = std::max(nextId, info.id + 1);
    return Spawn(info);
}

void Leave(int id) {
    roster.erase(std::remove_if(roster.begin(), roster.end(), [id](const PlayerInfo& info) { return info.id == id; }), roster.end());
    Actor* player = Find(id);
    if (!player) return;
    Fire("PlayerLeave", player);
    player->playerControl = {};
    spawned.erase(std::remove(spawned.begin(), spawned.end(), player), spawned.end());
    World::Get().DestroyActor(player);
}

Actor* AddLocal(const std::string& device) {
    if (!HasAuthority()) {
        TraceLog(LOG_WARNING, "Players: a client cannot add a local player yet");
        return nullptr;
    }
    if (!IsKnownDevice(device)) {
        TraceLog(LOG_WARNING, "Players: '%s' is not an input device (Keyboard+Mouse or Gamepad 0-3)", device.c_str());
        return nullptr;
    }
    ReservePrimary(true);
    int locals = 0;
    for (const PlayerInfo& info : roster) {
        if (!info.isLocal) continue;
        locals++;
        if (info.device == device) {
            TraceLog(LOG_WARNING, "Players: '%s' already belongs to player %d", device.c_str(), info.id);
            return nullptr;
        }
    }
    if (locals >= MaxLocal) {
        TraceLog(LOG_WARNING, "Players: there can be at most %d local players", MaxLocal);
        return nullptr;
    }
    PlayerInfo info;
    info.id = nextId++;
    info.name = "Player " + std::to_string(info.id + 1);
    info.device = device;
    if (World::Get().IsPlaying()) return Join(info);
    roster.push_back(info);
    return nullptr;
}

bool RemoveLocal(Actor* player) {
    if (!HasAuthority() || !IsSpawned(player)) return false;
    const PlayerInfo* info = player->GetPlayerInfo();
    if (!info || !info->isLocal || IsPrimaryInfo(*info)) return false;
    Leave(info->id);
    return true;
}

bool Possess(Actor* player, Actor* target) {
    if (!HasAuthority()) {
        TraceLog(LOG_WARNING, "Players: only the host can possess");
        return false;
    }
    if (!IsSpawned(player) || !target || !target->GetEngineRole().empty() || World::Get().IsPendingDestroy(target)) return false;
    if (player->playerControl.possessed != target) {
        player->playerControl.possessed = target;
        player->playerControl.order = nextPossession++;
    }
    if (target->GetCameraComponent()) SetViewTarget(player, target);
    return true;
}

bool Unpossess(Actor* player) {
    if (!HasAuthority() || !IsSpawned(player) || !player->playerControl.possessed) return false;
    player->playerControl.possessed = nullptr;
    return true;
}

Actor* Possessed(const Actor* player) {
    return player ? player->playerControl.possessed : nullptr;
}

Actor* Owner(const Actor* actor) {
    Actor* owner = nullptr;
    if (!actor) return owner;
    for (Actor* player : spawned) {
        if (player->playerControl.possessed != actor) continue;
        if (!owner || player->playerControl.order < owner->playerControl.order) owner = player;
    }
    return owner;
}

Actor* GetViewTarget(const Actor* player) {
    if (!player) return nullptr;
    return IsPrimary(player) ? World::Get().GetViewTarget() : player->playerControl.viewTarget;
}

void SetViewTarget(Actor* player, Actor* target) {
    if (!player || !player->GetPlayerInfo()) return;
    if (IsPrimary(player)) World::Get().SetViewTarget(target);
    else player->playerControl.viewTarget = target;
}

std::vector<InputSource> InputSources(const Actor* actor) {
    std::vector<InputSource> sources;
    bool possessed = false;
    if (actor) {
        for (Actor* player : spawned) {
            if (player->playerControl.possessed != actor) continue;
            possessed = true;
            const PlayerInfo* info = player->GetPlayerInfo();
            if (info && info->isLocal) sources.push_back({ player, info->id, DevicesOf(*info) });
        }
    }
    if (possessed || actor != World::Get().GetInputFocus()) return sources;
    for (Actor* player : spawned) {
        if (IsPrimary(player)) return { { player, player->GetPlayerInfo()->id, {} } };
    }
    return { InputSource{} };
}

void Forget(const Actor* actor) {
    spawned.erase(std::remove(spawned.begin(), spawned.end(), actor), spawned.end());
    for (Actor* player : spawned) {
        if (player->playerControl.possessed == actor) player->playerControl.possessed = nullptr;
        if (player->playerControl.viewTarget == actor) player->playerControl.viewTarget = nullptr;
    }
}

}

Actor* Actor::GetOwnerPlayer() {
    return player ? this : Players::Owner(this);
}
