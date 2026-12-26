#include <algorithm>
#include "Nodes_Inheritance.h"
#include "ExposedPins.h"
#include "NodeRegistry.h"
#include "StargraphBehavior.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/EngineClasses.h"
#include "Runtime/ChainedBehavior.h"
#include <set>

namespace {

const std::set<std::string>& EventFixedPins() {
    static const std::set<std::string> pins = { "In", "Event_Name" };
    return pins;
}

const std::set<std::string>& FunctionFixedPins() {
    static const std::set<std::string> pins = { "In", "Function_Name" };
    return pins;
}

ExposedType ToExposedType(SigKind kind) {
    switch (kind) {
        case SigKind::Bool: return ExposedType::Bool;
        case SigKind::Int: return ExposedType::Int;
        case SigKind::Float: return ExposedType::Float;
        case SigKind::Vec3: return ExposedType::Vec3;
        case SigKind::Rotator: return ExposedType::Rotator;
        case SigKind::Object: return ExposedType::Object;
        default: return ExposedType::String;
    }
}

std::vector<ExposedVariable> ParamsAsExposed(const std::vector<SigParam>& params) {
    std::vector<ExposedVariable> out;
    for (const SigParam& param : params) {
        if (param.type.kind == SigKind::Void) continue;
        ExposedVariable variable;
        variable.name = param.name;
        variable.type = ToExposedType(param.type.kind);
        variable.isArray = param.type.isArray;
        variable.objectKind = param.type.objectKind;
        out.push_back(std::move(variable));
    }
    return out;
}

std::string ParentPath(const Stargraph& graph) {
    return ActorClassCache::IsClassPath(graph.parentClass) ? graph.parentClass : std::string();
}

std::string PinText(const Node& node, const char* name) {
    for (const Pin& pin : node.inputs) {
        if (pin.name == name) return pin.defaultValue;
    }
    return std::string();
}

void NormalizeParentEvent(Stargraph& graph, Node& node) {
    const std::string parent = ParentPath(graph);
    const std::string name = PinText(node, "Event_Name");
    const std::string key = parent + "|" + name;
    if (node.normalizeKey == key) return;
    node.normalizeKey = key;
    std::vector<ExposedVariable> params;
    const SigEvent* event = parent.empty() ? nullptr : ActorClassCache::Get().GetSignature(parent).FindEvent(name);
    if (!event && name != "BeginPlay" && name != "Tick" && name != "EndPlay" && name != "Destroyed" && !EngineClasses::IsEngineEvent(name)) {
        node.normalizeKey.clear();
        return;
    }
    if (event) params = ParamsAsExposed(event->params);
    ExposedPins::Sync(graph, node, params, EventFixedPins());
}

void NormalizeParentFunction(Stargraph& graph, Node& node) {
    const std::string parent = ParentPath(graph);
    const std::string name = PinText(node, "Function_Name");
    const std::string key = parent + "|" + name;
    if (node.normalizeKey == key) return;
    node.normalizeKey = key;
    std::vector<ExposedVariable> params;
    const SigFunction* function = nullptr;
    if (!parent.empty()) function = ActorClassCache::Get().GetSignature(parent).FindFunction(name);
    if (!function) {
        node.normalizeKey.clear();
        return;
    }
    params = ParamsAsExposed(function->params);
    ExposedPins::Sync(graph, node, params, FunctionFixedPins());

    std::vector<std::string> stale;
    for (const Pin& pin : node.outputs) {
        if (pin.type == PinType::Exec) continue;
        bool wanted = false;
        if (function) {
            for (const SigParam& result : function->returns) {
                if (result.name == pin.name) wanted = true;
            }
        }
        if (!wanted) stale.push_back(pin.name);
    }
    for (const std::string& pinName : stale) graph.RemoveDynamicPin(node, true, pinName);
    if (!function) return;
    for (const SigParam& result : function->returns) {
        bool present = false;
        for (const Pin& pin : node.outputs) {
            if (pin.name == result.name) present = true;
        }
        if (present || result.type.kind == SigKind::Void) continue;
        const PinType element = result.type.kind == SigKind::Bool ? PinType::Boolean : result.type.kind == SigKind::Int ? PinType::Integer
            : result.type.kind == SigKind::Float ? PinType::Float : result.type.kind == SigKind::Vec3 ? PinType::Vec3
            : result.type.kind == SigKind::Rotator ? PinType::Rotator : result.type.kind == SigKind::Object ? PinType::Object : PinType::String;
        Pin* pin = graph.AddDynamicPin(node, true, result.name, result.type.isArray ? PinType::Array : element);
        if (!pin) continue;
        if (result.type.isArray) pin->elementType = element;
        if (element == PinType::Object) pin->objectKind = result.type.objectKind;
    }
}

ChainedBehavior* ChainOf(const ExecutionContext& ctx) {
    return ctx.actor ? dynamic_cast<ChainedBehavior*>(ctx.actor->GetBehavior()) : nullptr;
}

int OwnLevel(ChainedBehavior& chain, const ExecutionContext& ctx, const Stargraph& fallback) {
    const Stargraph* root = ctx.rootGraph ? ctx.rootGraph : &fallback;
    for (size_t i = 0; i < chain.LevelCount(); i++) {
        if (auto* level = dynamic_cast<StargraphBehavior*>(chain.LevelAt(i))) {
            if (&level->GetGraph() == root) return (int)i;
        }
    }
    return -1;
}

BehaviorCallParams CollectCallParams(const Node& node, const std::set<std::string>& fixedPins) {
    BehaviorCallParams params;
    for (const Pin& pin : node.inputs) {
        if (pin.type == PinType::Exec || fixedPins.count(pin.name)) continue;
        params.emplace_back(pin.name, pin.defaultValue);
    }
    return params;
}

}

static void SetResultPins(Node& node, const std::vector<std::pair<std::string, std::string>>& results) {
    size_t next = 0;
    for (Pin& pin : node.outputs) {
        if (pin.type == PinType::Exec) continue;
        const std::pair<std::string, std::string>* match = nullptr;
        for (const auto& result : results) {
            if (result.first == pin.name) match = &result;
        }
        if (!match && next < results.size()) match = &results[next];
        next++;
        if (match) pin.defaultValue = match->second;
    }
}

void RegisterInheritanceNodes() {
    NodeTemplate parentEvent;
    parentEvent.type = "Call_Parent_Event";
    parentEvent.category = "Inheritance";
    parentEvent.moduleName = "Stargraph";
    parentEvent.normalizePins = NormalizeParentEvent;
    parentEvent.normalizeWhileEditing = true;
    parentEvent.createPins = [](Node* node) {
        node->inputs.push_back({ "In", PinType::Exec, true, false });
        node->inputs.push_back({ "Event_Name", PinType::String, true, false, 0, "" });
        node->outputs.push_back({ "Out", PinType::Exec, false, true });
    };
    parentEvent.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ChainedBehavior* chain = ChainOf(ctx);
        if (!chain) return;
        const int level = OwnLevel(*chain, ctx, graph);
        if (level < 0) return;
        chain->CallParentEvent(level, ctx.actor, PinText(node, "Event_Name"), CollectCallParams(node, EventFixedPins()));
    };
    NodeRegistry::Get().RegisterNode(parentEvent);

    NodeTemplate parentFunction;
    parentFunction.type = "Call_Parent_Function";
    parentFunction.category = "Inheritance";
    parentFunction.moduleName = "Stargraph";
    parentFunction.normalizePins = NormalizeParentFunction;
    parentFunction.normalizeWhileEditing = true;
    parentFunction.createPins = [](Node* node) {
        node->inputs.push_back({ "In", PinType::Exec, true, false });
        node->inputs.push_back({ "Function_Name", PinType::String, true, false, 0, "" });
        node->outputs.push_back({ "Out", PinType::Exec, false, true });
    };
    parentFunction.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ChainedBehavior* chain = ChainOf(ctx);
        if (!chain) return;
        const int level = OwnLevel(*chain, ctx, graph);
        if (level < 0) return;
        std::vector<std::pair<std::string, std::string>> results;
        if (!chain->CallParentFunctionMulti(level, ctx.actor, PinText(node, "Function_Name"), CollectCallParams(node, FunctionFixedPins()), results)) return;
        SetResultPins(node, results);
    };
    NodeRegistry::Get().RegisterNode(parentFunction);
}

bool AddInheritedOverride(Stargraph& graph, const std::string& name, bool isEvent) {
    if (!ActorClassCache::IsClassPath(graph.parentClass)) return false;
    const ClassSignature signature = ActorClassCache::Get().GetSignature(graph.parentClass);

    auto pinType = [](const SigType& type) {
        switch (type.kind) {
            case SigKind::Bool: return PinType::Boolean;
            case SigKind::Int: return PinType::Integer;
            case SigKind::String: return PinType::String;
            case SigKind::Vec3: return PinType::Vec3;
            case SigKind::Rotator: return PinType::Rotator;
            case SigKind::Object: return PinType::Object;
            default: return PinType::Float;
        }
    };
    auto addPins = [&pinType](Stargraph& owner, Node& node, bool isOutput, const std::vector<SigParam>& params) {
        int index = 0;
        for (const SigParam& param : params) {
            const std::string pinName = param.name.empty() ? "Return Value " + std::to_string(++index) : param.name;
            Pin* pin = owner.AddDynamicPin(node, isOutput, pinName, param.type.isArray ? PinType::Array : pinType(param.type));
            if (param.type.isArray) pin->elementType = pinType(param.type);
            pin->objectKind = param.type.objectKind;
        }
    };
    auto wire = [](Stargraph& owner, int from, int to) {
        Link link;
        link.outputPinId = from;
        link.inputPinId = to;
        link.id = "override_" + std::to_string(from) + "_" + std::to_string(to);
        owner.AddLink(link);
    };
    auto wireByName = [&wire](Stargraph& owner, const Node& from, const Node& to) {
        for (const Pin& out : from.outputs) {
            if (out.type == PinType::Exec) continue;
            for (const Pin& in : to.inputs) {
                if (in.type != PinType::Exec && in.name == out.name) wire(owner, out.id, in.id);
            }
        }
    };
    auto parentCall = [](Stargraph& owner, const char* nodeType, const std::string& target) -> Node* {
        Node* call = owner.CreateNode(nodeType);
        if (!call || call->inputs.size() < 2) return nullptr;
        call->inputs[1].defaultValue = target;
        const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(nodeType);
        if (tmpl && tmpl->normalizePins) tmpl->normalizePins(owner, *call);
        return call;
    };

    if (isEvent) {
        const SigEvent* event = signature.FindEvent(name);
        if (!event || graph.FindCustomEventByName(name)) return false;
        float y = 0.0f;
        for (const Node& node : graph.GetNodes()) y = std::max(y, node.posY + 200.0f);
        Node* entry = graph.CreateNode("Custom_Event");
        if (!entry || entry->outputs.empty()) return false;
        entry->title = name;
        entry->eventReplication = event->replication;
        entry->posX = 0.0f;
        entry->posY = y;
        addPins(graph, *entry, true, event->params);
        Node* call = parentCall(graph, "Call_Parent_Event", name);
        if (!call) return false;
        call->posX = 320.0f;
        call->posY = y;
        wire(graph, entry->outputs[0].id, call->inputs[0].id);
        wireByName(graph, *entry, *call);
        return true;
    }

    const SigFunction* function = signature.FindFunction(name);
    if (!function || graph.FindFunction(name)) return false;
    FunctionDef* created = graph.AddFunction(name);
    Stargraph& body = created->graph;
    body.parentClass = graph.parentClass;
    created->pure = false;
    Node* entry = body.FindNodeByType("Function_Entry");
    Node* result = body.FindNodeByType("Return");
    Node* call = parentCall(body, "Call_Parent_Function", name);
    if (!entry || !result || !call || entry->outputs.empty() || result->inputs.empty() || call->outputs.empty()) return true;
    addPins(body, *entry, true, function->params);
    addPins(body, *result, false, function->returns);
    call->posX = 300.0f;
    call->posY = 120.0f;
    result->posX = 620.0f;
    wire(body, entry->outputs[0].id, call->inputs[0].id);
    wire(body, call->outputs[0].id, result->inputs[0].id);
    wireByName(body, *entry, *call);
    size_t next = 0;
    for (const Pin& out : call->outputs) {
        if (out.type == PinType::Exec) continue;
        while (next < result->inputs.size() && result->inputs[next].type == PinType::Exec) next++;
        if (next >= result->inputs.size()) break;
        wire(body, out.id, result->inputs[next++].id);
    }
    return true;
}
