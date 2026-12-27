#include "LevelReferences.h"
#include <algorithm>

#include <cctype>
#include <set>

#include "Actor.h"
#include "ActorClassCache.h"
#include "ActorOverrides.h"
#include "ComponentEvents.h"
#include "EngineClasses.h"
#include "Components/Component.h"
#include "StarMap.h"
#include "World.h"

namespace LevelReferences {

namespace {

std::vector<ComponentDecl> components;
std::vector<LevelActor> actors;

std::string Identifier(const std::string& text) {
    std::string out;
    for (char c : text) out += isalnum((unsigned char)c) ? c : '_';
    if (out.empty() || isdigit((unsigned char)out[0])) out.insert(out.begin(), '_');
    return out;
}

std::string Unique(const std::string& wanted, std::set<std::string>& taken) {
    std::string name = wanted;
    for (int n = 2; !taken.insert(name).second; n++) name = wanted + "_" + std::to_string(n);
    return name;
}

bool HasEvents(const std::string& componentType) {
    for (const ComponentEventDecl& event : ComponentEventRegistry::Get().GetAll()) {
        if (event.componentType == componentType) return true;
    }
    return false;
}

std::string Key(const std::string& persistentId, const std::string& declId, const std::string& name) {
    return "level/" + persistentId + "/" + (declId.empty() ? name : declId);
}

}

static void Collect(const StarMap& map, std::vector<ComponentDecl>& components, std::vector<LevelActor>& actors) {
    std::set<std::string> actorNames;
    std::set<std::string> componentNames;
    for (const ActorInstance& instance : map.GetInstances()) {
        const std::string actorName = Unique(Identifier(instance.name), actorNames);
        actors.push_back({ actorName, instance.id, instance.classAssetPath });

        std::vector<ComponentDecl> own = instance.components;
        if (!instance.classAssetPath.empty() && ActorClassCache::Get().GetOrLoad(instance.classAssetPath)) {
            own = ActorOverrides::ResolveAll(ActorClassCache::Get().Merged(instance.classAssetPath).components, instance);
        }
        std::vector<ComponentDecl> usable;
        for (const ComponentDecl& decl : own) {
            if (HasEvents(decl.componentType)) usable.push_back(decl);
        }
        for (const ComponentDecl& decl : usable) {
            ComponentDecl ref = decl;
            ref.name = Unique(usable.size() == 1 ? actorName : actorName + "_" + Identifier(decl.name), componentNames);
            ref.id = Key(instance.id, decl.id, decl.name);
            components.push_back(ref);
        }
    }
}

void Build(const StarMap& map) {
    components.clear();
    actors.clear();
    Collect(map, components, actors);
    ActorClassCache::Get().SetEngineComponents(EngineClasses::MapActor, components);
}

std::vector<std::pair<std::string, std::string>> Renames(const StarMap& before, const StarMap& after) {
    std::vector<ComponentDecl> oldComponents;
    std::vector<ComponentDecl> newComponents;
    std::vector<LevelActor> oldActors;
    std::vector<LevelActor> newActors;
    Collect(before, oldComponents, oldActors);
    Collect(after, newComponents, newActors);

    std::vector<std::pair<std::string, std::string>> renames;
    const auto add = [&renames](const std::string& from, const std::string& to) {
        const std::pair<std::string, std::string> rename{ from, to };
        if (from != to && std::find(renames.begin(), renames.end(), rename) == renames.end()) renames.push_back(rename);
    };
    for (const LevelActor& old : oldActors) {
        for (const LevelActor& now : newActors) {
            if (old.persistentId == now.persistentId) add(old.name, now.name);
        }
    }
    for (const ComponentDecl& old : oldComponents) {
        for (const ComponentDecl& now : newComponents) {
            if (old.id == now.id) add(old.name, now.name);
        }
    }
    return renames;
}

const std::vector<ComponentDecl>& Components() {
    return components;
}

const std::vector<LevelActor>& Actors() {
    return actors;
}

const LevelActor* Find(const std::string& name) {
    for (const LevelActor& actor : actors) {
        if (actor.name == name) return &actor;
    }
    return nullptr;
}

static Actor* ByPersistentId(const std::string& id) {
    for (const auto& actor : World::Get().GetActors()) {
        if (actor->GetPersistentId() == id) return actor.get();
    }
    return nullptr;
}

Actor* ResolveActor(const std::string& name) {
    const LevelActor* found = Find(name);
    return found ? ByPersistentId(found->persistentId) : nullptr;
}

std::string KeyFor(const Component& component) {
    Actor* owner = component.GetOwningActor();
    if (!owner || owner->GetPersistentId().empty()) return std::string();
    return Key(owner->GetPersistentId(), component.GetDeclId(), component.GetName());
}

Component* ResolveComponent(const std::string& idOrName) {
    for (const ComponentDecl& ref : components) {
        if (ref.id != idOrName && ref.name != idOrName) continue;
        const size_t slash = ref.id.find('/', 6);
        if (slash == std::string::npos) return nullptr;
        Actor* owner = ByPersistentId(ref.id.substr(6, slash - 6));
        if (!owner) return nullptr;
        for (Component* component : owner->GetComponents()) {
            if (KeyFor(*component) == ref.id) return component;
        }
        return nullptr;
    }
    return nullptr;
}

}
