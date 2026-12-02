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

static Component* BuildComponentFromDecl(const ComponentDecl& decl) {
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
                actor->SetBehavior(behavior);
            } else if (!classData->programmingInterface.empty()) {
                TraceLog(LOG_WARNING, "WorldSpawner: programming interface \"%s\" is unavailable for \"%s\"; actor spawned without logic",
                         classData->programmingInterface.c_str(), inst.classAssetPath.c_str());
            }

            const std::vector<ComponentDecl>& decls = classData->components;
            std::vector<Component*> built;
            built.reserve(decls.size());
            std::unordered_map<std::string, Component*> componentsById;

            for (const ComponentDecl& decl : decls) {
                const ComponentDecl resolved = ActorOverrides::Resolve(decl, inst);
                Component* comp = BuildComponentFromDecl(resolved);

                comp->position = {resolved.posX, resolved.posY, resolved.posZ};
                comp->rotation = {resolved.rotX, resolved.rotY, resolved.rotZ};
                comp->scale    = {resolved.scaleX, resolved.scaleY, resolved.scaleZ};
                comp->SetName(resolved.name);
                comp->SetDeclId(resolved.id);
                comp->savableFields = resolved.savableFields;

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
    } else if (!inst.actorKind.empty()) {
        actor->SetActorClass(inst.actorKind);
    }

    if (inst.hasComponent && !inst.component.componentType.empty()) {
        Component* comp = BuildComponentFromDecl(inst.component);
        comp->SetName(inst.component.componentType);
        actor->AddComponent(comp);
    }

    World::Get().FinishSpawningActor(actor);
    return actor;
}

void WorldSpawner::SpawnMapActors(const StarMap& map) {
    World::Get().SetCurrentLevelName(map.mapName);
    for (const ActorInstance& inst : map.GetInstances()) {
        Actor* actor = SpawnActorFromInstance(inst);
        actor->SetNetId(World::Get().AllocateNetId());
    }
}
