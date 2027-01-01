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
#include <map>

namespace Players {

namespace {

std::vector<PlayerInfo> roster;
std::string primaryDevice;
std::vector<Actor*> spawned;
int nextId = 0;
uint64_t nextPossession = 1;
bool mirrored = false;
bool splitscreen = true;
std::map<int, uint32_t> mirroredView;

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

std::vector<std::string> DevicesOf(const PlayerInfo& info) {
    if (!info.device.empty()) return { info.device };
    if (!primaryDevice.empty()) {
        const bool claimed = std::any_of(roster.begin(), roster.end(), [](const PlayerInfo& other) {
            return other.isLocal && other.device == primaryDevice;
        });
        if (!claimed) return { primaryDevice };
    }
    std::vector<std::string> devices{ "Keyboard+Mouse" };
    for (int pad = 0; pad < MaxLocal; pad++) devices.push_back("Gamepad " + std::to_string(pad));
    for (const PlayerInfo& other : roster) {
        if (other.isLocal) devices.erase(std::remove(devices.begin(), devices.end(), other.device), devices.end());
    }
    return devices;
}

void Fire(const char* eventName, Actor* player) {
    if (!NetworkBackendRegistry::Get().HasAuthority()) return;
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
        actor.replicates = true;
        actor.SetPlayerInfo(info);
        actor.SetNetId(NetIdBase + (uint32_t)info.id);
        spawned.push_back(&actor);
    });
    Fire("PlayerJoin", player);
    return player;
}

void DropAll() {
    const std::vector<Actor*> players = spawned;
    spawned.clear();
    roster.clear();
    mirroredView.clear();
    for (Actor* player : players) {
        player->playerControl = {};
        player->SetNetId(0);
        World::Get().DestroyActor(player);
    }
}

}

void SetPrimaryDevice(const std::string& device) {
    primaryDevice = device.empty() || IsKnownDevice(device) ? device : std::string();
}

void Reset() {
    primaryDevice.clear();
    splitscreen = true;
    mirrored = false;
    mirroredView.clear();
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
    mirroredView.clear();
    if (!isHost) return;
    if (mirrored) GoOffline();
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
    player->SetNetId(0);
    World::Get().DestroyActor(player);
}

Actor* AddLocal(const std::string& device) {
    if (!IsKnownDevice(device)) {
        TraceLog(LOG_WARNING, "Players: '%s' is not an input device (Keyboard+Mouse or Gamepad 0-3)", device.c_str());
        return nullptr;
    }
    if (!HasAuthority()) {
        NetworkBackendRegistry::Get().GetActive()->RequestLocalPlayer(device, -1);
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
    if (!IsSpawned(player)) return false;
    const PlayerInfo* info = player->GetPlayerInfo();
    if (!info || !info->isLocal || IsPrimaryInfo(*info)) return false;
    if (!HasAuthority()) NetworkBackendRegistry::Get().GetActive()->RequestLocalPlayer(std::string(), info->id);
    else Leave(info->id);
    return true;
}

bool HasConnection(uint64_t connectionId) {
    return std::any_of(roster.begin(), roster.end(), [connectionId](const PlayerInfo& info) { return info.connectionId == connectionId; });
}

void AddForConnection(uint64_t connectionId, const std::string& device) {
    if (connectionId == 0 || (!device.empty() && !IsKnownDevice(device))) return;
    int owned = 0;
    for (const PlayerInfo& info : roster) {
        if (info.connectionId != connectionId) continue;
        owned++;
        if (info.device == device) return;
    }
    if ((owned == 0) != device.empty() || owned >= MaxLocal || (int)roster.size() >= MaxPlayers || nextId > MaxId) return;
    PlayerInfo info;
    info.id = nextId++;
    info.name = "Player " + std::to_string(info.id + 1);
    info.isLocal = false;
    info.isHost = false;
    info.device = device;
    info.connectionId = connectionId;
    if (World::Get().IsPlaying()) Join(info);
    else roster.push_back(info);
}

void RemoveForConnection(uint64_t connectionId, int id) {
    const PlayerInfo* info = FindEntry(id);
    if (connectionId != 0 && info && info->connectionId == connectionId && !info->device.empty()) Leave(id);
}

void RemoveConnection(uint64_t connectionId) {
    if (connectionId == 0) return;
    std::vector<int> ids;
    for (const PlayerInfo& info : roster) if (info.connectionId == connectionId) ids.push_back(info.id);
    for (int id : ids) Leave(id);
}

void SetPing(uint64_t connectionId, int ping) {
    for (PlayerInfo& info : roster) {
        if (info.connectionId != connectionId) continue;
        info.ping = ping;
        if (Actor* player = Find(info.id)) player->SetPlayerInfo(info);
    }
}

std::vector<PlayerSnapshot> Capture() {
    std::vector<PlayerSnapshot> players;
    for (const PlayerInfo& info : roster) {
        PlayerSnapshot snapshot;
        snapshot.info = info;
        if (Actor* player = Find(info.id)) {
            const Actor* possessed = player->playerControl.possessed;
            const Actor* view = info.isLocal ? nullptr : player->playerControl.viewTarget;
            snapshot.possessedNetId = possessed ? possessed->GetNetId() : 0;
            snapshot.viewNetId = view ? view->GetNetId() : 0;
            snapshot.possessOrder = (uint32_t)player->playerControl.order;
        }
        players.push_back(std::move(snapshot));
    }
    return players;
}

std::vector<std::string> Mirror(const std::vector<PlayerSnapshot>& players, uint64_t localConnectionId) {
    std::vector<std::string> wanted;
    if (!mirrored) {
        for (const PlayerInfo& info : roster) if (info.isLocal && !info.device.empty()) wanted.push_back(info.device);
        DropAll();
        mirrored = true;
    }
    std::vector<int> gone;
    for (const PlayerInfo& info : roster) {
        if (std::none_of(players.begin(), players.end(), [&info](const PlayerSnapshot& p) { return p.info.id == info.id; })) gone.push_back(info.id);
    }
    for (int id : gone) {
        mirroredView.erase(id);
        Leave(id);
    }
    for (const PlayerSnapshot& snapshot : players) {
        PlayerInfo info = snapshot.info;
        info.isLocal = info.connectionId == localConnectionId;
        if (PlayerInfo* entry = FindEntry(info.id)) *entry = info;
        else roster.push_back(info);
        Actor* player = Find(info.id);
        if (!player) {
            if (!World::Get().IsPlaying()) continue;
            player = Spawn(info);
        }
        player->SetPlayerInfo(info);
        player->playerControl.possessed = snapshot.possessedNetId ? Actor::FindByNetId(snapshot.possessedNetId) : nullptr;
        player->playerControl.order = snapshot.possessOrder;
        if (!info.isLocal || !snapshot.viewNetId || mirroredView[info.id] == snapshot.viewNetId) continue;
        if (Actor* view = Actor::FindByNetId(snapshot.viewNetId)) {
            SetViewTarget(player, view);
            mirroredView[info.id] = snapshot.viewNetId;
        }
    }
    return wanted;
}

void GoOffline() {
    if (mirrored) {
        DropAll();
        mirrored = false;
        nextId = 0;
        ReservePrimary(true);
        return;
    }
    std::vector<uint64_t> remote;
    for (const PlayerInfo& info : roster) if (info.connectionId != 0) remote.push_back(info.connectionId);
    for (uint64_t connectionId : remote) RemoveConnection(connectionId);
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
    if (!player->GetPlayerInfo()->isLocal && !target->replicates) {
        TraceLog(LOG_WARNING, "Players: '%s' is possessed by a remote player but Actor Replicates is off, so their machine cannot see it", target->GetName().c_str());
    }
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

bool IsOwnedBy(const Actor* actor, uint64_t connectionId) {
    if (!actor || connectionId == 0) return false;
    for (const Actor* player : spawned) {
        const PlayerInfo* info = player->GetPlayerInfo();
        if (info->connectionId == connectionId && (player == actor || player->playerControl.possessed == actor)) return true;
    }
    return false;
}

bool IsOwnedLocally(const Actor* actor) {
    for (const Actor* player : spawned) {
        if (player->GetPlayerInfo()->isLocal && (player == actor || player->playerControl.possessed == actor)) return true;
    }
    return false;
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

void SetSplitscreen(bool enabled) {
    splitscreen = enabled;
}

std::vector<View> Views() {
    std::vector<Actor*> locals;
    for (Actor* player : spawned) {
        const PlayerInfo* info = player->GetPlayerInfo();
        if (info && info->isLocal && !World::Get().IsPendingDestroy(player)) locals.push_back(player);
    }
    std::sort(locals.begin(), locals.end(), [](const Actor* a, const Actor* b) {
        const bool first = IsPrimary(a), second = IsPrimary(b);
        if (first != second) return first;
        return a->GetPlayerInfo()->id < b->GetPlayerInfo()->id;
    });
    if ((int)locals.size() > MaxLocal) locals.resize(MaxLocal);

    if (!splitscreen || locals.size() < 2) {
        View view;
        view.player = locals.empty() ? nullptr : locals.front();
        view.viewTarget = World::Get().GetViewTarget();
        return { view };
    }

    const bool leftRight = locals.size() == 2 && Project::Get().GetSettings().splitLeftRight;
    const int columns = locals.size() > 2 || leftRight ? 2 : 1;
    std::vector<View> views;
    for (size_t i = 0; i < locals.size(); i++) {
        View view;
        view.player = locals[i];
        view.viewTarget = GetViewTarget(locals[i]);
        view.width = 1.0f / columns;
        view.height = leftRight ? 1.0f : 0.5f;
        view.x = view.width * (float)(i % columns);
        view.y = view.height * (float)(i / columns);
        views.push_back(view);
    }
    return views;
}

bool UsesMouse(const Actor* player) {
    if (!player || !player->GetPlayerInfo()) return true;
    const std::vector<std::string> devices = DevicesOf(*player->GetPlayerInfo());
    return std::find(devices.begin(), devices.end(), "Keyboard+Mouse") != devices.end();
}

std::string WidgetDevice(const Actor* player, const std::string& componentDevice) {
    if (componentDevice != "Unclaimed" || !player || !player->GetPlayerInfo()) return componentDevice;
    const auto locals = std::count_if(roster.begin(), roster.end(), [](const PlayerInfo& info) { return info.isLocal; });
    if (locals < 2) return componentDevice;
    const std::vector<std::string> devices = DevicesOf(*player->GetPlayerInfo());
    return devices.empty() ? componentDevice : devices.front();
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
