#include "Runtime/ChainedBehavior.h"
#include "TimerManager.h"
#include "StargraphBehavior.h"
#include "GraphExecutor.h"
#include "Runtime/World.h"
#include "Runtime/Actor.h"
#include "Runtime/Components/WidgetComponent.h"
#include "raylib.h"
#include <algorithm>

static const size_t kMaxTimers = 4096;
static const int kMaxCatchUpFires = 1000;

static bool IsWidgetValid(Widget* widget) {
    if (!widget) return false;
    for (const auto& actor : World::Get().GetActors()) {
        for (Component* c : actor->GetComponents()) {
            WidgetComponent* wc = dynamic_cast<WidgetComponent*>(c);
            if (wc && wc->GetWidget() == widget) return true;
        }
    }
    return false;
}

TimerManager& TimerManager::Get() {
    static TimerManager instance;
    return instance;
}

bool TimerManager::IsNodeTimerActive(StargraphBehavior* owner, Node* node) const {
    for (const PendingTimer& t : timers) {
        if (t.owner == owner && t.node == node) return true;
    }
    return false;
}

void TimerManager::CancelNodeTimers(StargraphBehavior* owner, Node* node) {
    timers.erase(std::remove_if(timers.begin(), timers.end(), [owner, node](const PendingTimer& t) {
        return t.owner == owner && t.node == node;
    }), timers.end());
}

void TimerManager::StartNodeTimer(StargraphBehavior* owner, Stargraph& graph, Actor* actor, Widget* widget, Node* node, const std::string& outPin, float duration) {
    if (timers.size() >= kMaxTimers) {
        TraceLog(LOG_WARNING, "TimerManager: timer limit reached, ignoring new Delay");
        return;
    }

    PendingTimer t;
    t.owner = owner;
    t.actor = actor;
    t.widget = widget;
    t.node = node;
    t.outPin = outPin;
    if (&graph != &owner->GetGraph()) {
        for (const FunctionDef& fn : owner->GetGraph().GetFunctions()) {
            if (&fn.graph == &graph) { t.nodeFunction = fn.name; break; }
        }
    }
    t.remaining = duration;
    timers.push_back(t);
}

void TimerManager::StartNamedTimer(StargraphBehavior* owner, Actor* actor, Widget* widget, const std::string& functionName,
                                    float rate, bool loop, bool limitToFrameRate) {
    ClearNamedTimer(owner, functionName);

    if (timers.size() >= kMaxTimers) {
        TraceLog(LOG_WARNING, "TimerManager: timer limit reached, ignoring new Timer by Function Name");
        return;
    }

    PendingTimer t;
    t.owner = owner;
    t.actor = actor;
    t.widget = widget;
    t.functionName = functionName;
    t.remaining = rate;
    t.interval = rate;
    t.loop = loop;
    t.limitToFrameRate = limitToFrameRate;
    timers.push_back(t);
}

void TimerManager::PauseNamedTimer(StargraphBehavior* owner, const std::string& functionName) {
    for (PendingTimer& t : timers) {
        if (t.owner == owner && t.functionName == functionName) t.paused = true;
    }
}

void TimerManager::ResumeNamedTimer(StargraphBehavior* owner, const std::string& functionName) {
    for (PendingTimer& t : timers) {
        if (t.owner == owner && t.functionName == functionName) t.paused = false;
    }
}

void TimerManager::ClearNamedTimer(StargraphBehavior* owner, const std::string& functionName) {
    timers.erase(std::remove_if(timers.begin(), timers.end(), [owner, &functionName](const PendingTimer& t) {
        return t.owner == owner && t.functionName == functionName;
    }), timers.end());
}

bool TimerManager::IsNamedTimerActive(StargraphBehavior* owner, const std::string& functionName) const {
    for (const PendingTimer& t : timers) {
        if (t.owner == owner && t.functionName == functionName) return true;
    }
    return false;
}

float TimerManager::NamedTimerRemaining(StargraphBehavior* owner, const std::string& functionName) const {
    for (const PendingTimer& t : timers) {
        if (t.owner == owner && t.functionName == functionName) return t.remaining;
    }
    return 0.0f;
}

void TimerManager::ClearAllTimersForOwner(StargraphBehavior* owner) {
    timers.erase(std::remove_if(timers.begin(), timers.end(), [owner](const PendingTimer& t) {
        return t.owner == owner;
    }), timers.end());
}

void TimerManager::Tick(float deltaTime) {
    struct FireEvent {
        StargraphBehavior* owner;
        Actor* actor;
        Widget* widget;
        Node* node;
        std::string outPin;
        std::string functionName;
        std::string nodeFunction;
    };
    std::vector<FireEvent> firing;

    World& world = World::Get();
    timers.erase(std::remove_if(timers.begin(), timers.end(), [&world](const PendingTimer& t) {
        if (t.actor) return !world.IsActorValid(t.actor);
        if (t.widget) return !IsWidgetValid(t.widget);
        return false;
    }), timers.end());

    // Decrement pass
    size_t count = timers.size();
    for (size_t i = 0; i < count; i++) {
        if (!timers[i].paused) timers[i].remaining -= deltaTime;
    }

    // Collect expirations and settle loop state before anything fires
    for (size_t i = 0; i < count; i++) {
        PendingTimer& t = timers[i];
        if (t.paused || t.remaining > 0.0f) continue;

        int fires = 0;
        while (t.remaining <= 0.0f && fires < kMaxCatchUpFires) {
            firing.push_back({t.owner, t.actor, t.widget, t.node, t.outPin, t.functionName, t.nodeFunction});
            fires++;
            if (!t.loop) break;
            t.remaining += t.interval;
            if (t.limitToFrameRate) { t.remaining = t.interval; break; }
        }
    }

    timers.erase(std::remove_if(timers.begin(), timers.end(), [](const PendingTimer& t) {
        return !t.loop && t.remaining <= 0.0f;
    }), timers.end());

    for (FireEvent& f : firing) {
        ExecutionContext ctx;
        ctx.actor = f.actor;
        ctx.widget = f.widget;
        ctx.deltaTime = deltaTime;
        if (f.node) {
            Stargraph* nodeGraph = &f.owner->GetGraph();
            ctx.rootGraph = nodeGraph;
            if (!f.nodeFunction.empty()) {
                FunctionDef* fn = nodeGraph->FindFunction(f.nodeFunction);
                if (!fn) continue;
                nodeGraph = &fn->graph;
            }
            GraphExecutor::RunFromPin(*nodeGraph, f.node, ctx, f.outPin);
        } else if (f.actor) {
            if (ChainedBehavior* chain = dynamic_cast<ChainedBehavior*>(f.actor->GetBehavior())) chain->OnCustomEvent(f.actor, f.functionName, {});
            else f.owner->OnCustomEvent(f.actor, f.functionName, {});
        } else if (f.widget) {
            f.owner->OnCustomEvent(f.widget, f.functionName, {});
        }
    }
}