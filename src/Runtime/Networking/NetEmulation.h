#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <random>
#include <string>

struct NetEmulationSettings {
    float pingMs = 0.0f;
    float jitterMs = 0.0f;
    float lossPercent = 0.0f;

    bool IsActive() const { return pingMs > 0.0f || jitterMs > 0.0f || lossPercent > 0.0f; }
    std::string ToText() const;
    static NetEmulationSettings FromText(const std::string& text);
};

namespace NetEmulation {
void Set(const NetEmulationSettings& settings);
const NetEmulationSettings& Get();
}

class NetDelayLine {
public:
    void Submit(uint64_t stream, bool reliable, std::function<void()> deliver);
    void Submit(double now, const NetEmulationSettings& settings, uint64_t stream, bool reliable,
                std::function<void()> deliver);
    void Pump();
    void Pump(double now);
    void Clear();

    static double Now();

private:
    float Roll(float low, float high);

    std::multimap<double, std::function<void()>> queue;
    std::map<uint64_t, double> lastReliable;
    std::mt19937 random{ std::random_device{}() };
};
