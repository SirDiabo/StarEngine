#pragma once

namespace NetworkProjectSettings {

constexpr int kDefaultSendRate = 30;
constexpr int kDefaultDelayMs = 100;
constexpr float kDefaultSnapDistance = 500.0f;

int SendRate();
bool AutomaticDelay();
int DelayMs();
float SnapDistance();

void SetSendRate(int rate);
void SetAutomaticDelay(bool automatic);
void SetDelayMs(int milliseconds);
void SetSnapDistance(float distance);

}
