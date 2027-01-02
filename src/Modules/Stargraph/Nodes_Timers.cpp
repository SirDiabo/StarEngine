#include "Nodes_Timers.h"
#include "NodeRegistry.h"
#include "StargraphBehavior.h"
#include "TimerManager.h"
#include "Runtime/Actor.h"
#include "Core/Widgets/Widget.h"
#include <cstdlib>
#include "ObjectPinRef.h"
#include "StargraphLevels.h"

static StargraphBehavior* ResolveOwner(ExecutionContext& ctx, const Stargraph& graph) {
    auto owns = [&](StargraphBehavior& level) { return StargraphOwnsGraph(level, graph); };
    if (ctx.actor) return FindStargraphLevel(ctx.actor->GetBehavior(), owns);
    if (ctx.widget) return FindStargraphLevel(ctx.widget->GetBehavior(), owns);
    return nullptr;
}

struct ResolvedTimerTarget {
    Actor* actor = nullptr;
    Widget* widget = nullptr;
    StargraphBehavior* owner = nullptr;
};

static ResolvedTimerTarget ResolveTimerTarget(Node& node, ExecutionContext& ctx) {
    ResolvedTimerTarget result;
    bool hasExplicitTarget = false;
    for (const Pin& p : node.inputs) {
        if (p.name == "Target" && !p.defaultValue.empty()) {
            result.actor = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            hasExplicitTarget = true;
            break;
        }
    }
    if (!hasExplicitTarget) {
        result.actor = ctx.actor;
        result.widget = ctx.widget;
    }
    auto any = [](StargraphBehavior&) { return true; };
    if (result.actor) result.owner = FindStargraphLevel(result.actor->GetBehavior(), any);
    else if (result.widget) result.owner = FindStargraphLevel(result.widget->GetBehavior(), any);
    return result;
}

static float ReadDuration(Node& node) {
    float duration = 1.0f;
    for (const Pin& p : node.inputs) {
        if (p.name == "Duration" && !p.defaultValue.empty()) duration = p.defaultValue.AsFloat();
    }
    return duration;
}

void RegisterTimerNodes() {
    NodeTemplate delay;
    delay.type = "Delay";
    delay.category = "Timers";
    delay.latent = true;
    delay.moduleName = "Stargraph";
    delay.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Duration", PinType::Float, true, false, 0, "1.0"});
        node->outputs.push_back({"Completed", PinType::Exec, false, true});
    };
    delay.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        StargraphBehavior* owner = ResolveOwner(ctx, graph);
        if (!owner) return;
        if (TimerManager::Get().IsNodeTimerActive(owner, &node)) return;
        TimerManager::Get().StartNodeTimer(owner, graph, ctx.actor, ctx.widget, &node, "Completed", ReadDuration(node));
    };
    NodeRegistry::Get().RegisterNode(delay);

    NodeTemplate retriggerableDelay;
    retriggerableDelay.type = "Retriggerable_Delay";
    retriggerableDelay.category = "Timers";
    retriggerableDelay.latent = true;
    retriggerableDelay.moduleName = "Stargraph";
    retriggerableDelay.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Duration", PinType::Float, true, false, 0, "1.0"});
        node->outputs.push_back({"Completed", PinType::Exec, false, true});
    };
    retriggerableDelay.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        StargraphBehavior* owner = ResolveOwner(ctx, graph);
        if (!owner) return;
        TimerManager::Get().CancelNodeTimers(owner, &node);
        TimerManager::Get().StartNodeTimer(owner, graph, ctx.actor, ctx.widget, &node, "Completed", ReadDuration(node));
    };
    NodeRegistry::Get().RegisterNode(retriggerableDelay);

    NodeTemplate stackableDelay;
    stackableDelay.type = "Stackable_Delay";
    stackableDelay.category = "Timers";
    stackableDelay.latent = true;
    stackableDelay.moduleName = "Stargraph";
    stackableDelay.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Duration", PinType::Float, true, false, 0, "1.0"});
        node->outputs.push_back({"Completed", PinType::Exec, false, true});
    };
    stackableDelay.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        StargraphBehavior* owner = ResolveOwner(ctx, graph);
        if (!owner) return;
        TimerManager::Get().StartNodeTimer(owner, graph, ctx.actor, ctx.widget, &node, "Completed", ReadDuration(node));
    };
    NodeRegistry::Get().RegisterNode(stackableDelay);

    NodeTemplate delayNextFrame;
    delayNextFrame.type = "Delay_Until_Next_Frame";
    delayNextFrame.category = "Timers";
    delayNextFrame.latent = true;
    delayNextFrame.moduleName = "Stargraph";
    delayNextFrame.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->outputs.push_back({"Completed", PinType::Exec, false, true});
    };
    delayNextFrame.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        StargraphBehavior* owner = ResolveOwner(ctx, graph);
        if (!owner) return;
        TimerManager::Get().StartNodeTimer(owner, graph, ctx.actor, ctx.widget, &node, "Completed", ctx.deltaTime);
    };
    NodeRegistry::Get().RegisterNode(delayNextFrame);

    NodeTemplate timerByName;
    timerByName.type = "Timer_By_Function_Name";
    timerByName.category = "Timers";
    timerByName.moduleName = "Stargraph";
    timerByName.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->inputs.push_back({"Rate", PinType::Float, true, false, 0, "1.0"});
        node->inputs.push_back({"Loop", PinType::Boolean, true, false, 0, "false"});
        node->inputs.push_back({"Limit to Frame Rate", PinType::Boolean, true, false, 0, "false"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    timerByName.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ResolvedTimerTarget target = ResolveTimerTarget(node, ctx);
        if (!target.owner) return;

        std::string functionName;
        float rate = 1.0f;
        bool loop = false;
        bool limitToFrameRate = false;
        for (const Pin& p : node.inputs) {
            if (p.name == "Function Name") functionName = p.defaultValue;
            else if (p.name == "Rate" && !p.defaultValue.empty()) rate = p.defaultValue.AsFloat();
            else if (p.name == "Loop") loop = (p.defaultValue == "true");
            else if (p.name == "Limit to Frame Rate") limitToFrameRate = (p.defaultValue == "true");
        }
        if (functionName.empty()) return;

        TimerManager::Get().StartNamedTimer(target.owner, target.actor, target.widget, functionName, rate, loop, limitToFrameRate);
    };
    NodeRegistry::Get().RegisterNode(timerByName);

    NodeTemplate timerState;
    timerState.type = "Get_Timer_By_Function_Name";
    timerState.category = "Timers";
    timerState.moduleName = "Stargraph";
    timerState.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Active", PinType::Boolean, false, true});
        node->outputs.push_back({"Time Remaining", PinType::Float, false, true});
    };
    timerState.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ResolvedTimerTarget target = ResolveTimerTarget(node, ctx);
        std::string name;
        for (const Pin& p : node.inputs) if (p.name == "Function Name") name = p.defaultValue;
        const bool active = target.owner && TimerManager::Get().IsNamedTimerActive(target.owner, name);
        const float remaining = target.owner ? TimerManager::Get().NamedTimerRemaining(target.owner, name) : 0.0f;
        for (Pin& p : node.outputs) {
            if (p.name == "Active") p.defaultValue = active ? "true" : "false";
            else if (p.name == "Time Remaining") p.defaultValue = std::to_string(remaining);
        }
    };
    NodeRegistry::Get().RegisterNode(timerState);

    NodeTemplate pauseTimer;
    pauseTimer.type = "Pause_Timer_By_Function_Name";
    pauseTimer.category = "Timers";
    pauseTimer.moduleName = "Stargraph";
    pauseTimer.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    pauseTimer.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ResolvedTimerTarget target = ResolveTimerTarget(node, ctx);
        if (!target.owner) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Function Name") TimerManager::Get().PauseNamedTimer(target.owner, p.defaultValue);
        }
    };
    NodeRegistry::Get().RegisterNode(pauseTimer);

    NodeTemplate resumeTimer;
    resumeTimer.type = "Resume_Timer_By_Function_Name";
    resumeTimer.category = "Timers";
    resumeTimer.moduleName = "Stargraph";
    resumeTimer.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    resumeTimer.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ResolvedTimerTarget target = ResolveTimerTarget(node, ctx);
        if (!target.owner) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Function Name") TimerManager::Get().ResumeNamedTimer(target.owner, p.defaultValue);
        }
    };
    NodeRegistry::Get().RegisterNode(resumeTimer);

    NodeTemplate clearTimer;
    clearTimer.type = "Clear_Timer_By_Function_Name";
    clearTimer.category = "Timers";
    clearTimer.moduleName = "Stargraph";
    clearTimer.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    clearTimer.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ResolvedTimerTarget target = ResolveTimerTarget(node, ctx);
        if (!target.owner) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Function Name") TimerManager::Get().ClearNamedTimer(target.owner, p.defaultValue);
        }
    };
    NodeRegistry::Get().RegisterNode(clearTimer);
}