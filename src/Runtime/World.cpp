#include <cmath>
#include "Core/RotationMath.h"
#include "World.h"
#include "ActorClassCache.h"
#include "Core/ObjectKindRegistry.h"
#include "ActorBehavior.h"
#include "EngineClasses.h"
#include "Players.h"
#include "SpectatorActor.h"
#include "ProfilerLabels.h"
#include "Core/Profiler.h"
#include "Actor.h"
#include "SaveGame.h"
#include "Core/SaveFileFormat.h"
#include "AudioCore.h"
#include "Networking/ReplicationManager.h"
#include "Networking/NetworkBackend.h"
#include "PrintMessageLog.h"
#include "raylib.h"
#include <algorithm>

World& World::Get() {
    static World instance;
    return instance;
}

Actor* World::SpawnActorDeferred(const std::string& className, const std::string& name) {
    std::unique_ptr<Actor> actor = std::make_unique<Actor>();

    if (!name.empty()) actor->SetName(name);
    if (!className.empty()) actor->SetActorClass(className);

    Actor* raw = actor.get();
    actors.push_back(std::move(actor));

    return raw;
}

void World::FinishSpawningActor(Actor* actor) {
    if (playing && actor && !actor->hasBegunPlay) BeginOrHold(actor);
}

Actor* World::SpawnActor(const std::string& className, const std::string& name) {
    Actor* raw = SpawnActorDeferred(className, name);
    FinishSpawningActor(raw);
    return raw;
}

void World::DestroyActor(Actor* actor) {
    if (!actor) return;
    if (actor->IsKeptAcrossLevels() && !bulkDestroying) {
        TraceLog(LOG_WARNING, "World: '%s' lives for the whole game and cannot be destroyed", actor->GetName().c_str());
        return;
    }
    if (!bulkDestroying && Players::IsJoined(actor)) {
        TraceLog(LOG_WARNING, "World: player '%s' cannot be destroyed, remove the player instead", actor->GetName().c_str());
        return;
    }
    for (Actor* pending : pendingDestroy) {
        if (pending == actor) return;
    }
    pendingDestroy.push_back(actor);

    if (playing && !bulkDestroying && actor->GetNetId() != 0) {
        NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
        if (backend && backend->IsHost()) backend->SendActorDestroy(actor->GetNetId());
    }

    const std::string& persistentId = actor->GetPersistentId();
    if (playing && !bulkDestroying && !actor->IsRuntimeSpawned() && !persistentId.empty()) {
        bool known = false;
        for (const std::string& id : destroyedLevelActorIds) {
            if (id == persistentId) { known = true; break; }
        }
        if (!known) destroyedLevelActorIds.push_back(persistentId);
    }
}

bool World::IsPendingDestroy(const Actor* actor) const {
    for (const Actor* pending : pendingDestroy) {
        if (pending == actor) return true;
    }
    return false;
}

void World::SetViewTarget(Actor* actor) {
    if (actor) {
        viewTarget = actor;
    } else {
        viewTarget = nullptr;
    }
}

void World::SetInputFocus(Actor* actor) {
    if (actor) {
        inputFocus = actor;
    } else {
        inputFocus = nullptr;
    }
}

uint32_t World::AllocateNetId() {
    return nextNetId++;
}

void World::RequestLoadLevel(const std::string& path) {
    pendingLevelPath = path;
    hasPendingLevelLoad = true;
}

bool World::ConsumePendingLevelLoad(std::string& outPath) {
    if (!hasPendingLevelLoad) return false;
    outPath = pendingLevelPath;
    hasPendingLevelLoad = false;
    pendingLevelPath.clear();
    return true;
}

void World::RequestQuit() {
    quitRequested = true;
}

bool World::ConsumeQuitRequest() {
    if (!quitRequested) return false;
    quitRequested = false;
    return true;
}

void World::SaveGame(const std::string& saveFile) {
    ::SaveGame::SaveWorld(saveFile);
}

void World::LoadGame(const std::string& saveFile) {
    ::SaveGame::LoadWorld(saveFile);
}

void World::AddPreTickHook(const std::string& name, PreTickHook hook) {
    for (NamedPreTickHook& existing : preTickHooks) {
        if (existing.name == name) { existing.hook = std::move(hook); return; }
    }
    preTickHooks.push_back({ name, std::move(hook) });
}

void World::RemovePreTickHook(const std::string& name) {
    for (size_t i = 0; i < preTickHooks.size(); i++) {
        if (preTickHooks[i].name != name) continue;
        preTickHooks.erase(preTickHooks.begin() + (long)i);
        return;
    }
}

void World::BeginPlay() {
    SaveFileFormat::InvalidateCache();
    destroyedLevelActorIds.clear();
    playing = true;
    Profiler::NotifyPlayState(true);
    ReplicationManager::Reset();
    levelSerial++;
    for (size_t i = 0; i < actors.size(); i++) {
        if (!actors[i]->hasBegunPlay) BeginOrHold(actors[i].get());
    }
}

std::vector<Actor*> World::FindActorsOfClass(const std::string& className) const {
    const ObjectKindRegistry& kinds = ObjectKindRegistry::Get();
    const bool players = ActorClassCache::Get().EngineBaseOf(className) == EngineClasses::PlayerActor;
    std::vector<Actor*> matches;
    if (players) {
        for (Actor* player : GetPlayers()) {
            if (className == EngineClasses::PlayerActor || kinds.IsCompatible(player->GetObjectKind(), className)) matches.push_back(player);
        }
        return matches;
    }
    for (const auto& actor : actors) {
        if (!actor->IsEngineObject() && kinds.IsCompatible(actor->GetObjectKind(), className)) matches.push_back(actor.get());
    }
    return matches;
}

bool World::IsHostOnlyCopy(const Actor* actor) const {
    if (!actor || actor->GetEngineRole() != EngineClasses::ModeActor) return false;
    return !NetworkBackendRegistry::Get().HasAuthority();
}

bool World::IsHoldingBeginPlay() const {
    const NetworkBackend* network = NetworkBackendRegistry::Get().GetActive();
    return network && !network->IsWorldReady();
}

void World::WarnIfNotReplicating(Actor& actor) {
    ActorBehavior* behavior = actor.GetBehavior();
    if (actor.replicates || !behavior || !behavior->HasNetworkMembers()) return;
    const std::string name = actor.GetActorClass().empty() ? actor.GetName() : actor.GetActorClass();
    if (!warnedClasses.insert(name).second) return;
    const char* advice = actor.IsEngineObject() ? "the Game actor stays on this machine" : "turn on Actor Replicates";
    TraceLog(LOG_WARNING, "Networking: '%s' has replicated variables or networked events but does not replicate, %s",
             name.c_str(), advice);
}

void World::BeginOrHold(Actor* actor) {
    WarnIfNotReplicating(*actor);
    if (IsHostOnlyCopy(actor)) {
        hostOnlyWaiting = true;
        return;
    }
    if (!actor->IsKeptAcrossLevels() && (beginPlayPending || IsHoldingBeginPlay())) {
        beginPlayPending = true;
        return;
    }
    actor->BeginPlay();
}

void World::ReleaseBeginPlay() {
    if (!playing || IsHoldingBeginPlay()) return;
    const bool promoted = hostOnlyWaiting && NetworkBackendRegistry::Get().HasAuthority();
    if (!beginPlayPending && !promoted) return;
    beginPlayPending = false;
    if (promoted) hostOnlyWaiting = false;
    const auto order = [](const Actor& actor) {
        if (actor.GetPlayerInfo()) return 2;
        return actor.GetEngineRole() == EngineClasses::MapActor ? 1 : 0;
    };
    for (int step = 0; step < 3; step++) {
        for (size_t i = 0; i < actors.size(); i++) {
            Actor* actor = actors[i].get();
            if (!actor->hasBegunPlay && !IsPendingDestroy(actor) && !IsHostOnlyCopy(actor) && order(*actor) == step) actor->BeginPlay();
        }
    }
    std::vector<std::function<void()>> actions;
    actions.swap(releaseActions);
    for (const auto& action : actions) action();
}

void World::RunAfterBeginPlayRelease(std::function<void()> action) {
    if (IsHoldingBeginPlay()) {
        beginPlayPending = true;
        releaseActions.push_back(std::move(action));
        return;
    }
    action();
}

void World::Tick(float deltaTime) {
    if (!playing) return;
    PROFILE_SCOPE("World Tick");

    ReleaseBeginPlay();

    {
        PROFILE_SCOPE("Replication Pre-Tick");
        ReplicationManager::PreTick();
    }

    for (size_t i = 0; i < preTickHooks.size(); i++) {
        PROFILE_SCOPE_DYN(preTickHooks[i].name);
        preTickHooks[i].hook(deltaTime);
    }
    {
        PROFILE_SCOPE("Print Message Log");
        PrintMessageLog::Get().Tick(deltaTime);
    }

    {
        PROFILE_SCOPE("Actors");
        TickViewers viewers;
        if (!NetworkBackendRegistry::Get().GetActive()) {
            if (viewTarget) {
                if (CameraComponent* cam = viewTarget->GetCameraComponent()) {
                    viewers.points[viewers.count++] = viewTarget->GetComponentWorldPosition(cam);
                } else {
                    viewers.points[viewers.count++] = viewTarget->position;
                }
            }
            if (inputFocus && inputFocus != viewTarget) viewers.points[viewers.count++] = inputFocus->position;
        }
        for (size_t i = 0; i < actors.size(); i++) {
            if (!actors[i]->hasBegunPlay) continue;
            float step = deltaTime;
            if (!actors[i]->PrepareTick(viewers, deltaTime, step)) continue;
            PROFILE_SCOPE_DYN(ProfilerLabels::ForActor(*actors[i]));
            actors[i]->Tick(step);
        }
    }

    {
        PROFILE_SCOPE("Replication Post-Tick");
        ReplicationManager::PostTick();
    }

    {
        PROFILE_SCOPE("Audio");
        CameraComponent* listenerCamera = viewTarget ? viewTarget->GetCameraComponent() : nullptr;
        if (listenerCamera) {
            Vector3 rotation = viewTarget->GetComponentWorldRotation(listenerCamera);
            Vector3 forward = RotationForwardVector(rotation);
            float length = sqrtf(forward.x * forward.x + forward.z * forward.z);
            Vector3 right = length > 0.0001f ? Vector3{ -forward.z / length, 0.0f, forward.x / length } : Vector3{ 1.0f, 0.0f, 0.0f };
            AudioCore::Get().SetListener(viewTarget->GetComponentWorldPosition(listenerCamera), right, viewTarget);
        } else {
            AudioCore::Get().ClearListener();
        }
        AudioCore::Get().Tick(deltaTime);
    }

    {
        PROFILE_SCOPE("Mouse Cursor");
        bool shouldLockMouse = SpectatorActor::WantsCursor();
        for (const auto& actor : actors) {
            if (actor->hasBegunPlay && actor->GetPlayerInfo() && actor->GetPlayerInfo()->isLocal && !actor->showMouseCursor) {
                shouldLockMouse = true;
                break;
            }
        }
        if (shouldLockMouse && IsWindowFocused()) {
            if (!IsCursorHidden()) HideCursor();
            const int centerX = GetScreenWidth() / 2;
            const int centerY = GetScreenHeight() / 2;
            Vector2 mouse = GetMousePosition();
            if ((int)mouse.x != centerX || (int)mouse.y != centerY) SetMousePosition(centerX, centerY);
        } else if (IsCursorHidden()) {
            ShowCursor();
        }
    }

    {
        PROFILE_SCOPE("Destroy Queue");
        FlushDestroyQueue();
    }
}

void World::EndPlay() {
    EndActors(false);
}

void World::EndLevel() {
    EndActors(true);
}

Actor* World::GetEngineActor(const std::string& role) const {
    for (const auto& actor : actors) {
        if (actor->GetEngineRole() == role) return actor.get();
    }
    return nullptr;
}

std::vector<Actor*> World::GetPlayers() const {
    std::vector<Actor*> players;
    for (const auto& actor : actors) {
        if (actor->GetPlayerInfo()) players.push_back(actor.get());
    }
    return players;
}

Actor* World::GetPlayer(int index) const {
    for (Actor* player : GetPlayers()) {
        if (index == 0 ? player->GetPlayerInfo()->isLocal : player->GetPlayerInfo()->id == index) return player;
    }
    return nullptr;
}

void World::EndActors(bool keepPersistent) {
    SaveFileFormat::FlushAll();
    std::vector<Actor*> current;
    current.reserve(actors.size());
    for (const auto& a : actors) current.push_back(a.get());

    bulkDestroying = true;
    for (Actor* actor : current) {
        if (keepPersistent && actor->IsKeptAcrossLevels()) continue;
        if (actor->hasBegunPlay) actor->EndPlay();
        DestroyActor(actor);
    }
    FlushDestroyQueue();
    bulkDestroying = false;
    destroyedLevelActorIds.clear();
    releaseActions.clear();
    warnedClasses.clear();
    beginPlayPending = false;
    hostOnlyWaiting = false;
    playing = false;
    Profiler::NotifyPlayState(false);
    viewTarget = nullptr;
    inputFocus = nullptr;
    ShowCursor();
    AudioCore::Get().StopAll();
    AudioCore::Get().ResetBuses();
    PrintMessageLog::Get().Clear();
}

bool World::IsActorValid(Actor* actor) const {
    if (!actor) return false;
    for (const auto& a : actors) if (a.get() == actor) return true;
    return false;
}

void World::FlushDestroyQueue() {
    std::vector<Actor*> toDestroy;
    toDestroy.swap(pendingDestroy);

    for (Actor* actor : toDestroy) {
        if (actor->hasBegunPlay) actor->EndPlay();
        if (viewTarget == actor) viewTarget = nullptr;
        if (inputFocus == actor) inputFocus = nullptr;
        Players::Forget(actor);
        actors.erase(std::remove_if(actors.begin(), actors.end(),
            [actor](const std::unique_ptr<Actor>& a) { return a.get() == actor; }),
            actors.end());
    }
}
