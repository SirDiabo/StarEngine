#include "ActorAttachment.h"
#include "Actor.h"
#include "AttachmentMath.h"
#include "ComponentRegistry.h"
#include "Components/Component.h"
#include "RuntimeSpawn.h"
#include "WorldSpawner.h"
#include <unordered_map>
#include <vector>

namespace ActorAttachment {

namespace {

void CollectSubtree(Actor* owner, Component* top, std::vector<Component*>& out) {
    out.push_back(top);
    for (Component* candidate : owner->GetComponents()) {
        if (candidate != top && candidate->parent == top) CollectSubtree(owner, candidate, out);
    }
}

}

bool AttachActor(Actor* child, Actor* parent, Component* parentSocket, bool keepWorldTransform, std::string& outError) {
    if (!child || !parent) { outError = "the actor is not valid"; return false; }
    if (child == parent) { outError = "an actor cannot be attached to itself"; return false; }
    if (parentSocket && parentSocket->GetOwningActor() != parent) { outError = "the component does not belong to the parent actor"; return false; }
    for (Actor* ancestor = parent; ancestor; ancestor = ancestor->GetAttachParent()) {
        if (ancestor == child) { outError = "attaching would create a cycle"; return false; }
    }

    AttachmentMath::Pose parentWorld;
    parentWorld.position = parent->position;
    parentWorld.rotation = parent->rotation;
    parentWorld.scale = parent->scale;
    if (parentSocket) parent->GetComponentWorldTransform(parentSocket, parentWorld.position, parentWorld.rotation, parentWorld.scale);

    AttachmentMath::Pose offset;
    if (keepWorldTransform) {
        AttachmentMath::Pose childWorld;
        childWorld.position = child->position;
        childWorld.rotation = child->rotation;
        childWorld.scale = child->scale;
        offset = AttachmentMath::LocalFromWorld(parentWorld, childWorld);
    }
    child->SetAttachment(parent, parentSocket, offset.position, offset.rotation, offset.scale);
    child->ApplyAttachment();
    return true;
}

void DetachActor(Actor* child) {
    if (child) child->ClearAttachment();
}

bool SetComponentParent(Component* comp, Component* newParent, bool keepWorldTransform, std::string& outError) {
    if (!comp || !comp->GetOwningActor()) { outError = "the component is not valid"; return false; }
    if (!comp->GetOwningActor()->SetComponentParent(comp, newParent, keepWorldTransform)) {
        outError = "the component cannot be parented there (it must be on the same actor, not the root, and not create a cycle)";
        return false;
    }
    return true;
}

Actor* DetachComponent(Component* comp, std::string& outError) {
    if (!comp || !comp->GetOwningActor()) { outError = "the component is not valid"; return nullptr; }
    Actor* owner = comp->GetOwningActor();
    if (comp == owner->GetRootComponent()) { outError = "the root component cannot be detached"; return nullptr; }

    std::vector<Component*> subtree;
    CollectSubtree(owner, comp, subtree);

    ComponentRegistry& registry = ComponentRegistry::Get();
    std::vector<std::string> types;
    for (Component* c : subtree) {
        std::string type = registry.TypeNameOf(*c);
        if (type.empty()) { outError = "the component '" + c->GetName() + "' cannot be detached because its type is not registered"; return nullptr; }
        types.push_back(type);
    }

    Vector3 worldPosition, worldRotation, worldScale;
    owner->GetComponentWorldTransform(comp, worldPosition, worldRotation, worldScale);

    Actor* detached = RuntimeSpawn::Spawn("Actor", worldPosition, worldRotation, worldScale, outError);
    if (!detached) return nullptr;

    std::unordered_map<Component*, Component*> clones;
    for (size_t i = 0; i < subtree.size(); i++) {
        Component* source = subtree[i];
        ComponentDecl decl;
        decl.componentType = types[i];
        decl.name = source->GetName();
        decl.id = source->GetDeclId();
        registry.CaptureFields(types[i], *source, decl);

        Component* clone = WorldSpawner::BuildComponentFromDecl(decl);
        clone->SetName(source->GetName());
        clone->SetDeclId(source->GetDeclId());
        clone->savableFields = source->savableFields;
        if (source == comp) {
            clone->position = { 0, 0, 0 };
            clone->rotation = { 0, 0, 0 };
            clone->scale = { 1, 1, 1 };
        } else {
            clone->position = source->position;
            clone->rotation = source->rotation;
            clone->scale = source->scale;
        }
        auto parentIt = clones.find(source->parent);
        detached->AddComponent(clone, parentIt != clones.end() ? parentIt->second : nullptr);
        clones[source] = clone;
    }

    for (auto it = subtree.rbegin(); it != subtree.rend(); ++it) owner->RemoveComponent(*it);
    return detached;
}

}
