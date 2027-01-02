#pragma once

#include <cstdint>
#include <array>
#include <vector>

class Actor;

struct ActorTransform {
    uint32_t netId = 0;
    std::array<float, 3> position = {};
    std::array<float, 3> rotation = {};
    std::array<float, 3> controlRotation = {};
    std::array<float, 3> velocity = {};
    bool grounded = false;
    uint32_t time = 0;
};

namespace ActorSync {

constexpr float MaxCoordinate = 1.0e7f;

bool CanSync(const Actor* actor);

void Reset();
std::vector<ActorTransform> Capture(bool isHost, double now);
void Receive(const std::vector<ActorTransform>& transforms, uint64_t fromConnectionId, uint32_t sequence, bool isHost);
void Update(float deltaTime, bool isHost);

}
