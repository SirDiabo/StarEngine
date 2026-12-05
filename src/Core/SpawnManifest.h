#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace SpawnManifest {

struct Spawned {
    std::string id;
    std::string classRef;
    std::string name;
    float position[3] = { 0, 0, 0 };
    float rotation[3] = { 0, 0, 0 };
    float scale[3] = { 1, 1, 1 };
};

struct Manifest {
    bool present = false;
    std::vector<std::string> destroyed;
    std::vector<Spawned> spawned;
};

using Entries = std::unordered_map<std::string, std::string>;

void Write(const Manifest& manifest, Entries& entries);
Manifest Read(const Entries& entries);
bool IsManifestKey(const std::string& key);

}
