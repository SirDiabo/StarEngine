#pragma once
#include "ActorSync.h"
#include <deque>

class MovementBuffer {
public:
    void Push(const ActorTransform& sample, double arrival, double interval);
    bool Sample(double time, float snapDistance, double limit, ActorTransform& out);
    double SourceTime(double now) const { return now - offset; }
    double AutomaticDelay(double interval) const;
    bool Empty() const { return samples.empty(); }

private:
    std::deque<ActorTransform> samples;
    double offset = 0.0;
    double jitter = 0.0;
};
