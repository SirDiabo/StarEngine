#include "Nodes_Attachment.h"
#include "NodeRegistry.h"
#include "ObjectPinRef.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorAttachment.h"
#include "Runtime/Components/Component.h"
#include "raylib.h"

namespace {

template<typename T>
T* ResolveObjectPin(Node& node, ExecutionContext& ctx, const char* pinName, const char* kind, T* fallback) {
    for (const Pin& p : node.inputs) {
        if (p.name == pinName) {
            if (p.defaultValue.empty()) return fallback;
            return ObjectPinRef::ResolveAs<T>(node, p.defaultValue, kind, ctx);
        }
    }
    return fallback;
}

bool ReadBoolPin(const Node& node, const char* pinName, bool fallback) {
    for (const Pin& p : node.inputs) {
        if (p.name == pinName) return p.defaultValue.empty() ? fallback : p.defaultValue == "true";
    }
    return fallback;
}

void SetBoolOutput(Node& node, const char* pinName, bool value) {
    for (Pin& p : node.outputs) {
        if (p.name == pinName) p.defaultValue = value ? "true" : "false";
    }
}

}

void RegisterAttachmentNodes() {
    NodeTemplate attachActor;
    attachActor.type = "Attach_Actor_To_Actor";
    attachActor.category = "Actor";
    attachActor.moduleName = "Stargraph";
    attachActor.menuLabel = "Attach Actor To Actor";
    attachActor.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Parent", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Parent Socket", PinType::Object, true, false, 0, "", false, "Component"});
        node->inputs.push_back({"Keep World", PinType::Boolean, true, false, 0, "true"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Success", PinType::Boolean, false, true, 0, "false"});
    };
    attachActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* child = ResolveObjectPin<Actor>(node, ctx, "Target", "Actor", ctx.actor);
        Actor* parent = ResolveObjectPin<Actor>(node, ctx, "Parent", "Actor", nullptr);
        Component* socket = ResolveObjectPin<Component>(node, ctx, "Parent Socket", "Component", nullptr);
        std::string error;
        bool success = ActorAttachment::AttachActor(child, parent, socket, ReadBoolPin(node, "Keep World", true), error);
        if (!success) TraceLog(LOG_WARNING, "Attach Actor To Actor: %s", error.c_str());
        SetBoolOutput(node, "Success", success);
    };
    NodeRegistry::Get().RegisterNode(attachActor);

    NodeTemplate detachActor;
    detachActor.type = "Detach_Actor";
    detachActor.category = "Actor";
    detachActor.moduleName = "Stargraph";
    detachActor.menuLabel = "Detach Actor From Parent";
    detachActor.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    detachActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        ActorAttachment::DetachActor(ResolveObjectPin<Actor>(node, ctx, "Target", "Actor", ctx.actor));
    };
    NodeRegistry::Get().RegisterNode(detachActor);

    NodeTemplate setParent;
    setParent.type = "Attach_Component_To_Component";
    setParent.category = "Components";
    setParent.moduleName = "Stargraph";
    setParent.menuLabel = "Attach Component To Component";
    setParent.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target Component", PinType::Object, true, false, 0, "", false, "Component"});
        node->inputs.push_back({"New Parent", PinType::Object, true, false, 0, "", false, "Component"});
        node->inputs.push_back({"Keep World", PinType::Boolean, true, false, 0, "true"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Success", PinType::Boolean, false, true, 0, "false"});
    };
    setParent.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Component* comp = ResolveObjectPin<Component>(node, ctx, "Target Component", "Component", nullptr);
        Component* parent = ResolveObjectPin<Component>(node, ctx, "New Parent", "Component", nullptr);
        std::string error;
        bool success = ActorAttachment::SetComponentParent(comp, parent, ReadBoolPin(node, "Keep World", true), error);
        if (!success) TraceLog(LOG_WARNING, "Attach Component To Component: %s", error.c_str());
        SetBoolOutput(node, "Success", success);
    };
    NodeRegistry::Get().RegisterNode(setParent);

    NodeTemplate detachComponent;
    detachComponent.type = "Detach_Component";
    detachComponent.category = "Components";
    detachComponent.moduleName = "Stargraph";
    detachComponent.menuLabel = "Detach Component To New Actor";
    detachComponent.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target Component", PinType::Object, true, false, 0, "", false, "Component"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"New Actor", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    detachComponent.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Component* comp = ResolveObjectPin<Component>(node, ctx, "Target Component", "Component", nullptr);
        std::string error;
        Actor* detached = ActorAttachment::DetachComponent(comp, error);
        if (!detached) {
            TraceLog(LOG_WARNING, "Detach Component To New Actor: %s", error.c_str());
            return;
        }
        for (Pin& p : node.outputs) {
            if (p.name == "New Actor") p.defaultValue = ObjectPinRef::Encode(detached->GetObjectKind(), detached->GetObjectId());
        }
    };
    NodeRegistry::Get().RegisterNode(detachComponent);
}
