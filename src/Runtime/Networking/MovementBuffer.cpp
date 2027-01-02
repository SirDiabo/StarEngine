#include "MovementBuffer.h"
#include <algorithm>
#include <cmath>

namespace {

constexpr size_t kMaxSamples = 64;
constexpr double kClockReset = 5.0;
constexpr double kMaxDelay = 0.4;

double Seconds(const ActorTransform& sample) {
    return sample.time / 1000.0;
}

float Distance(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

std::array<float, 3> Mix(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
    return { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t };
}

std::array<float, 3> Turn(const std::array<float, 3>& a, const std::array<float, 3>& b, float t) {
    std::array<float, 3> out;
    for (size_t i = 0; i < 3; i++) out[i] = a[i] + std::remainder(b[i] - a[i], 360.0f) * t;
    return out;
}

bool Still(const ActorTransform& sample) {
    return Distance(sample.velocity, { 0.0f, 0.0f, 0.0f }) < 1.0f;
}

}

void MovementBuffer::Push(const ActorTransform& sample, double arrival, double interval) {
    const double time = Seconds(sample);
    if (!samples.empty()) {
        const double newest = Seconds(samples.back());
        if (time < newest - kClockReset || time > newest + kClockReset) samples.clear();
        else if (time <= newest) return;
    }
    const double seen = arrival - time;
    if (samples.empty()) {
        offset = seen;
        jitter = 0.0;
    } else {
        if (seen < offset) offset = seen;
        else offset += (seen - offset) * 0.002;
        jitter = std::max(seen - offset, jitter * 0.98);
        if (time - Seconds(samples.back()) > interval * 3.0 && Still(samples.back())) {
            ActorTransform held = samples.back();
            held.time = sample.time - (uint32_t)(interval * 1000.0);
            samples.push_back(held);
        }
    }
    samples.push_back(sample);
    while (samples.size() > kMaxSamples) samples.pop_front();
}

double MovementBuffer::AutomaticDelay(double interval) const {
    return std::min(interval * 2.0 + jitter, std::max(kMaxDelay, interval * 2.0));
}

bool MovementBuffer::Sample(double time, float snapDistance, double limit, ActorTransform& out) {
    if (samples.empty()) return false;
    while (samples.size() > 2 && Seconds(samples[1]) < time - 1.0) samples.pop_front();

    const ActorTransform& newest = samples.back();
    if (time >= Seconds(newest)) {
        out = newest;
        const float ahead = (float)std::min(time - Seconds(newest), limit);
        for (size_t i = 0; i < 3; i++) {
            if (i == 1 && newest.grounded) continue;
            out.position[i] += newest.velocity[i] * ahead;
        }
        return true;
    }

    size_t next = 0;
    while (Seconds(samples[next]) <= time) next++;
    if (next == 0) {
        out = samples.front();
        return true;
    }
    const ActorTransform& from = samples[next - 1];
    const ActorTransform& to = samples[next];
    if (Distance(from.position, to.position) > snapDistance) {
        out = from;
        return true;
    }
    const float t = (float)((time - Seconds(from)) / (Seconds(to) - Seconds(from)));
    out = to;
    out.position = Mix(from.position, to.position, t);
    out.rotation = Turn(from.rotation, to.rotation, t);
    out.controlRotation = Turn(from.controlRotation, to.controlRotation, t);
    out.velocity = Mix(from.velocity, to.velocity, t);
    return true;
}
