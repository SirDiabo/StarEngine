#pragma once
#include "Core/RotationMath.h"
#include "raymath.h"

namespace AttachmentMath {

struct Pose {
    Vector3 position{ 0, 0, 0 };
    Vector3 rotation{ 0, 0, 0 };
    Vector3 scale{ 1, 1, 1 };
};

inline float SafeDivide(float value, float divisor, float fallback) {
    return divisor != 0.0f ? value / divisor : fallback;
}

inline Pose WorldFromLocal(const Pose& parent, const Pose& local) {
    Vector3 scaled = Vector3Multiply(local.position, parent.scale);
    Vector3 rotated = Vector3Transform(scaled, ComposeRotationDegrees(parent.rotation));
    Pose world;
    world.position = Vector3Add(parent.position, rotated);
    world.rotation = Vector3Add(parent.rotation, local.rotation);
    world.scale = Vector3Multiply(local.scale, parent.scale);
    return world;
}

inline Pose LocalFromWorld(const Pose& parent, const Pose& world) {
    Vector3 relative = Vector3Subtract(world.position, parent.position);
    Vector3 unrotated = Vector3Transform(relative, MatrixInvert(ComposeRotationDegrees(parent.rotation)));
    Pose local;
    local.position = {
        SafeDivide(unrotated.x, parent.scale.x, 0.0f),
        SafeDivide(unrotated.y, parent.scale.y, 0.0f),
        SafeDivide(unrotated.z, parent.scale.z, 0.0f)
    };
    local.rotation = Vector3Subtract(world.rotation, parent.rotation);
    local.scale = {
        SafeDivide(world.scale.x, parent.scale.x, 1.0f),
        SafeDivide(world.scale.y, parent.scale.y, 1.0f),
        SafeDivide(world.scale.z, parent.scale.z, 1.0f)
    };
    return local;
}

}
