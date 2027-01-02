#include "NetworkProjectSettings.h"
#include "Core/ModuleSettings.h"
#include <algorithm>

namespace NetworkProjectSettings {

namespace {

constexpr const char* kStore = "EngineNetwork";

}

int SendRate() {
    return std::clamp(ModuleSettings::Get().GetInt(kStore, "sendRate", kDefaultSendRate), 10, 60);
}

bool AutomaticDelay() {
    return ModuleSettings::Get().GetBool(kStore, "automaticDelay", true);
}

int DelayMs() {
    return std::clamp(ModuleSettings::Get().GetInt(kStore, "delayMs", kDefaultDelayMs), 0, 500);
}

float SnapDistance() {
    const float distance = ModuleSettings::Get().GetFloat(kStore, "snapDistance", kDefaultSnapDistance);
    return distance >= 1.0f && distance <= 1.0e6f ? distance : kDefaultSnapDistance;
}

void SetSendRate(int rate) {
    ModuleSettings::Get().SetInt(kStore, "sendRate", std::clamp(rate, 10, 60));
}

void SetAutomaticDelay(bool automatic) {
    ModuleSettings::Get().SetBool(kStore, "automaticDelay", automatic);
}

void SetDelayMs(int milliseconds) {
    ModuleSettings::Get().SetInt(kStore, "delayMs", std::clamp(milliseconds, 0, 500));
}

void SetSnapDistance(float distance) {
    ModuleSettings::Get().SetFloat(kStore, "snapDistance", std::clamp(distance, 1.0f, 1.0e6f));
}

}
