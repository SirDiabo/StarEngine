#pragma once
#include "Runtime/ChainedBehavior.h"
#include "StargraphBehavior.h"

inline bool StargraphOwnsGraph(StargraphBehavior& behavior, const Stargraph& graph) {
    if (&behavior.GetGraph() == &graph) return true;
    for (const FunctionDef& function : behavior.GetGraph().GetFunctions()) {
        if (&function.graph == &graph) return true;
    }
    return false;
}

template <class Behavior, class Match>
StargraphBehavior* FindStargraphLevel(Behavior* behavior, Match match) {
    if (!behavior) return nullptr;
    if (ChainedBehavior* chain = dynamic_cast<ChainedBehavior*>(behavior)) {
        for (size_t i = chain->LevelCount(); i > 0; i--) {
            StargraphBehavior* level = dynamic_cast<StargraphBehavior*>(chain->LevelAt(i - 1));
            if (level && match(*level)) return level;
        }
        return nullptr;
    }
    StargraphBehavior* own = dynamic_cast<StargraphBehavior*>(behavior);
    return own && match(*own) ? own : nullptr;
}
