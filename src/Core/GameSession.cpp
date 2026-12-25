#include "GameSession.h"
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

namespace GameSession {

static void FireGameEvent(const char* name, const BehaviorCallParams& params = {}) {
    Actor* game = World::Get().GetGameActor();
    if (game && game->GetBehavior()) game->GetBehavior()->OnCustomEvent(game, name, params);
}

static BehaviorCallParams LevelParams(const StarMap& map) {
    const std::string relative = ContentPathResolver::MakeRelative(map.sourcePath);
    return { { "Level", relative.empty() ? map.sourcePath : relative } };
}

static void SpawnGameActor() {
    const std::string& classPath = Project::Get().GetSettings().gameActorClass;
    if (classPath.empty()) return;
    ActorClassCache& classes = ActorClassCache::Get();
    if (!EngineClasses::IsProjectClassRef(classPath) || !classes.GetOrLoad(classPath)
        || classes.EngineBaseOf(classPath) != EngineClasses::GameActor) {
        TraceLog(LOG_WARNING, "GameSession: '%s' is not a Game Actor class, starting without one", classPath.c_str());
        return;
    }
    ActorInstance instance;
    instance.className = EngineClasses::Actor;
    instance.classAssetPath = classPath;
    instance.name = EngineClasses::GameActor;
    WorldSpawner::SpawnActorFromInstance(instance)->KeepAcrossLevels();
}

static void OpenLevel(const StarMap& map) {
    WorldSpawner::SpawnMapActors(map);
    World::Get().BeginPlay();
    FireGameEvent("LevelLoaded", LevelParams(map));
}

void BeginSession(StarMap& map) {
    SpawnGameActor();
    FireGameEvent("Init");
    FireGameEvent("LevelLoading", LevelParams(map));
    OpenLevel(map);
}

void ChangeLevel(StarMap& map) {
    FireGameEvent("LevelLoading", LevelParams(map));
    World::Get().EndLevel();
    OpenLevel(map);
}

void EndSession() {
    FireGameEvent("Quit");
    World::Get().EndPlay();
}

void UpdateActiveCamera(Camera3D& camera) {
    const auto& actors = World::Get().GetActors();
    if (actors.empty()) return;

    Actor* camActor = World::Get().GetViewTarget();
    if (!camActor) {
        for (const auto& actor : actors) {
            if (actor->GetCameraComponent()) {
                camActor = actor.get();
                World::Get().SetViewTarget(camActor);
                break;
            }
        }
    }
    if (!camActor) return;

    CameraComponent* cc = camActor->GetCameraComponent();
    if (!cc) return;

    Vector3 compPos = camActor->GetComponentWorldPosition(cc);
    Vector3 compRot = camActor->GetComponentWorldRotation(cc);
    Vector3 forward = RotationForwardVector(compRot);
    camera.position = compPos;
    camera.target = Vector3Add(compPos, forward);
    camera.up = {0, 1, 0};
    camera.fovy = cc->fov;
    camera.projection = cc->orthographic ? CAMERA_ORTHOGRAPHIC : CAMERA_PERSPECTIVE;
    rlSetClipPlanes((double)cc->nearClip, (double)cc->farClip);
}

}
