#include "GameSession.h"
#include "Runtime/Networking/ActorSync.h"
#include <memory>
#include <sstream>
#include "Runtime/ActorAsset.h"
#include "Runtime/LevelReferences.h"
#include "Runtime/Players.h"
#include "Runtime/Networking/NetworkBackend.h"
#include "Core/RotationMath.h"
#include "Runtime/World.h"
#include "Runtime/Actor.h"
#include "Runtime/StarMap.h"
#include "Runtime/WorldSpawner.h"
#include "Runtime/Components/CameraComponent.h"
#include "raymath.h"
#include "rlgl.h"

#include "Core/ContentPathResolver.h"
#include "Core/Project.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/EngineClasses.h"
#include "Runtime/SpectatorActor.h"

namespace GameSession {

static int unviewedFrames = 0;

static Actor* SpawnFallbackSpectator(const Camera3D& camera) {
    World& world = World::Get();
    Actor* player = world.GetPlayer(0);
    if (!world.IsPlaying() || world.HasPendingLevelLoad() || !player || Players::Possessed(player)) {
        unviewedFrames = 0;
        return nullptr;
    }
    if (++unviewedFrames < 2) return nullptr;
    unviewedFrames = 0;
    return SpectatorActor::Spawn(camera.position, LookAtRotationDegrees(camera.position, camera.target));
}

static void FireGameEvent(const char* name, const BehaviorCallParams& params = {}) {
    Actor* game = World::Get().GetEngineActor(EngineClasses::GameActor);
    if (game && game->GetBehavior()) game->GetBehavior()->OnCustomEvent(game, name, params);
}

static void FireJoinEvent() {
    FireGameEvent("Join");
    Actor* map = World::Get().GetEngineActor(EngineClasses::MapActor);
    if (map && map->GetBehavior()) map->GetBehavior()->OnCustomEvent(map, "Join", BehaviorCallParams{});
}

static BehaviorCallParams LevelParams(const StarMap& map) {
    const std::string relative = ContentPathResolver::MakeRelative(map.sourcePath);
    return { { "Level", relative.empty() ? map.sourcePath : relative } };
}

static void MakeShared(Actor& actor, uint32_t netId) {
    actor.replicates = true;
    actor.replicateMovement = false;
    actor.SetNetId(netId);
}

static Actor* SpawnEngineActor(const std::string& role, std::string classPath) {
    ActorClassCache& classes = ActorClassCache::Get();
    if (!classPath.empty() && (!EngineClasses::IsProjectClassRef(classPath) || !classes.GetOrLoad(classPath)
                               || classes.EngineBaseOf(classPath) != role)) {
        TraceLog(LOG_WARNING, "GameSession: '%s' is not a %s class", classPath.c_str(), role.c_str());
        classPath.clear();
    }
    ActorInstance instance;
    instance.className = EngineClasses::Actor;
    instance.classAssetPath = classPath;
    instance.actorKind = role;
    instance.name = role;
    return WorldSpawner::SpawnActorFromInstance(instance, [&role](Actor& actor) {
        actor.SetEngineRole(role);
        if (role == EngineClasses::ModeActor) MakeShared(actor, EngineClasses::ModeNetId);
    });
}

static void SpawnGameActor() {
    const std::string& classPath = Project::Get().GetSettings().gameActorClass;
    if (!classPath.empty()) SpawnEngineActor(EngineClasses::GameActor, classPath)->KeepAcrossLevels();
}

static std::string mapActorClass;
static std::string levelModeClass;

static void SpawnModeActor() {
    SpawnEngineActor(EngineClasses::ModeActor, levelModeClass);
}

static void ReleaseMapActorClass() {
    if (!mapActorClass.empty()) ActorClassCache::Get().UnregisterVirtual(mapActorClass);
    mapActorClass.clear();
}

static void SpawnMapActor(const StarMap& map) {
    ReleaseMapActorClass();
    if (map.mapActor.empty()) return;
    auto data = std::make_unique<ActorAssetData>();
    std::istringstream in(map.mapActor);
    if (!ActorAsset::Read(in, *data)) {
        TraceLog(LOG_WARNING, "GameSession: the Map Actor of '%s' could not be read", map.sourcePath.c_str());
        return;
    }
    data->parentClass = EngineClasses::MapActor;
    const std::string relative = ContentPathResolver::MakeRelative(map.sourcePath);
    const std::string classPath = (relative.empty() ? map.mapName : relative) + ".MapActor.staractor";
    if (!ActorClassCache::Get().RegisterVirtual(classPath, std::move(data))) return;
    mapActorClass = classPath;
    ActorInstance instance;
    instance.className = EngineClasses::Actor;
    instance.classAssetPath = classPath;
    instance.name = EngineClasses::MapActor;
    WorldSpawner::SpawnActorFromInstance(instance, [](Actor& actor) {
        actor.SetEngineRole(EngineClasses::MapActor);
        MakeShared(actor, EngineClasses::MapNetId);
    });
}

static void OpenLevel(const StarMap& map) {
    LevelReferences::Build(map);
    World::Get().ResetNetIds();
    ActorSync::Reset();
    const NetworkBackend* network = NetworkBackendRegistry::Get().GetActive();
    const bool authority = !network || network->IsHost();
    WorldSpawner::SpawnMapActors(map, authority);
    levelModeClass = map.modeActor.empty() ? Project::Get().GetSettings().modeActorClass : map.modeActor;
    SpawnModeActor();
    SpawnMapActor(map);
    World::Get().BeginPlay();
    if (World::Get().IsHoldingBeginPlay()) FireJoinEvent();
    World::Get().RunAfterBeginPlayRelease([params = LevelParams(map)] { FireGameEvent("LevelLoaded", params); });
    Players::SpawnForLevel(authority);
}

static std::string announcedLevel;
static std::unique_ptr<StarMap> pendingMap;
static int framesUntilLoad = 0;

static void ClearPendingLevel() {
    announcedLevel.clear();
    pendingMap.reset();
    framesUntilLoad = 0;
}

void BeginSession(StarMap& map) {
    ClearPendingLevel();
    const NetworkBackend* network = NetworkBackendRegistry::Get().GetActive();
    Players::Reset();
    Players::ReservePrimary(!network || network->IsHost());
    SpawnGameActor();
    FireGameEvent("Init");
    FireGameEvent("LevelLoading", LevelParams(map));
    OpenLevel(map);
}

bool UpdateLevelChange(StarMap& map) {
    World& world = World::Get();
    if (!world.HasPendingLevelLoad()) return false;
    std::string path = world.PeekPendingLevelLoad();
    if (!pendingMap || path != announcedLevel) {
        auto next = std::make_unique<StarMap>();
        if (!next->LoadFromFile(path)) {
            TraceLog(LOG_ERROR, "GameSession: failed to load level '%s'", path.c_str());
            world.ConsumePendingLevelLoad(path);
            ClearPendingLevel();
            return false;
        }
        announcedLevel = path;
        pendingMap = std::move(next);
        framesUntilLoad = world.GetEngineActor(EngineClasses::GameActor) ? 2 : 0;
        FireGameEvent("LevelLoading", LevelParams(*pendingMap));
    }
    if (framesUntilLoad > 0) {
        framesUntilLoad--;
        return false;
    }
    world.ConsumePendingLevelLoad(path);
    map = std::move(*pendingMap);
    ClearPendingLevel();
    world.EndLevel();
    OpenLevel(map);
    return true;
}

void EndSession() {
    FireGameEvent("Quit");
    std::string dropped;
    World::Get().ConsumePendingLevelLoad(dropped);
    ClearPendingLevel();
    World::Get().EndPlay();
    Players::Reset();
    ReleaseMapActorClass();
}

void UpdateActiveCamera(Camera3D& camera) {
    const auto& actors = World::Get().GetActors();
    if (actors.empty()) return;

    Actor* camActor = World::Get().GetViewTarget();
    if (camActor) unviewedFrames = 0;
    else if (!World::Get().IsHoldingBeginPlay()) camActor = SpawnFallbackSpectator(camera);
    if (camActor) ApplyCamera(*camActor, camera);
}

void RestoreLocalPlay() {
    World& world = World::Get();
    if (!world.IsPlaying() || world.HasPendingLevelLoad()) return;
    WorldSpawner::SpawnAllDeferred();
    if (!world.GetEngineActor(EngineClasses::ModeActor)) SpawnModeActor();
    world.ReleaseBeginPlay();
    Players::SpawnForLevel(true);
}

void ApplyCamera(const Actor& camActor, Camera3D& camera) {
    CameraComponent* cc = camActor.GetCameraComponent();
    if (!cc) return;

    Vector3 compPos = camActor.GetComponentWorldPosition(cc);
    Vector3 compRot = camActor.GetComponentWorldRotation(cc);
    Vector3 forward = RotationForwardVector(compRot);
    camera.position = compPos;
    camera.target = Vector3Add(compPos, forward);
    camera.up = {0, 1, 0};
    camera.fovy = cc->fov;
    camera.projection = cc->orthographic ? CAMERA_ORTHOGRAPHIC : CAMERA_PERSPECTIVE;
    rlSetClipPlanes((double)cc->nearClip, (double)cc->farClip);
}

}
