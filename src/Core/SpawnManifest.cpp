#include "SpawnManifest.h"
#include <cstdio>
#include <cstdlib>

namespace SpawnManifest {

namespace {

const char* kPrefix = "@manifest.";

std::string FormatVec3(const float* v) {
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%.9g,%.9g,%.9g", v[0], v[1], v[2]);
    return buffer;
}

void ParseVec3(const std::string& text, float* out) {
    float x = out[0], y = out[1], z = out[2];
    std::sscanf(text.c_str(), "%f,%f,%f", &x, &y, &z);
    out[0] = x; out[1] = y; out[2] = z;
}

const std::string* Find(const Entries& entries, const std::string& key) {
    auto it = entries.find(key);
    return it == entries.end() ? nullptr : &it->second;
}

}

bool IsManifestKey(const std::string& key) {
    return key.rfind(kPrefix, 0) == 0;
}

void Write(const Manifest& manifest, Entries& entries) {
    const std::string prefix = kPrefix;
    entries[prefix + "destroyed.count"] = std::to_string(manifest.destroyed.size());
    for (size_t i = 0; i < manifest.destroyed.size(); i++) {
        entries[prefix + "destroyed." + std::to_string(i)] = manifest.destroyed[i];
    }
    entries[prefix + "spawned.count"] = std::to_string(manifest.spawned.size());
    for (size_t i = 0; i < manifest.spawned.size(); i++) {
        const Spawned& s = manifest.spawned[i];
        const std::string base = prefix + "spawned." + std::to_string(i) + ".";
        entries[base + "id"] = s.id;
        entries[base + "class"] = s.classRef;
        entries[base + "name"] = s.name;
        entries[base + "pos"] = FormatVec3(s.position);
        entries[base + "rot"] = FormatVec3(s.rotation);
        entries[base + "scale"] = FormatVec3(s.scale);
    }
}

Manifest Read(const Entries& entries) {
    Manifest manifest;
    const std::string prefix = kPrefix;
    const std::string* destroyedCount = Find(entries, prefix + "destroyed.count");
    const std::string* spawnedCount = Find(entries, prefix + "spawned.count");
    if (!destroyedCount && !spawnedCount) return manifest;
    manifest.present = true;

    int destroyed = destroyedCount ? std::atoi(destroyedCount->c_str()) : 0;
    for (int i = 0; i < destroyed; i++) {
        if (const std::string* id = Find(entries, prefix + "destroyed." + std::to_string(i))) {
            if (!id->empty()) manifest.destroyed.push_back(*id);
        }
    }

    int spawned = spawnedCount ? std::atoi(spawnedCount->c_str()) : 0;
    for (int i = 0; i < spawned; i++) {
        const std::string base = prefix + "spawned." + std::to_string(i) + ".";
        const std::string* id = Find(entries, base + "id");
        const std::string* classRef = Find(entries, base + "class");
        if (!id || id->empty() || !classRef) continue;
        Spawned s;
        s.id = *id;
        s.classRef = *classRef;
        if (const std::string* name = Find(entries, base + "name")) s.name = *name;
        if (const std::string* v = Find(entries, base + "pos")) ParseVec3(*v, s.position);
        if (const std::string* v = Find(entries, base + "rot")) ParseVec3(*v, s.rotation);
        if (const std::string* v = Find(entries, base + "scale")) ParseVec3(*v, s.scale);
        manifest.spawned.push_back(s);
    }
    return manifest;
}

}
