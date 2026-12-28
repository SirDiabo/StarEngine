#include "RuntimeSpawn.h"
#include "Actor.h"
#include "ActorClassCache.h"
#include "ComponentIds.h"
#include "QuickActors.h"
#include "WorldSpawner.h"
#include "Core/ContentPathResolver.h"
#include "Core/PathSafety.h"
#include "Networking/NetworkBackend.h"

namespace RuntimeSpawn {

namespace {

bool IsAllowedReplicatedClassRef(const std::string& classRef) {
    if (classRef.empty() || QuickActors::IsKind(classRef)) return true;
    if (!PathSafety::IsSafeRelativePath(classRef)) return false;
    const size_t dot = classRef.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string extension = classRef.substr(dot);
    for (char& c : extension) c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    return extension == ".staractor";
}

std::string NameStem(const std::string& classRef) {
    size_t slash = classRef.find_last_of("/\\");
    std::string filename = slash == std::string::npos ? classRef : classRef.substr(slash + 1);
    size_t dot = filename.find_last_of('.');
    std::string stem = dot == std::string::npos ? filename : filename.substr(0, dot);
    return stem.empty() ? std::string("Actor") : stem;
}

}

Actor* Spawn(const std::string& classRef, Vector3 position, Vector3 rotation, Vector3 scale, std::string& outError,
             const std::string& persistentId, const std::string& name, const std::vector<SpawnVariable>* variables) {
    ActorInstance inst;
    inst.className = "Actor";
    inst.posX = position.x; inst.posY = position.y; inst.posZ = position.z;
    inst.rotX = rotation.x; inst.rotY = rotation.y; inst.rotZ = rotation.z;
    inst.scaleX = scale.x; inst.scaleY = scale.y; inst.scaleZ = scale.z;
    inst.id = persistentId.empty() ? ComponentIds::Generate() : persistentId;

    const std::string effectiveRef = classRef.empty() ? std::string("Actor") : classRef;
    if (QuickActors::IsKind(effectiveRef)) {
        inst.actorKind = effectiveRef;
        inst.components = QuickActors::MakeComponents(effectiveRef);
    } else {
        if (!ActorClassCache::Get().GetOrLoad(effectiveRef)) {
            outError = "could not load class '" + effectiveRef + "'";
            return nullptr;
        }
        inst.classAssetPath = effectiveRef;
    }
    inst.name = !name.empty() ? name : NameStem(effectiveRef) + "_Instance";
    if (variables) {
        for (const SpawnVariable& variable : *variables) {
            VariableOverride entry;
            entry.name = variable.name;
            entry.isArray = variable.isArray;
            entry.value = variable.value;
            entry.arrayValues = variable.arrayValues;
            inst.variableOverrides.push_back(std::move(entry));
        }
    }

    Actor* spawned = WorldSpawner::SpawnActorFromInstance(inst);
    if (!spawned) {
        outError = "spawning failed";
        return nullptr;
    }
    spawned->MarkRuntimeSpawned(effectiveRef);
    if (variables) spawned->SetSpawnVariables(*variables);
    return spawned;
}

ReplicatedActorSpawn MakeSpawnMessage(const Actor* spawned) {
    ReplicatedActorSpawn spawn;
    spawn.netId = spawned->GetNetId();
    spawn.className = "Actor";
    const std::string& effectiveRef = spawned->GetSpawnClassRef();
    if (QuickActors::IsKind(effectiveRef)) spawn.actorKind = effectiveRef;
    else spawn.graphPath = ContentPathResolver::MakeRelative(effectiveRef);
    spawn.persistentId = spawned->GetPersistentId();
    spawn.posX = spawned->position.x; spawn.posY = spawned->position.y; spawn.posZ = spawned->position.z;
    spawn.rotX = spawned->rotation.x; spawn.rotY = spawned->rotation.y; spawn.rotZ = spawned->rotation.z;
    spawn.scaleX = spawned->scale.x; spawn.scaleY = spawned->scale.y; spawn.scaleZ = spawned->scale.z;
    spawn.variables = spawned->GetSpawnVariables();
    return spawn;
}

void ReplicateIfHost(Actor* spawned, const std::string& classRef) {
    if (!spawned || !spawned->replicates) return;
    NetworkBackend* backend = NetworkBackendRegistry::Get().GetActive();
    if (!backend || !backend->IsHost()) return;

    (void)classRef;
    spawned->SetNetId(backend->AllocateNetId());
    backend->SendActorSpawn(MakeSpawnMessage(spawned));
}

Actor* SpawnFromReplication(const ReplicatedActorSpawn& spawn) {
    const std::string& classRef = !spawn.graphPath.empty() ? spawn.graphPath : spawn.actorKind;
    if (!IsAllowedReplicatedClassRef(classRef)) {
        TraceLog(LOG_WARNING, "Replicated spawn refused: class reference is not a content-relative actor class");
        return nullptr;
    }
    std::string error;
    Actor* actor = Spawn(classRef, {spawn.posX, spawn.posY, spawn.posZ}, {spawn.rotX, spawn.rotY, spawn.rotZ},
                         {spawn.scaleX, spawn.scaleY, spawn.scaleZ}, error, spawn.persistentId, std::string(), &spawn.variables);
    if (actor) actor->SetNetId(spawn.netId);
    else TraceLog(LOG_WARNING, "Replicated spawn failed: %s", error.c_str());
    return actor;
}

}
