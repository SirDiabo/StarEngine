#include "WorldSpawner.h"
#include "ChainedBehavior.h"
#include <memory>
#include <unordered_set>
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

Actor* WorldSpawner::SpawnActorFromInstance(const ActorInstance& inst, const std::function<void(Actor&)>& configure) {
    Actor* actor = World::Get().SpawnActorDeferred(inst.className, inst.name);
    actor->SetPersistentId(inst.id);
    actor->position = {inst.posX, inst.posY, inst.posZ};
    actor->rotation = {inst.rotX, inst.rotY, inst.rotZ};
    actor->scale    = {inst.scaleX, inst.scaleY, inst.scaleZ};

    if (!inst.classAssetPath.empty()) {
        actor->SetActorClass(inst.classAssetPath);
        const ActorClassChain chain = ActorClassCache::Get().ResolveChain(inst.classAssetPath);
        if (!chain.error.empty()) TraceLog(LOG_WARNING, "WorldSpawner: %s", chain.error.c_str());
        if (!chain.levels.empty()) {
            const ActorClassCache::MergedClass& merged = ActorClassCache::Get().Merged(inst.classAssetPath);
            actor->ApplySettings(merged.settings);

            std::vector<std::unique_ptr<ActorBehavior>> built;
            for (size_t level = 0; level < chain.levels.size(); level++) {
                if (ActorBehavior* levelBehavior = ActorAsset::CreateBehavior(*chain.levels[level])) {
                    built.emplace_back(levelBehavior);
                } else if (!chain.levels[level]->programmingInterface.empty()) {
                    TraceLog(LOG_WARNING, "WorldSpawner: programming interface \"%s\" is unavailable for \"%s\"; the actor has no logic from that class",
                             chain.levels[level]->programmingInterface.c_str(), chain.paths[level].c_str());
                }
            }
            ActorBehavior* behavior = nullptr;
            if (built.size() == 1) {
                behavior = built.front().release();
            } else if (!built.empty()) {
                ChainedBehavior* composite = new ChainedBehavior();
                for (auto& level : built) composite->AddLevel(std::move(level));
                behavior = composite;
            }
            if (behavior) {
                for (const VariableOverride& variable : merged.variables) {
                    if (variable.isArray) behavior->SetActorArray(variable.name, variable.arrayValues);
                    else behavior->SetActorVariable(variable.name, variable.value);
                }
                for (const VariableOverride& variable : inst.variableOverrides) {
                    SavableVariable value;
                    value.name = variable.name;
                    value.isArray = variable.isArray;
                    value.value = variable.value;
                    value.arrayValues = variable.arrayValues;
                    behavior->ApplyExposedVariable(value);
                }
                actor->SetBehavior(behavior);
            }

            AttachComponents(actor, ActorOverrides::ResolveAll(merged.components, inst));
        }
    } else {
        if (!inst.actorKind.empty()) actor->SetActorClass(inst.actorKind);
        AttachComponents(actor, inst.components);
    }

    if (inst.replicates >= 0) actor->replicates = inst.replicates == 1;
    if (inst.replicateMovement >= 0) actor->replicateMovement = inst.replicateMovement == 1;
    if (inst.extrapolateMovement >= 0) actor->extrapolateMovement = inst.extrapolateMovement == 1;
    if (configure) configure(*actor);
    World::Get().FinishSpawningActor(actor);
    return actor;
}

static std::unordered_map<std::string, ActorInstance> deferred;

static bool Replicates(const ActorInstance& inst) {
    if (inst.replicates >= 0) return inst.replicates == 1;
    if (inst.classAssetPath.empty() || ActorClassCache::Get().ResolveChain(inst.classAssetPath).levels.empty()) return false;
    return ActorClassCache::Get().Merged(inst.classAssetPath).settings.replicates;
}

void WorldSpawner::SpawnMapActors(const StarMap& map, bool authority) {
    World::Get().SetCurrentLevelName(map.mapName);
    World::Get().SetCurrentLevelPath(map.sourcePath);
    deferred.clear();
    for (const ActorInstance& inst : map.GetInstances()) {
        if (!authority && Replicates(inst)) {
            deferred[inst.id] = inst;
            continue;
        }
        SpawnActorFromInstance(inst, [authority](Actor& actor) {
            if (authority && actor.replicates) actor.SetNetId(World::Get().AllocateNetId());
        });
    }
}

void WorldSpawner::SpawnAllDeferred() {
    const std::unordered_map<std::string, ActorInstance> remaining = std::move(deferred);
    deferred.clear();
    for (const auto& entry : remaining) SpawnActorFromInstance(entry.second);
}

bool WorldSpawner::SpawnDeferred(const std::string& persistentId, uint32_t netId) {
    const auto found = deferred.find(persistentId);
    if (found == deferred.end()) return false;
    const ActorInstance inst = found->second;
    deferred.erase(found);
    SpawnActorFromInstance(inst, [netId](Actor& actor) { actor.SetNetId(netId); });
    return true;
}
