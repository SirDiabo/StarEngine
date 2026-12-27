#include "SpectatorActor.h"
#include "Players.h"
#include "Actor.h"
#include "ActorBehavior.h"
#include "QuickActors.h"
#include "StarMap.h"
#include "World.h"
#include "WorldSpawner.h"
#include "Core/RotationMath.h"
#include "raymath.h"

namespace {

Actor* current = nullptr;

constexpr float kLookDegreesPerPixel = 0.12f;
constexpr float kMoveSpeed = 600.0f;
constexpr float kFastMultiplier = 4.0f;
constexpr float kMaxPitch = 89.0f;

class SpectatorBehavior : public ActorBehavior {
public:
    void OnBeginPlay(Actor* owner) override {
        yaw = WrapAngleDegrees(owner->rotation.y);
        pitch = Clamp(WrapAngleDegrees(owner->rotation.x), -kMaxPitch, kMaxPitch);
    }

    void OnTick(Actor* owner, float deltaTime) override {
        World& world = World::Get();
        if (world.GetViewTarget() != owner || Players::Possessed(world.GetPlayer(0))) {
            if (world.GetViewTarget() == owner) world.SetViewTarget(nullptr);
            if (world.GetInputFocus() == owner) world.SetInputFocus(nullptr);
            world.DestroyActor(owner);
            return;
        }
        if (world.GetInputFocus() != owner) return;

        const Vector2 mouse = GetMouseDelta();
        yaw = WrapAngleDegrees(yaw + mouse.x * kLookDegreesPerPixel);
        pitch = Clamp(pitch - mouse.y * kLookDegreesPerPixel, -kMaxPitch, kMaxPitch);
        owner->rotation = { pitch, yaw, 0.0f };
        owner->controlRotation = owner->rotation;

        const Vector3 forward = RotationForwardVector(owner->rotation);
        const Vector3 right = RotationRightVector(owner->rotation);
        Vector3 direction = { 0.0f, 0.0f, 0.0f };
        if (IsKeyDown(KEY_W)) direction = Vector3Add(direction, forward);
        if (IsKeyDown(KEY_S)) direction = Vector3Subtract(direction, forward);
        if (IsKeyDown(KEY_D)) direction = Vector3Add(direction, right);
        if (IsKeyDown(KEY_A)) direction = Vector3Subtract(direction, right);
        if (IsKeyDown(KEY_E) || IsKeyDown(KEY_SPACE)) direction.y += 1.0f;
        if (IsKeyDown(KEY_Q) || IsKeyDown(KEY_LEFT_CONTROL)) direction.y -= 1.0f;
        if (Vector3LengthSqr(direction) < 1e-6f) return;

        const float speed = kMoveSpeed * ((IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? kFastMultiplier : 1.0f);
        owner->position = Vector3Add(owner->position, Vector3Scale(Vector3Normalize(direction), speed * deltaTime));
    }

    void OnEndPlay(Actor* owner) override { Forget(owner); }
    void OnDestroyed(Actor* owner) override { Forget(owner); }

private:
    void Forget(const Actor* owner) {
        if (current == owner) current = nullptr;
    }

    float yaw = 0.0f;
    float pitch = 0.0f;
};

}

namespace SpectatorActor {

Actor* Spawn(Vector3 position, Vector3 rotation) {
    ActorInstance inst;
    inst.className = "Actor";
    inst.name = "Spectator";
    inst.actorKind = "CameraActor";
    inst.components = QuickActors::MakeComponents("CameraActor");
    inst.posX = position.x; inst.posY = position.y; inst.posZ = position.z;
    inst.rotX = rotation.x; inst.rotY = rotation.y; inst.rotZ = rotation.z;
    Actor* actor = WorldSpawner::SpawnActorFromInstance(inst);
    if (!actor) return nullptr;

    SpectatorBehavior* behavior = new SpectatorBehavior();
    actor->SetBehavior(behavior);
    behavior->OnBeginPlay(actor);
    actor->controlRotation = actor->rotation;
    current = actor;
    World::Get().SetViewTarget(actor);
    if (!World::Get().GetInputFocus()) World::Get().SetInputFocus(actor);
    return actor;
}

bool WantsCursor() {
    return current && World::Get().GetViewTarget() == current && World::Get().GetInputFocus() == current;
}

}
