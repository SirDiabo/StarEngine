#include "SaveGame.h"
#include "Actor.h"
#include "World.h"
#include "ActorBehavior.h"
#include "Components/Component.h"
#include "Property.h"
#include "Core/SaveFileFormat.h"
#include "Core/SaveKeys.h"
#include "Core/SpawnManifest.h"
#include "RuntimeSpawn.h"
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using EntryMap = std::unordered_map<std::string, std::string>;
using FileEntries = std::unordered_map<std::string, EntryMap>;

const char kArraySeparator = '\x1f';

std::string FloatToString(float value) {
    char buf[32];
    for (int precision = 6; precision <= 9; precision++) {
        snprintf(buf, sizeof(buf), "%.*g", precision, value);
        if (strtof(buf, nullptr) == value) break;
    }
    return buf;
}

std::string PropertyToString(const PropertyHandle& h) {
    switch (h.type) {
        case PropertyType::Float: return FloatToString(h.AsFloat());
        case PropertyType::Int: return std::to_string(h.AsInt());
        case PropertyType::Bool: return h.AsBool() ? "true" : "false";
        case PropertyType::String: return h.AsString();
        case PropertyType::Vector3: {
            float* v = h.AsVector3();
            return FloatToString(v[0]) + "," + FloatToString(v[1]) + "," + FloatToString(v[2]);
        }
    }
    return "";
}

void PropertyFromString(const PropertyHandle& h, const std::string& text) {
    switch (h.type) {
        case PropertyType::Float:  h.AsFloat() = strtof(text.c_str(), nullptr); break;
        case PropertyType::Int:    h.AsInt() = atoi(text.c_str()); break;
        case PropertyType::Bool:   h.AsBool() = (text == "true" || text == "1"); break;
        case PropertyType::String: h.AsString() = text; break;
        case PropertyType::Vector3: {
            float* v = h.AsVector3();
            sscanf(text.c_str(), "%f,%f,%f", &v[0], &v[1], &v[2]);
            break;
        }
    }
}

std::string EscapeElement(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == kArraySeparator) out += "\\s";
        else out += c;
    }
    return out;
}

std::string UnescapeElement(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            char n = text[++i];
            if (n == 'n') out += '\n';
            else if (n == 'r') out += '\r';
            else if (n == 's') out += kArraySeparator;
            else out += n;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string JoinArray(const std::vector<std::string>& values) {
    std::string out;
    for (size_t i = 0; i < values.size(); i++) {
        if (i) out += kArraySeparator;
        out += EscapeElement(values[i]);
    }
    return out;
}

std::vector<std::string> SplitArray(const std::string& text) {
    std::vector<std::string> out;
    if (text.empty()) return out;
    size_t start = 0;
    while (true) {
        size_t at = text.find(kArraySeparator, start);
        if (at == std::string::npos) { out.push_back(UnescapeElement(text.substr(start))); break; }
        out.push_back(UnescapeElement(text.substr(start, at - start)));
        start = at + 1;
    }
    return out;
}

std::string VariableKey(const Actor* actor, const std::string& name, bool isArray) {
    return SaveKeys::Variable(SaveKeys::ActorKey(actor->GetPersistentId(), actor->GetName()), name, isArray);
}

std::string LegacyVariableKey(const Actor* actor, const std::string& name, bool isArray) {
    return SaveKeys::Variable(actor->GetName(), name, isArray);
}

const char* const kComponentStateField = "@State";

std::string ComponentFieldKey(const Actor* actor, const Component* comp, const std::string& fieldName) {
    return SaveKeys::Field(SaveKeys::ActorKey(actor->GetPersistentId(), actor->GetName()),
                           SaveKeys::ComponentKey(comp->GetDeclId(), comp->GetName()), fieldName);
}

std::string LegacyComponentFieldKey(const Actor* actor, const Component* comp, const std::string& fieldName) {
    return SaveKeys::Field(actor->GetName(), comp->GetName(), fieldName);
}

bool Wanted(const std::string& file, const std::string& onlyFile) {
    return !file.empty() && (onlyFile.empty() || file == onlyFile);
}

void CollectActor(Actor* actor, const std::string& onlyFile, FileEntries& out) {
    if (ActorBehavior* behavior = actor->GetBehavior()) {
        std::vector<SavableVariable> variables;
        behavior->CollectSavableVariables(variables);
        for (const SavableVariable& v : variables) {
            if (!Wanted(v.saveFile, onlyFile)) continue;
            out[v.saveFile][VariableKey(actor, v.name, v.isArray)] = v.isArray ? JoinArray(v.arrayValues) : v.value;
        }
    }
    for (Component* comp : actor->GetComponents()) {
        PropertyList props;
        comp->GetProperties(props);
        for (const PropertyHandle& h : props.GetAll()) {
            if (h.readOnly) continue;
            auto it = comp->savableFields.find(h.name);
            if (it == comp->savableFields.end() || !Wanted(it->second, onlyFile)) continue;
            out[it->second][ComponentFieldKey(actor, comp, h.name)] = PropertyToString(h);
        }
        auto stateIt = comp->savableFields.find(kComponentStateField);
        if (stateIt != comp->savableFields.end() && Wanted(stateIt->second, onlyFile)) {
            ComponentState state;
            comp->Serialize(state);
            for (const auto& kv : state) {
                out[stateIt->second][ComponentFieldKey(actor, comp, std::string(kComponentStateField) + "." + kv.first)] = kv.second;
            }
        }
    }
}

SpawnManifest::Manifest BuildManifest() {
    SpawnManifest::Manifest manifest;
    manifest.present = true;
    manifest.destroyed = World::Get().GetDestroyedLevelActorIds();
    for (const auto& actorPtr : World::Get().GetActors()) {
        const Actor* actor = actorPtr.get();
        if (!actor->IsRuntimeSpawned() || actor->GetPersistentId().empty() || World::Get().IsPendingDestroy(actor)) continue;
        SpawnManifest::Spawned spawned;
        spawned.id = actor->GetPersistentId();
        spawned.classRef = actor->GetSpawnClassRef();
        spawned.name = actor->GetName();
        spawned.position[0] = actor->position.x; spawned.position[1] = actor->position.y; spawned.position[2] = actor->position.z;
        spawned.rotation[0] = actor->rotation.x; spawned.rotation[1] = actor->rotation.y; spawned.rotation[2] = actor->rotation.z;
        spawned.scale[0] = actor->scale.x; spawned.scale[1] = actor->scale.y; spawned.scale[2] = actor->scale.z;
        manifest.spawned.push_back(spawned);
    }
    return manifest;
}

void CollectSaveFiles(Actor* actor, std::vector<std::string>& files) {
    auto add = [&files](const std::string& file) {
        if (file.empty()) return;
        for (const std::string& existing : files) {
            if (existing == file) return;
        }
        files.push_back(file);
    };
    if (ActorBehavior* behavior = actor->GetBehavior()) {
        std::vector<SavableVariable> variables;
        behavior->CollectSavableVariables(variables);
        for (const SavableVariable& v : variables) add(v.saveFile);
    }
    for (Component* comp : actor->GetComponents()) {
        for (const auto& kv : comp->savableFields) add(kv.second);
    }
}

void ApplyManifest(const SpawnManifest::Manifest& manifest) {
    std::unordered_set<std::string> destroyedIds(manifest.destroyed.begin(), manifest.destroyed.end());
    std::unordered_set<std::string> spawnedIds;
    for (const SpawnManifest::Spawned& spawned : manifest.spawned) spawnedIds.insert(spawned.id);

    std::vector<Actor*> toDestroy;
    std::unordered_set<std::string> aliveIds;
    for (const auto& actorPtr : World::Get().GetActors()) {
        Actor* actor = actorPtr.get();
        const std::string& id = actor->GetPersistentId();
        if (id.empty() || World::Get().IsPendingDestroy(actor)) continue;
        if (actor->IsRuntimeSpawned() ? !spawnedIds.count(id) : destroyedIds.count(id) > 0) toDestroy.push_back(actor);
        else aliveIds.insert(id);
    }
    for (Actor* actor : toDestroy) World::Get().DestroyActor(actor);

    for (const SpawnManifest::Spawned& spawned : manifest.spawned) {
        if (aliveIds.count(spawned.id)) continue;
        std::string error;
        Actor* actor = RuntimeSpawn::Spawn(spawned.classRef, {spawned.position[0], spawned.position[1], spawned.position[2]},
                                           {spawned.rotation[0], spawned.rotation[1], spawned.rotation[2]},
                                           {spawned.scale[0], spawned.scale[1], spawned.scale[2]}, error, spawned.id, spawned.name);
        if (!actor) TraceLog(LOG_WARNING, "Load World: could not restore '%s': %s", spawned.name.c_str(), error.c_str());
    }
}

void WriteAll(const FileEntries& byFile) {
    for (const auto& kv : byFile) SaveFileFormat::WriteEntries(kv.first, kv.second);
}

const EntryMap& EntriesFor(FileEntries& cache, const std::string& file) {
    auto it = cache.find(file);
    if (it != cache.end()) return it->second;
    return cache[file] = SaveFileFormat::ReadEntries(file);
}

void ApplyActor(Actor* actor, const std::string& onlyFile, FileEntries& cache) {
    if (ActorBehavior* behavior = actor->GetBehavior()) {
        std::vector<SavableVariable> variables;
        behavior->CollectSavableVariables(variables);
        for (const SavableVariable& v : variables) {
            if (!Wanted(v.saveFile, onlyFile)) continue;
            const EntryMap& entries = EntriesFor(cache, v.saveFile);
            const std::string* stored = SaveKeys::Lookup(entries, VariableKey(actor, v.name, v.isArray), LegacyVariableKey(actor, v.name, v.isArray));
            if (!stored) continue;
            SavableVariable loaded = v;
            if (v.isArray) loaded.arrayValues = SplitArray(*stored);
            else loaded.value = *stored;
            behavior->ApplySavedVariable(loaded);
        }
    }
    for (Component* comp : actor->GetComponents()) {
        PropertyList props;
        comp->GetProperties(props);
        for (const PropertyHandle& h : props.GetAll()) {
            if (h.readOnly) continue;
            auto sit = comp->savableFields.find(h.name);
            if (sit == comp->savableFields.end() || !Wanted(sit->second, onlyFile)) continue;
            const EntryMap& entries = EntriesFor(cache, sit->second);
            const std::string* stored = SaveKeys::Lookup(entries, ComponentFieldKey(actor, comp, h.name), LegacyComponentFieldKey(actor, comp, h.name));
            if (stored) PropertyFromString(h, *stored);
        }
        auto stateIt = comp->savableFields.find(kComponentStateField);
        if (stateIt != comp->savableFields.end() && Wanted(stateIt->second, onlyFile)) {
            const EntryMap& entries = EntriesFor(cache, stateIt->second);
            auto collectState = [&entries](const std::string& prefix) {
                ComponentState state;
                for (const auto& kv : entries) {
                    if (kv.first.size() > prefix.size() && kv.first.compare(0, prefix.size(), prefix) == 0) {
                        state[kv.first.substr(prefix.size())] = kv.second;
                    }
                }
                return state;
            };
            const std::string statePrefix = std::string(kComponentStateField) + ".";
            ComponentState state = collectState(ComponentFieldKey(actor, comp, statePrefix));
            if (state.empty()) state = collectState(LegacyComponentFieldKey(actor, comp, statePrefix));
            if (!state.empty()) comp->Deserialize(state);
        }
    }
}

}

namespace SaveGame {

void SaveActor(Actor* actor, const std::string& onlyFile) {
    if (!actor) return;
    FileEntries byFile;
    CollectActor(actor, onlyFile, byFile);
    WriteAll(byFile);
}

void LoadActor(Actor* actor, const std::string& onlyFile) {
    if (!actor) return;
    FileEntries cache;
    ApplyActor(actor, onlyFile, cache);
}

void SaveWorld(const std::string& onlyFile) {
    FileEntries byFile;
    for (const auto& actor : World::Get().GetActors()) CollectActor(actor.get(), onlyFile, byFile);

    const SpawnManifest::Manifest manifest = BuildManifest();
    if (!onlyFile.empty()) {
        SpawnManifest::Write(manifest, byFile[onlyFile]);
    } else {
        for (auto& kv : byFile) SpawnManifest::Write(manifest, kv.second);
    }
    WriteAll(byFile);
}

void LoadWorld(const std::string& onlyFile) {
    FileEntries cache;

    std::vector<std::string> files;
    if (!onlyFile.empty()) {
        files.push_back(onlyFile);
    } else {
        for (const auto& actor : World::Get().GetActors()) CollectSaveFiles(actor.get(), files);
    }
    for (const std::string& file : files) {
        SpawnManifest::Manifest manifest = SpawnManifest::Read(EntriesFor(cache, file));
        if (!manifest.present) continue;
        ApplyManifest(manifest);
        break;
    }

    std::vector<Actor*> snapshot;
    for (const auto& actor : World::Get().GetActors()) snapshot.push_back(actor.get());
    for (Actor* actor : snapshot) ApplyActor(actor, onlyFile, cache);
}

bool SaveVariable(Actor* actor, const std::string& variableName, const std::string& file) {
    if (!actor || !actor->GetBehavior()) return false;
    std::vector<SavableVariable> variables;
    actor->GetBehavior()->CollectSavableVariables(variables);
    for (const SavableVariable& v : variables) {
        if (v.name != variableName) continue;
        std::string target = !file.empty() ? file : v.saveFile;
        if (target.empty()) return false;
        return SaveFileFormat::WriteEntries(target, {{ VariableKey(actor, v.name, v.isArray),
                                                       v.isArray ? JoinArray(v.arrayValues) : v.value }});
    }
    return false;
}

bool LoadVariable(Actor* actor, const std::string& variableName, const std::string& file) {
    if (!actor || !actor->GetBehavior()) return false;
    ActorBehavior* behavior = actor->GetBehavior();
    std::vector<SavableVariable> variables;
    behavior->CollectSavableVariables(variables);
    for (const SavableVariable& v : variables) {
        if (v.name != variableName) continue;
        std::string source = !file.empty() ? file : v.saveFile;
        if (source.empty()) return false;
        EntryMap entries = SaveFileFormat::ReadEntries(source);
        const std::string* stored = SaveKeys::Lookup(entries, VariableKey(actor, v.name, v.isArray), LegacyVariableKey(actor, v.name, v.isArray));
        if (!stored) return false;
        SavableVariable loaded = v;
        if (v.isArray) loaded.arrayValues = SplitArray(*stored);
        else loaded.value = *stored;
        behavior->ApplySavedVariable(loaded);
        return true;
    }
    return false;
}

}
