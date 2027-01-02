#include "ScriptApiNodes.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Core/ScriptApi.h"
#include "Core/Widgets/Widget.h"
#include "GraphExecutor.h"
#include "NodeRegistry.h"
#include "ObjectPinRef.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorAsset.h"
#include "Runtime/Components/WidgetComponent.h"
#include "Runtime/ScriptHost.h"
#include "Runtime/World.h"
#include "StargraphInterface.h"
#include "StargraphLevels.h"
#include "TimerManager.h"
#include <algorithm>

namespace {

constexpr size_t kMaxPending = 64;
constexpr const char* kInterface = "Stargraph";

struct Pending {
    std::string channel;
    Actor* actor = nullptr;
    Widget* widget = nullptr;
    Node* node = nullptr;
    const Stargraph* graph = nullptr;
    std::string function;
    std::vector<std::string> outputs;
};

std::vector<Pending> pending;

PinType PinTypeOf(SigKind kind) {
    switch (kind) {
    case SigKind::Bool: return PinType::Boolean;
    case SigKind::Int: return PinType::Integer;
    case SigKind::Float: return PinType::Float;
    case SigKind::String: return PinType::String;
    case SigKind::Vec3: return PinType::Vec3;
    case SigKind::Rotator: return PinType::Rotator;
    case SigKind::Object: return PinType::Object;
    default: return PinType::None;
    }
}

Pin MakePin(const ScriptApi::Field& field, bool isOutput) {
    Pin pin;
    pin.name = field.pin;
    pin.type = field.type.isArray ? PinType::Array : PinTypeOf(field.type.kind);
    if (field.type.isArray) pin.elementType = PinTypeOf(field.type.kind);
    pin.objectKind = field.type.objectKind;
    pin.isInput = !isOutput;
    pin.isOutput = isOutput;
    pin.defaultValue = field.def;
    return pin;
}

Pin ExecPin(const char* name, bool isOutput) {
    Pin pin;
    pin.name = name;
    pin.type = PinType::Exec;
    pin.isInput = !isOutput;
    pin.isOutput = isOutput;
    return pin;
}

void SetOutput(Node& node, const std::string& name, const std::string& value) {
    for (Pin& pin : node.outputs) {
        if (pin.name == name) pin.defaultValue = value;
    }
}

bool WidgetAlive(Widget* widget) {
    for (const auto& actor : World::Get().GetActors()) {
        for (Component* component : actor->GetComponents()) {
            WidgetComponent* holder = dynamic_cast<WidgetComponent*>(component);
            if (holder && holder->GetWidget() == widget) return true;
        }
    }
    return false;
}

template <class Match>
StargraphBehavior* OwnerOf(Actor* actor, Widget* widget, Match match) {
    if (actor) return World::Get().IsActorValid(actor) ? FindStargraphLevel(actor->GetBehavior(), match) : nullptr;
    if (widget) return WidgetAlive(widget) ? FindStargraphLevel(widget->GetBehavior(), match) : nullptr;
    return nullptr;
}

bool Describe(Node& node, Stargraph& graph, ExecutionContext& ctx, Pending& out) {
    StargraphBehavior* owner = OwnerOf(ctx.actor, ctx.widget, [&](StargraphBehavior& level) { return StargraphOwnsGraph(level, graph); });
    if (!owner) return false;
    out.actor = ctx.actor;
    out.widget = ctx.widget;
    out.node = &node;
    out.graph = &owner->GetGraph();
    for (const FunctionDef& function : owner->GetGraph().GetFunctions()) {
        if (&function.graph == &graph) out.function = function.name;
    }
    return true;
}

void Fire(const Pending& request, const std::string& error, const std::vector<ScriptApi::Value>& values) {
    StargraphBehavior* owner = OwnerOf(request.actor, request.widget,
                                       [&](StargraphBehavior& level) { return &level.GetGraph() == request.graph; });
    if (!owner) return;
    Stargraph* graph = &owner->GetGraph();
    if (!request.function.empty()) {
        FunctionDef* function = graph->FindFunction(request.function);
        if (!function) return;
        graph = &function->graph;
    }
    if (std::none_of(graph->GetNodes().begin(), graph->GetNodes().end(),
                     [&](const Node& candidate) { return &candidate == request.node; })) return;
    SetOutput(*request.node, "Error", error);
    for (size_t i = 0; i < request.outputs.size(); i++) {
        SetOutput(*request.node, request.outputs[i], error.empty() && i < values.size() ? values[i].Text() : std::string());
    }
    TimerManager::Get().StartNodeTimer(owner, *graph, request.actor, request.widget, request.node,
                                       error.empty() ? "On Success" : "On Failed", 0.0f);
}

ScriptApi::Call ReadCall(const ScriptApi::Function& function, Node& node, ExecutionContext& ctx) {
    ScriptApi::Call call;
    call.self = ctx.actor;
    call.widget = ctx.widget;
    for (const ScriptApi::Field& field : function.params) {
        std::string text = field.def;
        for (const Pin& pin : node.inputs) {
            if (pin.name == field.pin) text = pin.defaultValue;
        }
        if (field.type.kind != SigKind::Object) {
            call.args.push_back(ScriptApi::Value::FromText(field.type.kind, text));
            continue;
        }
        Actor* target = text.empty() ? nullptr : ObjectPinRef::ResolveAs<Actor>(node, text, field.type.objectKind.empty() ? "Actor" : field.type.objectKind.c_str(), ctx);
        call.args.push_back(ScriptApi::Value::Object(target ? target->GetObjectId() : 0u, field.type.objectKind));
    }
    return call;
}

void Execute(const ScriptApi::Function& function, Node& node, Stargraph& graph, ExecutionContext& ctx) {
    const bool latent = function.flow == ScriptApi::Flow::Latent;
    if (latent) {
        if (!GraphExecutor::EnteredViaPin(node, ctx, "In")) return;
        for (const ScriptApi::Field& field : function.completion) SetOutput(node, field.pin, std::string());
    }
    const ScriptApi::Result result = function.call(ReadCall(function, node, ctx));
    for (size_t i = 0; i < function.returns.size(); i++) {
        SetOutput(node, function.returns[i].pin, i < result.values.size() ? result.values[i].Text() : function.returns[i].def);
    }
    if (!latent) return;

    SetOutput(node, "Started", result.error.empty() ? "true" : "false");
    SetOutput(node, "Error", result.error);
    Pending request;
    request.channel = function.channel;
    for (const ScriptApi::Field& field : function.completion) request.outputs.push_back(field.pin);
    if (!Describe(node, graph, ctx, request)) return;
    if (!result.error.empty()) {
        Fire(request, result.error, {});
        return;
    }
    if (pending.size() >= kMaxPending) pending.erase(pending.begin());
    pending.push_back(request);
}

NodeTemplate FunctionTemplate(const ScriptApi::Library& library, const ScriptApi::Function& function) {
    NodeTemplate node;
    node.type = function.names.node;
    node.category = library.category;
    node.moduleName = library.moduleName;
    node.description = function.description;
    node.latent = function.flow == ScriptApi::Flow::Latent;
    const ScriptApi::Function definition = function;
    node.createPins = [definition](Node* created) {
        if (definition.flow != ScriptApi::Flow::Pure) created->inputs.push_back(ExecPin("In", false));
        for (const ScriptApi::Field& field : definition.params) created->inputs.push_back(MakePin(field, false));
        if (definition.flow != ScriptApi::Flow::Pure) created->outputs.push_back(ExecPin("Out", true));
        if (definition.flow == ScriptApi::Flow::Latent) {
            created->outputs.push_back(ExecPin("On Success", true));
            created->outputs.push_back(ExecPin("On Failed", true));
            created->outputs.push_back(MakePin({ "Started", { SigKind::Bool }, "false" }, true));
            created->outputs.push_back(MakePin({ "Error", { SigKind::String } }, true));
        }
        for (const ScriptApi::Field& field : definition.returns) created->outputs.push_back(MakePin(field, true));
        for (const ScriptApi::Field& field : definition.completion) created->outputs.push_back(MakePin(field, true));
    };
    node.execute = [definition](Node& executed, Stargraph& graph, ExecutionContext& ctx) {
        Execute(definition, executed, graph, ctx);
    };
    return node;
}

NodeTemplate EventTemplate(const ScriptApi::Library& library, const ScriptApi::Event& event) {
    NodeTemplate node;
    node.type = event.names.node;
    node.category = library.category;
    node.moduleName = library.moduleName;
    node.description = event.description;
    node.isEvent = true;
    const std::vector<ScriptApi::Field> fields = event.params;
    node.createPins = [fields](Node* created) {
        created->outputs.push_back(ExecPin("Out", true));
        for (const ScriptApi::Field& field : fields) created->outputs.push_back(MakePin(field, true));
    };
    return node;
}

void Added(const ScriptApi::Library& library) {
    ScriptApi::Registry& api = ScriptApi::Registry::Get();
    NodeRegistry& nodes = NodeRegistry::Get();
    auto generate = [&](const ScriptApi::Names& names, const std::vector<ScriptApi::Surface>& surfaces, const NodeTemplate& node) {
        if (ScriptApi::IsTaken(surfaces, kInterface, ScriptApi::Take::Hide)) return;
        if (!ScriptApi::IsTaken(surfaces, kInterface, ScriptApi::Take::Replace)) nodes.RegisterNode(node);
        if (nodes.GetTemplate(names.node)) api.MarkBound(kInterface, names.script);
    };
    for (const ScriptApi::Function& function : library.functions) {
        generate(function.names, function.surfaces, FunctionTemplate(library, function));
    }
    for (const ScriptApi::Event& event : library.events) generate(event.names, event.surfaces, EventTemplate(library, event));
}

void Removed(const ScriptApi::Library& library) {
    for (const ScriptApi::Function& function : library.functions) {
        pending.erase(std::remove_if(pending.begin(), pending.end(),
                                     [&](const Pending& request) { return request.channel == function.channel; }), pending.end());
    }
}

void Completed(const std::string& channel, const std::string& error, const std::vector<ScriptApi::Value>& values) {
    std::vector<Pending> due;
    for (auto it = pending.begin(); it != pending.end();) {
        if (it->channel == channel) {
            due.push_back(*it);
            it = pending.erase(it);
        } else {
            ++it;
        }
    }
    for (const Pending& request : due) Fire(request, error, values);
}

void RunEvent(Actor* actor, Widget* widget, const ScriptApi::Event& event, const std::vector<ScriptApi::Value>& values) {
    auto handles = [&](StargraphBehavior& level) { return !level.GetGraph().GetNodesOfType(event.names.node).empty(); };
    StargraphBehavior* owner = actor ? FindStargraphLevel(actor->GetBehavior(), handles)
                                     : widget ? FindStargraphLevel(widget->GetBehavior(), handles) : nullptr;
    if (!owner) return;
    Stargraph& graph = owner->GetGraph();
    for (Node* node : graph.GetNodesOfType(event.names.node)) {
        for (size_t i = 0; i < event.params.size() && i < values.size(); i++) SetOutput(*node, event.params[i].pin, values[i].Text());
    }
    ExecutionContext ctx;
    ctx.actor = actor;
    ctx.widget = widget;
    ctx.deltaTime = 0.0f;
    GraphExecutor::Run(graph, event.names.node, ctx);
}

std::unique_ptr<ActorAssetData> BuildRecord(const ScriptApi::DataType& type) {
    if (!ProgrammingInterfaceRegistry::Get().Find(kInterface)) return nullptr;
    auto content = new StargraphBehaviorContent();
    content->graph.parentClass = "Actor";
    for (const ScriptApi::Field& field : type.fields) {
        Variable variable;
        variable.name = field.pin;
        variable.type = PinTypeOf(field.type.kind);
        variable.value = field.def;
        variable.defaultValue = field.def;
        content->graph.AddVariable(variable);
    }
    auto data = std::make_unique<ActorAssetData>();
    data->assetName = type.name;
    data->parentClass = "Actor";
    data->programmingInterface = kInterface;
    data->behaviorContent = content;
    return data;
}

}

void RegisterScriptApiNodes() {
    ScriptHost::SetRecordBuilder(BuildRecord);
    ScriptApi::Registry::Get().Listen(kInterface, { Added, Removed, Completed, RunEvent });
}
