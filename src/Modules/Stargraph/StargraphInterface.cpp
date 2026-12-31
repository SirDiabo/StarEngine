#include "StargraphInterface.h"
#include "StargraphBehavior.h"
#include "Runtime/WidgetBehavior.h"

#ifndef STARENGINE_GAME_BUILD
#include "Core/DockNode.h"
#include "Editor/StargraphEditorPanel.h"
#include "Editor/StargraphEditorTab.h"
#include "Core/EditorAssetHandlerRegistry.h"
#include "Editor/StargraphPanel.h"
#include "Editor/StargraphGraphPanel.h"
#include "Editor/StargraphDetailsPanel.h"
#endif

namespace {

bool ToSigKind(PinType type, SigKind& out) {
    switch (type) {
        case PinType::Boolean: out = SigKind::Bool; return true;
        case PinType::Integer: out = SigKind::Int; return true;
        case PinType::Float: out = SigKind::Float; return true;
        case PinType::String: out = SigKind::String; return true;
        case PinType::Vec3: out = SigKind::Vec3; return true;
        case PinType::Rotator: out = SigKind::Rotator; return true;
        case PinType::Object: out = SigKind::Object; return true;
        default: return false;
    }
}

bool PinToSigParam(const Pin& pin, SigParam& out) {
    if (pin.type == PinType::Exec) return false;
    SigKind kind;
    if (pin.type == PinType::Array) {
        if (!ToSigKind(pin.elementType, kind)) return false;
        out.type.isArray = true;
    } else if (!ToSigKind(pin.type, kind)) {
        return false;
    }
    out.name = pin.name;
    out.type.kind = kind;
    const PinType effective = pin.type == PinType::Array ? pin.elementType : pin.type;
    if (effective == PinType::Object) out.type.objectKind = pin.objectKind;
    return true;
}

}

ClassSignature DescribeStargraphClass(const Stargraph& graph) {
    ClassSignature signature;
    for (const Variable& variable : graph.GetVariables()) {
        SigKind kind;
        if (!ToSigKind(variable.type, kind)) continue;
        SigVariable entry;
        entry.name = variable.name;
        entry.type.kind = kind;
        entry.type.isArray = variable.isArray;
        if (kind == SigKind::Object) entry.type.objectKind = variable.objectKind;
        entry.replication = variable.replication;
        entry.exposeOnSpawn = variable.exposeOnSpawn;
        if (variable.isArray) entry.arrayDefaults = variable.arrayValues;
        else entry.defaultValue = variable.defaultValue;
        signature.variables.push_back(std::move(entry));
    }

    for (const FunctionDef& function : graph.GetFunctions()) {
        SigFunction entry;
        entry.name = function.name;
        entry.pure = function.pure;
        bool sawEntry = false;
        bool sawReturn = false;
        for (const Node& node : function.graph.GetNodes()) {
            if (node.type == "Function_Entry" && !sawEntry) {
                sawEntry = true;
                for (const Pin& pin : node.outputs) {
                    SigParam param;
                    if (PinToSigParam(pin, param)) entry.params.push_back(std::move(param));
                }
            } else if (node.type == "Return" && !sawReturn) {
                sawReturn = true;
                for (const Pin& pin : node.inputs) {
                    SigParam param;
                    if (PinToSigParam(pin, param)) entry.returns.push_back(std::move(param));
                }
            }
        }
        signature.functions.push_back(std::move(entry));
    }

    for (const Node& node : graph.GetNodes()) {
        if (node.type != "Custom_Event" || node.title.empty()) continue;
        SigEvent entry;
        entry.name = node.title;
        entry.replication = node.eventReplication;
        entry.unreliable = node.eventUnreliable;
        entry.anyone = node.eventAnyone;
        for (const Pin& pin : node.outputs) {
            SigParam param;
            if (PinToSigParam(pin, param)) entry.params.push_back(std::move(param));
        }
        signature.events.push_back(std::move(entry));
    }
    return signature;
}

static void AddDefaultEvents(Stargraph& graph, bool callParent) {
    float y = 0.0f;
    for (const char* eventName : { "BeginPlay", "Tick" }) {
        Node* event = graph.CreateNode(std::string("Event_") + eventName);
        if (!event || event->outputs.empty()) continue;
        event->posX = 0.0f;
        event->posY = y;
        y += 200.0f;
        if (!callParent) continue;
        const int from = event->outputs[0].id;
        const float callY = event->posY;
        Node* call = graph.CreateNode("Call_Parent_Event");
        if (!call || call->inputs.size() < 2) continue;
        call->posX = 320.0f;
        call->posY = callY;
        call->inputs[1].defaultValue = std::string(eventName);
        Link link;
        link.outputPinId = from;
        link.inputPinId = call->inputs[0].id;
        link.id = std::string("parent_call_") + eventName;
        graph.AddLink(link);
    }
}

void RegisterStargraphInterface() {
    ProgrammingInterfaceInfo info;
    info.name = "Stargraph";
    info.displayLabel = "Graph";
    info.moduleName = "Stargraph";
    info.legacyActorSection = "Stargraph";

    info.createDefaultContent = []() -> IBehaviorContent* {
        auto* content = new StargraphBehaviorContent();
        content->graph.parentClass = "Widget";
        return content;
    };

    info.saveContent = [](std::ostream& out, const IBehaviorContent& content, const std::string& prefix) {
        static_cast<const StargraphBehaviorContent&>(content).graph.SaveGraphContent(out, prefix);
    };

    info.loadContent = [](const std::vector<SectionFileIO::ParsedSection>& sections, const std::string& prefix) -> IBehaviorContent* {
        auto* content = new StargraphBehaviorContent();
        content->graph.LoadGraphContent(sections, prefix);
        return content;
    };

    info.createWidgetBehavior = [](IBehaviorContent& content) -> WidgetBehavior* {
        return new StargraphBehavior(static_cast<StargraphBehaviorContent&>(content).graph);
    };

    info.createActorContent = []() -> IBehaviorContent* {
        auto* content = new StargraphBehaviorContent();
        content->graph.parentClass = "Actor";
        AddDefaultEvents(content->graph, false);
        return content;
    };

    info.createChildActorContent = []() -> IBehaviorContent* {
        auto* content = new StargraphBehaviorContent();
        Stargraph& graph = content->graph;
        graph.parentClass = "Actor";
        AddDefaultEvents(graph, true);
        return content;
    };

    info.saveActorContent = [](std::ostream& out, const IBehaviorContent& content, const std::string& prefix) {
        static_cast<const StargraphBehaviorContent&>(content).graph.SaveContent(out, prefix);
    };

    info.loadActorContent = [](const std::vector<SectionFileIO::ParsedSection>& sections, const std::string& prefix) -> IBehaviorContent* {
        auto* content = new StargraphBehaviorContent();
        content->graph.LoadContent(sections, prefix);
        content->graph.parentClass = "Actor";
        return content;
    };

    info.createActorBehavior = [](IBehaviorContent& content, const std::vector<ComponentDecl>&) -> ActorBehavior* {
        return new StargraphBehavior(static_cast<StargraphBehaviorContent&>(content).graph);
    };

    info.describeClass = [](IBehaviorContent& content, const std::vector<ComponentDecl>&) {
        return DescribeStargraphClass(static_cast<StargraphBehaviorContent&>(content).graph);
    };

    info.listExposedVariables = [](IBehaviorContent& content, const std::vector<ComponentDecl>&) {
        std::vector<ExposedVariable> out;
        for (const Variable& var : static_cast<StargraphBehaviorContent&>(content).graph.GetVariables()) {
            if (!var.exposeOnSpawn) continue;
            ExposedVariable exposed;
            switch (var.type) {
                case PinType::Boolean: exposed.type = ExposedType::Bool; break;
                case PinType::Integer: exposed.type = ExposedType::Int; break;
                case PinType::Float: exposed.type = ExposedType::Float; break;
                case PinType::String: exposed.type = ExposedType::String; break;
                case PinType::Vec3: exposed.type = ExposedType::Vec3; break;
                case PinType::Rotator: exposed.type = ExposedType::Rotator; break;
                case PinType::Object: exposed.type = ExposedType::Object; exposed.objectKind = var.objectKind; break;
                default: continue;
            }
            exposed.name = var.name;
            exposed.isArray = var.isArray;
            exposed.defaultValue = var.isArray ? std::string() : std::string(var.value);
            if (var.isArray) exposed.arrayDefaults = var.arrayValues;
            out.push_back(std::move(exposed));
        }
        return out;
    };

#ifndef STARENGINE_GAME_BUILD
    info.createActorEditorTab = [](const std::string& fullPath, const EditorServices& services) -> EditorTab* {
        auto* tab = new StargraphEditorTab(fullPath);
        tab->SetSharedLogPanel(services.sharedLogPanel);
        tab->SetViewportPanel(services.sharedViewportPanel);
        return tab;
    };

    info.buildWidgetEditorPanels = [](const ProgrammingInterfaceContext& ctx) -> ProgrammingInterfacePanelSet {
        auto* content = static_cast<StargraphBehaviorContent*>(ctx.content);

        auto* session = new StargraphEditorPanel();
        session->Initialize();
        session->SetViewportPanel(ctx.sharedViewportPanel);
        session->SetWidgetElementLister(ctx.listElements);
        session->SetUndoOwner(ctx.revealOwnerTab, ctx.isOwnerTabActive);
        session->OpenEmbedded(content->graph, ctx.assetKind);

        auto* stargraphPanel = new StargraphPanel();
        auto* graphPanel = new StargraphGraphPanel();
        auto* detailsPanel = new StargraphDetailsPanel();
        stargraphPanel->Initialize();
        graphPanel->Initialize();
        detailsPanel->Initialize();
        stargraphPanel->SetSession(session);
        graphPanel->SetSession(session);
        detailsPanel->SetSession(session);

        ProgrammingInterfacePanelSet result;
        result.panels = { stargraphPanel, graphPanel, detailsPanel };
        result.detailsPanel = detailsPanel;
        result.listPanelName = "My Stargraph";
        result.mainPanelName = "Graph";
        result.detailsSelectionKey = [session]() { return session->DetailsSelectionKey(); };

        auto graphLeaf = std::make_unique<DockNode>();
        graphLeaf->panelNames = { "Graph" };

        auto varsLeaf = std::make_unique<DockNode>();
        varsLeaf->panelNames = { "My Stargraph" };

        auto detailsLeaf = std::make_unique<DockNode>();
        detailsLeaf->panelNames = { "Details" };

        auto graphAndDetails = std::make_unique<DockNode>();
        graphAndDetails->type = DockNode::Type::SplitH;
        graphAndDetails->splitRatio = 0.8f;
        graphAndDetails->first = std::move(graphLeaf);
        graphAndDetails->second = std::move(detailsLeaf);

        auto root = std::make_unique<DockNode>();
        root->type = DockNode::Type::SplitV;
        root->splitRatio = 0.3f;
        root->first = std::move(varsLeaf);
        root->second = std::move(graphAndDetails);

        result.layout = std::move(root);

        result.syncBeforeSave = [session, content]() {
            content->graph = session->GetGraph();
        };
        result.teardown = [session]() {
            delete session;
        };
        result.onElementDragStarted = [session](const std::string& elementName, const std::string& elementClass) {
            session->BeginElementDrag(elementName, elementClass);
        };

        return result;
    };
#endif

    ProgrammingInterfaceRegistry::Get().RegisterInterface(info);
}
