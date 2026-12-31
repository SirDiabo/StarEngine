#include "Runtime/World.h"
#include "Nodes_Variables.h"
#include "NodeRegistry.h"
#include "Runtime/Networking/NetworkBackend.h"
#include "Runtime/Actor.h"
#include "StargraphBehavior.h"
#include "ObjectPinRef.h"
#include "StargraphArray.h"

static Stargraph* ResolveVariableGraph(Node& node, Stargraph& graph, ExecutionContext& ctx) {
    for (const Pin& p : node.inputs) {
        if (p.name == "Target" && !p.defaultValue.empty()) {
            Actor* target = ObjectPinRef::ResolveMemberTarget(node, p.defaultValue, ctx);
            if (!target) return nullptr;
            if (target == ctx.actor) return &graph;
            auto* behavior = dynamic_cast<StargraphBehavior*>(target->GetBehavior());
            return behavior ? &behavior->GetGraph() : nullptr;
        }
    }
    return &graph;
}

bool IsReadOnlyTarget(Node& node, ExecutionContext& ctx) {
    Actor* actor = ctx.actor;
    for (const Pin& p : node.inputs) {
        if (p.name == "Target" && !p.defaultValue.empty()) actor = ObjectPinRef::ResolveMemberTarget(node, p.defaultValue, ctx);
    }
    if (actor == ctx.actor || !World::Get().IsHostOnlyCopy(actor)) return false;
    TraceLog(LOG_WARNING, "Networking: the variable was not changed, only the host can set the game mode");
    return true;
}

static bool BehaviorVariable(Node& node, ExecutionContext& ctx, const std::string* setValue, std::string* getValue, void*) {
    std::string varName;
    Actor* actor = ctx.actor;
    for (const Pin& p : node.inputs) {
        if (p.name == "Variable_Name") varName = p.defaultValue;
        if (p.name == "Target" && !p.defaultValue.empty()) actor = ObjectPinRef::ResolveMemberTarget(node, p.defaultValue, ctx);
    }
    if (!actor || varName.empty() || !actor->GetBehavior()) return false;
    ActorBehavior* behavior = actor->GetBehavior();
    if (setValue) {
        ReplicationMode mode;
        if (behavior->FindReplicatedVariable(varName, mode) && mode == ReplicationMode::ServerOnly && !NetworkBackendRegistry::Get().HasAuthority()) return false;
        std::vector<std::string> current;
        if (behavior->GetActorArray(varName, current)) return behavior->SetActorArray(varName, StarArray::Decode(*setValue));
        return behavior->SetActorVariable(varName, *setValue);
    }
    std::vector<std::string> items;
    if (getValue && behavior->GetActorArray(varName, items)) {
        *getValue = StarArray::Encode(items);
        return true;
    }
    return getValue && behavior->GetActorVariable(varName, *getValue);
}

void SetBehaviorArray(Node& node, ExecutionContext& ctx, const std::vector<std::string>& items) {
    const std::string encoded = StarArray::Encode(items);
    BehaviorVariable(node, ctx, &encoded, nullptr, nullptr);
}

Variable* ResolveVariableForNode(Node& node, Stargraph& graph, ExecutionContext& ctx) {
    std::string varName;
    for (const Pin& p : node.inputs) {
        if (p.name == "Variable_Name") { varName = p.defaultValue; break; }
    }
    Stargraph* targetGraph = ResolveVariableGraph(node, graph, ctx);
    if (!targetGraph) return nullptr;
    Variable* v = targetGraph->FindVariable(varName);
    if (!v && targetGraph == &graph && ctx.rootGraph && ctx.rootGraph != &graph) {
        v = ctx.rootGraph->FindVariable(varName);
    }
    return v;
}

void RegisterVariableNodes() {
    NodeTemplate getVar;
    getVar.type = "Get_Variable";
    getVar.category = "Variables";
    getVar.moduleName = "Stargraph";
    getVar.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Variable_Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Value", PinType::Float, false, true});
    };
    getVar.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Variable* v = ResolveVariableForNode(node, graph, ctx);
        std::string value;
        if (v) value = v->value;
        else if (!BehaviorVariable(node, ctx, nullptr, &value, nullptr)) return;
        for (Pin& p : node.outputs) {
            if (p.name == "Value") { p.defaultValue = value; break; }
        }
    };
    NodeRegistry::Get().RegisterNode(getVar);

    NodeTemplate setVar;
    setVar.type = "Set_Variable";
    setVar.category = "Variables";
    setVar.moduleName = "Stargraph";
    setVar.createPins = [](Node* node) {
        node->inputs.push_back({"In",            PinType::Exec,   true,  false});
        node->inputs.push_back({"Target",        PinType::Object, true,  false, 0, "", false, "Actor"});
        node->inputs.push_back({"Variable_Name", PinType::String, true,  false, 0, ""});
        node->inputs.push_back({"Value",         PinType::Float,  true,  false, 0, "0.0"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setVar.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string value;
        for (const Pin& p : node.inputs) {
            if (p.name == "Value") value = p.defaultValue;
        }
        if (IsReadOnlyTarget(node, ctx)) return;
        Variable* v = ResolveVariableForNode(node, graph, ctx);
        if (v) {
            if (v->replication == ReplicationMode::ServerOnly && !NetworkBackendRegistry::Get().HasAuthority()) return;
            v->value = value;
            return;
        }
        BehaviorVariable(node, ctx, &value, nullptr, nullptr);
    };
    NodeRegistry::Get().RegisterNode(setVar);
}
