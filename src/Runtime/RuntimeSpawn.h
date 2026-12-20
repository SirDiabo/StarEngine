#pragma once
#include "SpawnVariable.h"
#include "raylib.h"
#include <string>

class Actor;
struct ReplicatedActorSpawn;

namespace RuntimeSpawn {

Actor* Spawn(const std::string& classRef, Vector3 position, Vector3 rotation, Vector3 scale, std::string& outError,
             const std::string& persistentId = "", const std::string& name = "",
             const std::vector<SpawnVariable>* variables = nullptr);
ReplicatedActorSpawn MakeSpawnMessage(const Actor* spawned);
void ReplicateIfHost(Actor* spawned, const std::string& classRef);
Actor* SpawnFromReplication(const ReplicatedActorSpawn& spawn);

}
