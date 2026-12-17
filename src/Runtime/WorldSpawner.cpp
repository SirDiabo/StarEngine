#include "WorldSpawner.h"
#include "World.h"
#include "Actor.h"
#include "Components/SceneComponent.h"
#include "ActorAsset.h"
#include "ActorBehavior.h"
#include "ActorClassCache.h"
#include "ActorOverrides.h"
#include "ComponentIds.h"
#include "Runtime/ComponentRegistry.h"
#include "raylib.h"
#include <unordered_map>
#include <utility>
#include <vector>

Component* WorldSpawner::BuildComponentFromDecl(const ComponentDecl& decl) {
    const ComponentTypeInfo* typeInfo = ComponentRegistry::Get().Find(decl.componentType);
    Component* comp = typeInfo ? typeInfo->factory() : nullptr;
    if (!comp) comp = new SceneComponent();

    if (typeInfo) {
        for (const ComponentFieldDesc& f : typeInfo->fields) {
            if (f.apply) f.apply(*comp, decl);
        }
        if (typeInfo->applyArrays) typeInfo->applyArrays(*comp, decl);
    }
    return comp;
}

static void AttachComponents(Actor* actor, const std::vector<ComponentDecl>& decls) {
    std::vector<Component*> built;
    built.reserve(decls.size());
    std::unordered_map<std::string, Component*> componentsById;

    for (const ComponentDecl& decl : decls) {
        Component* comp = WorldSpawner::BuildComponentFromDecl(decl);

        comp->position = {decl.posX, decl.posY, decl.posZ};
        comp->rotation = {decl.rotX, decl.rotY, decl.rotZ};
        comp->scale    = {decl.scaleX, decl.scaleY, decl.scaleZ};
        comp->SetName(decl.name);
        comp->SetDeclId(decl.id);
        comp->savableFields = decl.savableFields;

        built.push_back(comp);
        componentsById[decl.id] = comp;
    }

    for (size_t i = 0; i < decls.size(); i++) {
        Component* parent = nullptr;
        if (!decls[i].parentId.empty()) {
            auto it = componentsById.find(decls[i].parentId);
            if (it != componentsById.end()) parent = it->second;
        }
        actor->AddComponent(built[i], parent);
    }
}

Actor* WorldSpawner::SpawnActorFromInstance(const ActorInstance& inst) {
    Actor* actor = World::Get().SpawnActorDeferred(inst.className, inst.name);
    actor->SetPersistentId(inst.id);
    actor->position = {inst.posX, inst.posY, inst.posZ};
    actor->rotation = {inst.rotX, inst.rotY, inst.rotZ};
    actor->scale    = {inst.scaleX, inst.scaleY, inst.scaleZ};

    if (!inst.classAssetPath.empty()) {
        actor->SetActorClass(inst.classAssetPath);
        if (const ActorAssetData* classData = ActorClassCache::Get().GetOrLoad(inst.classAssetPath)) {
            actor->ApplySettings(classData->settings);
            if (ActorBehavior* behavior = ActorAsset::CreateBehavior(*classData)) {
                for (const VariableOverride& variable : inst.variableOverrides) {
                    SavableVariable value;
                    value.name = variable.name;
                    value.isArray = variable.isArray;
                    value.value = variable.value;
                    value.arrayValues = variable.arrayValues;
                    behavior->ApplyExposedVariable(value);
                }
                actor->SetBehavior(behavior);
            } else if (!classData->programmingInterface.empty()) {
                TraceLog(LOG_WARNING, "WorldSpawner: programming interface \"%s\" is unavailable for \"%s\"; actor spawned without logic",
                         classData->programmingInterface.c_str(), inst.classAssetPath.c_str());
            }

            AttachComponents(actor, ActorOverrides::ResolveAll(classData->components, inst));
        }
    } else {
        if (!inst.actorKind.empty()) actor->SetActorClass(inst.actorKind);
        AttachComponents(actor, inst.components);
    }

    World::Get().FinishSpawningActor(actor);
    return actor;
}

void WorldSpawner::SpawnMapActors(const StarMap& map) {
    World::Get().SetCurrentLevelName(map.mapName);
    World::Get().SetCurrentLevelPath(map.sourcePath);
    for (const ActorInstance& inst : map.GetInstances()) {
        Actor* actor = SpawnActorFromInstance(inst);
        actor->SetNetId(World::Get().AllocateNetId());
    }
}
