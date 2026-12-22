#include "Nodes_Inheritance.h"
#include "ExposedPins.h"
#include "NodeRegistry.h"
#include "StargraphBehavior.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorClassCache.h"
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
    if (!parent.empty()) {
        if (const SigEvent* event = ActorClassCache::Get().GetSignature(parent).FindEvent(name)) params = ParamsAsExposed(event->params);
    }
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
    if (!parent.empty()) {
        function = ActorClassCache::Get().GetSignature(parent).FindFunction(name);
        if (function) params = ParamsAsExposed(function->params);
    }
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
        std::string result;
        if (!chain->CallParentFunction(level, ctx.actor, PinText(node, "Function_Name"), CollectCallParams(node, FunctionFixedPins()), result)) return;
        for (Pin& pin : node.outputs) {
            if (pin.type != PinType::Exec) {
                pin.defaultValue = result;
                break;
            }
        }
    };
    NodeRegistry::Get().RegisterNode(parentFunction);
}
