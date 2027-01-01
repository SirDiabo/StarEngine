#include "NetEmulation.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

static NetEmulationSettings current;

void NetEmulation::Set(const NetEmulationSettings& settings) { current = settings; }
const NetEmulationSettings& NetEmulation::Get() { return current; }

std::string NetEmulationSettings::ToText() const {
    return std::to_string((int)pingMs) + "," + std::to_string((int)jitterMs) + "," + std::to_string(lossPercent);
}

NetEmulationSettings NetEmulationSettings::FromText(const std::string& text) {
    NetEmulationSettings settings;
    if (std::sscanf(text.c_str(), "%f,%f,%f", &settings.pingMs, &settings.jitterMs, &settings.lossPercent) != 3) return {};
    return settings;
}

double NetDelayLine::Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

float NetDelayLine::Roll(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random);
}

void NetDelayLine::Submit(uint64_t stream, bool reliable, std::function<void()> deliver) {
    Submit(Now(), current, stream, reliable, std::move(deliver));
}

void NetDelayLine::Submit(double now, const NetEmulationSettings& settings, uint64_t stream, bool reliable,
                          std::function<void()> deliver) {
    if (!settings.IsActive() && queue.empty()) {
        deliver();
        return;
    }

    float delayMs = settings.pingMs * 0.5f;
    if (settings.jitterMs > 0.0f) delayMs = std::max(0.0f, delayMs + Roll(-settings.jitterMs, settings.jitterMs));

    const auto lost = [&] { return settings.lossPercent > 0.0f && Roll(0.0f, 100.0f) < settings.lossPercent; };
    if (reliable) {
        for (int resend = 0; resend < 5 && lost(); resend++) delayMs += settings.pingMs + 50.0f;
    } else if (lost()) {
        return;
    }

    double due = now + delayMs / 1000.0;
    if (reliable) {
        double& previous = lastReliable[stream];
        due = std::max(due, previous);
        previous = due;
    }
    queue.emplace(due, std::move(deliver));
}

void NetDelayLine::Pump() { Pump(Now()); }

void NetDelayLine::Pump(double now) {
    while (!queue.empty() && queue.begin()->first <= now) {
        std::function<void()> deliver = std::move(queue.begin()->second);
        queue.erase(queue.begin());
        deliver();
    }
}

void NetDelayLine::Clear() {
    queue.clear();
    lastReliable.clear();
}
