#include "ActorSync.h"
#include "MovementBuffer.h"
#include "NetworkProjectSettings.h"
#include <algorithm>

#include <cmath>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "Core/RotationMath.h"
#include "Runtime/Actor.h"
#include "Runtime/Components/PhysicsComponent.h"
#include "Runtime/Players.h"
#include "Runtime/World.h"
#include "raymath.h"

namespace ActorSync {

namespace {

constexpr float Smoothing = 15.0f;
constexpr float BufferedSmoothing = 30.0f;
constexpr double SmoothedAhead = 0.25;
constexpr double ExtrapolatedAhead = 0.5;
constexpr size_t kMaxRelayed = 4;
constexpr double ResendSeconds = 0.5;

struct Target {
    MovementBuffer buffer;
    std::vector<ActorTransform> relay;
    int owner = -1;
};

struct Sent {
    ActorTransform transform;
    double time = 0.0;
};

std::unordered_map<uint32_t, Target> targets;
std::unordered_map<uint32_t, Sent> sent;
std::unordered_set<std::string> warned;
double clock = 0.0;

bool Moves(const Actor& actor) {
    return actor.replicates && actor.replicateMovement && actor.GetNetId() != 0
        && !actor.GetPlayerInfo() && !actor.GetAttachParent();
}

const PlayerInfo* OwnerInfo(const Actor& actor) {
    const Actor* owner = Players::Owner(&actor);
    return owner ? owner->GetPlayerInfo() : nullptr;
}

bool OwnedElsewhere(const Actor& actor, bool isHost) {
    const PlayerInfo* owner = OwnerInfo(actor);
    if (isHost) return owner && !owner->isLocal;
    return !owner || !owner->isLocal;
}

std::array<float, 3> Pack(const Vector3& v) {
    return { v.x, v.y, v.z };
}

Vector3 Unpack(const std::array<float, 3>& v) {
    return { v[0], v[1], v[2] };
}

bool Usable(const std::array<float, 3>& v) {
    for (float value : v) if (!std::isfinite(value) || std::fabs(value) > MaxCoordinate) return false;
    return true;
}

bool Same(const ActorTransform& a, const ActorTransform& b) {
    return a.position == b.position && a.rotation == b.rotation
        && a.controlRotation == b.controlRotation && a.velocity == b.velocity && a.grounded == b.grounded;
}

double SendInterval() {
    return 1.0 / NetworkProjectSettings::SendRate();
}

float LocalPing() {
    for (const auto& actor : World::Get().GetActors()) {
        const PlayerInfo* info = actor->GetPlayerInfo();
        if (info && info->isLocal) return (float)info->ping;
    }
    return 0.0f;
}

double Lead(const Actor& actor, bool isHost, float localPing) {
    const PlayerInfo* owner = OwnerInfo(actor);
    const float ownerPing = owner && !owner->isLocal ? (float)owner->ping : 0.0f;
    const float total = (isHost ? 0.0f : localPing) + ownerPing;
    return std::clamp(total * 0.0005f, 0.0f, 0.5f);
}

Vector3 TurnToward(Vector3 from, Vector3 to, float fraction) {
    return {
        from.x + AngleDeltaDegrees(from.x, to.x) * fraction,
        from.y + AngleDeltaDegrees(from.y, to.y) * fraction,
        from.z + AngleDeltaDegrees(from.z, to.z) * fraction };
}

}

bool CanSync(const Actor* actor) {
    if (!actor) return false;
    if (actor->GetNetId() != 0) return true;
    if (!actor->replicates && !actor->IsEngineObject() && warned.insert(actor->GetName()).second) {
        TraceLog(LOG_WARNING, "Networking: '%s' has replicated events but Actor Replicates is off, so they only run here", actor->GetName().c_str());
    }
    return false;
}

void Reset() {
    targets.clear();
    sent.clear();
    warned.clear();
    clock = 0.0;
}

std::vector<ActorTransform> Capture(bool isHost, double now) {
    std::vector<ActorTransform> transforms;
    for (const auto& actor : World::Get().GetActors()) {
        if (!Moves(*actor) || World::Get().IsPendingDestroy(actor.get())) continue;
        if (!isHost && OwnedElsewhere(*actor, false)) continue;
        const uint32_t stamp = (uint32_t)(now * 1000.0);
        if (isHost && OwnedElsewhere(*actor, true)) {
            const auto found = targets.find(actor->GetNetId());
            if (found == targets.end()) continue;
            for (const ActorTransform& relayed : found->second.relay) transforms.push_back(relayed);
            found->second.relay.clear();
            continue;
        }
        const PhysicsComponent* physics = actor->GetPhysicsComponent();
        const ActorTransform current{ actor->GetNetId(), Pack(actor->position), Pack(actor->rotation),
                                      Pack(actor->controlRotation), Pack(actor->velocity), physics && physics->grounded, stamp };
        Sent& last = sent[current.netId];
        if (last.time > 0.0 && now - last.time < ResendSeconds && Same(last.transform, current)) continue;
        last = { current, now };
        transforms.push_back(current);
    }
    return transforms;
}

void Receive(const std::vector<ActorTransform>& transforms, uint64_t fromConnectionId, uint32_t sequence, bool isHost) {
    for (const ActorTransform& transform : transforms) {
        const Actor* actor = Actor::FindByNetId(transform.netId);
        if (!actor || !Moves(*actor) || !OwnedElsewhere(*actor, isHost)) continue;
        if (isHost) {
            const PlayerInfo* owner = OwnerInfo(*actor);
            if (!owner || owner->connectionId != fromConnectionId) continue;
        }
        if (!Usable(transform.position) || !Usable(transform.rotation)
            || !Usable(transform.controlRotation) || !Usable(transform.velocity)) continue;
        Target& target = targets[transform.netId];
        const PlayerInfo* owner = OwnerInfo(*actor);
        const int ownerId = owner ? owner->id : -1;
        if (target.owner != ownerId) target = { MovementBuffer(), {}, ownerId };
        target.buffer.Push(transform, clock, SendInterval());
        if (isHost) {
            if (target.relay.size() >= kMaxRelayed) target.relay.erase(target.relay.begin());
            target.relay.push_back(transform);
        }
    }
}

void Update(float deltaTime, bool isHost) {
    clock += deltaTime;
    const float localPing = LocalPing();
    const double interval = SendInterval();
    const float snapDistance = NetworkProjectSettings::SnapDistance();
    const bool automatic = NetworkProjectSettings::AutomaticDelay();
    const double fixedDelay = NetworkProjectSettings::DelayMs() / 1000.0;
    for (const auto& actor : World::Get().GetActors()) {
        actor->netDriven = Moves(*actor) && OwnedElsewhere(*actor, isHost);
        if (!actor->netDriven) {
            if (actor->GetNetId() != 0) targets.erase(actor->GetNetId());
            continue;
        }
        const auto found = targets.find(actor->GetNetId());
        if (found == targets.end()) continue;
        MovementBuffer& buffer = found->second.buffer;
        const bool extrapolate = actor->extrapolateMovement;
        const double time = extrapolate ? buffer.SourceTime(clock) + Lead(*actor, isHost, localPing)
                                        : buffer.SourceTime(clock) - (automatic ? buffer.AutomaticDelay(interval) : fixedDelay);
        ActorTransform to;
        if (!buffer.Sample(time, snapDistance, extrapolate ? ExtrapolatedAhead : SmoothedAhead, to)) continue;
        const Vector3 position = Unpack(to.position);
        const float fraction = 1.0f - std::exp(-deltaTime * (extrapolate ? Smoothing : BufferedSmoothing));
        const bool snap = Vector3Distance(actor->position, position) > snapDistance;
        actor->position = snap ? position : Vector3Lerp(actor->position, position, fraction);
        actor->rotation = snap ? Unpack(to.rotation) : TurnToward(actor->rotation, Unpack(to.rotation), fraction);
        actor->controlRotation = snap ? Unpack(to.controlRotation) : TurnToward(actor->controlRotation, Unpack(to.controlRotation), fraction);
        actor->velocity = Unpack(to.velocity);
        if (PhysicsComponent* physics = actor->GetPhysicsComponent()) physics->grounded = to.grounded;
    }
}

}
