#include "StargraphBehavior.h"
#include "StargraphArray.h"
#include "Runtime/EngineClasses.h"
#include "GraphExecutor.h"
#include "NodeRegistry.h"
#include "ObjectEvents.h"
#include "Core/Profiler.h"
#include "Runtime/Actor.h"
#include "Runtime/Components/Component.h"
#include "TimerManager.h"
#include "Core/Widgets/Widget.h"
#include "Core/Widgets/WidgetElement.h"
#include <cstdlib>
#include <utility>

StargraphBehavior::StargraphBehavior(Stargraph graph) : graph(std::move(graph)) {
    this->graph.SyncArrayVariables();
    this->graph.CaptureVariableDefaults();
}

StargraphBehavior::~StargraphBehavior() {
    TimerManager::Get().ClearAllTimersForOwner(this);
}

void StargraphBehavior::OnBeginPlay(Actor* owner) {
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, "Event_BeginPlay", ctx);
}

void StargraphBehavior::OnTick(Actor* owner, float deltaTime) {
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = deltaTime;
    GraphExecutor::Run(graph, "Event_Tick", ctx);
}

void StargraphBehavior::OnEndPlay(Actor* owner) {
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, "Event_EndPlay", ctx);
}

void StargraphBehavior::OnCustomEvent(Actor* owner, const std::string& eventName,
                                       const std::vector<std::pair<std::string, std::string>>& params) {
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::RunCustomEvent(graph, eventName, ctx, params);
}

void StargraphBehavior::OnCustomEvent(Widget* owner, const std::string& eventName,
                                       const std::vector<std::pair<std::string, std::string>>& params) {
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::RunCustomEvent(graph, eventName, ctx, params);
}

namespace {

WidgetBehavior::CallParams MapPositionalParams(const WidgetBehavior::CallParams& params, const std::vector<Pin>& pins) {
    std::vector<std::string> dataNames;
    for (const Pin& p : pins) {
        if (p.type != PinType::Exec) dataNames.push_back(p.name);
    }
    WidgetBehavior::CallParams mapped;
    for (const auto& param : params) {
        const std::string& key = param.first;
        bool positional = key.size() >= 2 && key[0] == 'p';
        for (size_t i = 1; positional && i < key.size(); i++) positional = key[i] >= '0' && key[i] <= '9';
        if (positional) {
            size_t index = (size_t)atoi(key.c_str() + 1);
            if (index < dataNames.size()) { mapped.emplace_back(dataNames[index], param.second); continue; }
        }
        mapped.push_back(param);
    }
    return mapped;
}

}

bool StargraphBehavior::CallWidgetEvent(Widget* owner, const std::string& eventName, const CallParams& params) {
    Node* eventNode = graph.FindCustomEventByName(eventName);
    if (!eventNode) return false;
    OnCustomEvent(owner, eventName, MapPositionalParams(params, eventNode->outputs));
    return true;
}

bool StargraphBehavior::CallWidgetFunction(Widget* owner, const std::string& functionName, const CallParams& args, std::string& result) {
    static int depth = 0;
    if (depth >= 64) return false;
    struct DepthScope { DepthScope() { depth++; } ~DepthScope() { depth--; } } scope;
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = 0.0f;
    ctx.rootGraph = &graph;
    std::vector<std::pair<std::string, std::string>> results;
    FunctionDef* function = graph.FindFunction(functionName);
    if (!function) return false;
    Node* entry = function->graph.FindNodeByType("Function_Entry");
    if (!entry) return false;
    if (!GraphExecutor::RunFunction(graph, functionName, ctx, MapPositionalParams(args, entry->outputs), results)) return false;
    result = results.empty() ? std::string() : results[0].second;
    return true;
}

bool StargraphBehavior::SetWidgetVariable(Widget*, const std::string& name, const std::string& value) {
    for (Variable& v : graph.GetVariables()) {
        if (v.name == name) { v.value = value; return true; }
    }
    return false;
}

bool StargraphBehavior::GetWidgetVariable(Widget*, const std::string& name, std::string& value) {
    for (const Variable& v : graph.GetVariables()) {
        if (v.name == name) { value = v.value; return true; }
    }
    return false;
}

void StargraphBehavior::OnDestroyed(Actor* owner) {
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, "Event_Destroyed", ctx);
}

void StargraphBehavior::CollectSavableVariables(std::vector<SavableVariable>& out) {
    for (const Variable& v : graph.GetVariables()) {
        if (v.saveFile.empty()) continue;
        SavableVariable saved;
        saved.name = v.name;
        saved.saveFile = v.saveFile;
        saved.isArray = v.isArray;
        saved.value = v.value;
        saved.arrayValues = v.arrayValues;
        out.push_back(std::move(saved));
    }
}

void StargraphBehavior::ApplySavedVariable(const SavableVariable& saved) {
    Variable* var = graph.FindVariable(saved.name);
    if (!var) return;
    if (saved.isArray && var->isArray) var->arrayValues = saved.arrayValues;
    else if (!saved.isArray && !var->isArray) var->value = saved.value;
}

bool StargraphBehavior::DefinesEvent(const std::string& eventName) const {
    const char* lifecycle = nullptr;
    if (eventName == "BeginPlay") lifecycle = "Event_BeginPlay";
    else if (eventName == "Tick") lifecycle = "Event_Tick";
    else if (eventName == "EndPlay") lifecycle = "Event_EndPlay";
    else if (eventName == "Destroyed") lifecycle = "Event_Destroyed";
    for (const Node& node : graph.GetNodes()) {
        if (lifecycle) {
            if (node.type == lifecycle) return true;
        } else if ((node.type == "Custom_Event" && node.title == eventName)
                   || (EngineClasses::IsEngineEvent(eventName) && node.type == "Event_" + eventName)) {
            return true;
        }
    }
    return false;
}

bool StargraphBehavior::CallActorFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) {
    std::vector<std::pair<std::string, std::string>> results;
    if (!CallActorFunctionMulti(owner, name, args, results)) return false;
    result = results.empty() ? std::string() : results[0].second;
    return true;
}

bool StargraphBehavior::CallActorFunctionMulti(Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                               std::vector<std::pair<std::string, std::string>>& results) {
    static int depth = 0;
    if (depth >= 64) return false;
    struct DepthScope { DepthScope() { depth++; } ~DepthScope() { depth--; } } scope;
    FunctionDef* function = graph.FindFunction(name);
    if (!function) return false;
    Node* entry = function->graph.FindNodeByType("Function_Entry");
    if (!entry) return false;
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    ctx.rootGraph = &graph;
    return GraphExecutor::RunFunction(graph, name, ctx, MapPositionalParams(args, entry->outputs), results);
}

bool StargraphBehavior::DefinesFunction(const std::string& name) const {
    for (const auto& function : graph.GetFunctions()) {
        if (function.name == name) return true;
    }
    return false;
}

bool StargraphBehavior::GetActorArray(const std::string& name, std::vector<std::string>& values) {
    const Variable* variable = graph.FindVariable(name);
    if (!variable || !variable->isArray) return false;
    values = StarArray::Decode(variable->value);
    return true;
}

bool StargraphBehavior::SetActorArray(const std::string& name, const std::vector<std::string>& values) {
    Variable* variable = graph.FindVariable(name);
    if (!variable || !variable->isArray) return false;
    variable->arrayValues = values;
    variable->value = StarArray::Encode(values);
    return true;
}

bool StargraphBehavior::GetActorVariable(const std::string& name, std::string& value) {
    const Variable* variable = graph.FindVariable(name);
    if (!variable) return false;
    value = variable->value;
    return true;
}

bool StargraphBehavior::SetActorVariable(const std::string& name, const std::string& newValue) {
    Variable* variable = graph.FindVariable(name);
    if (!variable) return false;
    variable->value = newValue;
    return true;
}

void StargraphBehavior::ApplyExposedVariable(const SpawnVariable& value) {
    Variable* var = graph.FindVariable(value.name);
    if (!var || !var->exposeOnSpawn) return;
    if (value.isArray && var->isArray) var->arrayValues = value.arrayValues;
    else if (!value.isArray && !var->isArray) var->value = value.value;
}

void StargraphBehavior::ApplyExposedVariable(const SavableVariable& value) {
    Variable* var = graph.FindVariable(value.name);
    if (!var || !var->exposeOnSpawn) return;
    if (value.isArray && var->isArray) var->arrayValues = value.arrayValues;
    else if (!value.isArray && !var->isArray) var->value = value.value;
}

void StargraphBehavior::VisitReplicatedVariables(const ReplicatedVariableVisitor& visitor) {
    for (const Variable& var : graph.GetVariables()) visitor(var.name, var.value, var.replication);
}

bool StargraphBehavior::FindReplicatedVariable(const std::string& name, ReplicationMode& outMode) {
    for (const Variable& var : graph.GetVariables()) {
        if (var.name != name) continue;
        outMode = var.replication;
        return true;
    }
    return false;
}

void StargraphBehavior::SetReplicatedVariable(const std::string& name, const std::string& value) {
    for (Variable& var : graph.GetVariables()) {
        if (var.name != name) continue;
        var.value = value;
        return;
    }
}

bool StargraphBehavior::FindEventReplication(const std::string& eventName, ReplicationMode& outMode) {
    Node* eventNode = graph.FindCustomEventByName(eventName);
    if (!eventNode) return false;
    outMode = eventNode->eventReplication;
    return true;
}

bool StargraphBehavior::IsEventUnreliable(const std::string& eventName) {
    Node* eventNode = graph.FindCustomEventByName(eventName);
    return eventNode && eventNode->eventUnreliable;
}

bool StargraphBehavior::IsEventAnyone(const std::string& eventName) {
    const Node* eventNode = graph.FindCustomEventByName(eventName);
    return eventNode && eventNode->eventAnyone;
}

bool StargraphBehavior::HasNetworkMembers() {
    for (const Variable& var : graph.GetVariables()) {
        if (var.replication == ReplicationMode::Replicated) return true;
    }
    for (const Node& node : graph.GetNodes()) {
        if (node.type == "Custom_Event" && IsEventMode(node.eventReplication)) return true;
    }
    return false;
}

std::vector<EventParamKind> StargraphBehavior::DescribeEventParams(const std::string& eventName,
                                                                   const std::vector<std::pair<std::string, std::string>>& params) {
    std::vector<EventParamKind> kinds(params.size(), EventParamKind::Value);
    const Node* eventNode = graph.FindCustomEventByName(eventName);
    if (!eventNode) return kinds;
    for (size_t n = 0; n < params.size(); n++) {
        for (const Pin& pin : eventNode->outputs) {
            if (pin.name != params[n].first) continue;
            if (pin.type == PinType::Object) kinds[n] = EventParamKind::Object;
            else if (pin.type == PinType::Array && pin.elementType == PinType::Object) kinds[n] = EventParamKind::ObjectList;
            break;
        }
    }
    return kinds;
}

void StargraphBehavior::OnConstruct(Widget* owner) {
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, "Widget_Event_Construct", ctx);
}

void StargraphBehavior::OnTick(Widget* owner, float deltaTime) {
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = deltaTime;
    GraphExecutor::Run(graph, "Widget_Event_Tick", ctx);
}

void StargraphBehavior::OnDestruct(Widget* owner) {
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, "Widget_Event_Destruct", ctx);
}

void StargraphBehavior::OnElementEvent(Widget* owner, WidgetElement* target, const std::string& eventName) {
    if (!target) return;
    ExecutionContext ctx;
    ctx.widget = owner;
    ctx.deltaTime = 0.0f;
    ctx.rootGraph = &graph;
    const std::string className = target->GetClassName();
    const std::string& objectName = target->GetName();
    const bool hasObjectName = !objectName.empty() && objectName != "Object";
    for (Node& node : const_cast<std::deque<Node>&>(graph.GetNodes())) {
        const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(node.type);
        if (!tmpl) continue;
        const bool isLegacy = node.type == "Widget_Element_Event";
        if (!isLegacy && tmpl->boundElementClass != className) continue;
        std::string elementName;
        for (const Pin& p : node.inputs) if (p.name == "Element") elementName = p.defaultValue;
        if (elementName.empty()) continue;
        if (elementName != target->elementId && !(hasObjectName && elementName == objectName)) continue;
        PROFILE_SCOPE_DYN("Widget Event: " + target->elementId + " " + eventName);
        GraphExecutor::RunFromPin(graph, &node, ctx, eventName);
    }
}

void StargraphBehavior::OnComponentEvent(Actor* owner, Component* component, const std::string& eventName,
                                          const std::vector<std::pair<std::string, std::string>>& params) {
    if (!owner || !component) return;
    ExecutionContext ctx;
    ctx.actor = owner;
    ctx.deltaTime = 0.0f;
    ctx.rootGraph = &graph;
    const std::string componentType = component->GetClassName();
    for (Node& node : const_cast<std::deque<Node>&>(graph.GetNodes())) {
        const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(node.type);
        if (!tmpl || tmpl->boundComponentEvent != eventName || tmpl->boundComponentType != componentType) continue;
        GraphExecutor::PropagateDataPins(graph, &node, ctx);
        if (!ObjectEvents::NodeTargetsComponent(node, owner, component, componentType, ctx)) continue;
        for (const auto& param : params) {
            for (Pin& p : node.outputs) {
                if (p.name == param.first) { p.defaultValue = param.second; break; }
            }
        }
        PROFILE_SCOPE_DYN("Component Event: " + componentType + " " + eventName);
        GraphExecutor::RunFromPin(graph, &node, ctx, "Out");
    }
}
