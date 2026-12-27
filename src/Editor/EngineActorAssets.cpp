#include "EngineActorAssets.h"
#include "Core/AssetReferences.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "Core/ContentPathResolver.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Core/Project.h"
#include "Runtime/ActorAsset.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/EngineClasses.h"
#include "Runtime/LevelReferences.h"
#include "Runtime/StarMap.h"

namespace fs = std::filesystem;

namespace EngineActorAssets {

namespace {

struct WorkingCopy {
    std::string mapPath;
    fs::file_time_type written;
    uintmax_t size = 0;
};

std::map<std::string, WorkingCopy> workingCopies;
std::vector<std::string> openRequests;
std::vector<std::string> closeRequests;
std::vector<std::string> unsaved;
bool mapActorRequested = false;
bool unsavedWork = false;
std::vector<std::pair<std::string, std::string>> reloadRequests;

std::string WorkingPath(const std::string& mapPath) {
    std::string relative = ContentPathResolver::MakeRelative(ContentPathResolver::Resolve(mapPath));
    if (relative.empty()) relative = fs::path(mapPath).filename().string();
    for (char& c : relative) {
        if (c == '/' || c == '\\' || c == ':' || c == '.') c = '_';
    }
    const fs::path folder = fs::absolute(fs::path(Project::Get().GetRootPath()) / "Saved" / "MapActors" / relative);
    return (folder / (fs::path(mapPath).stem().string() + "_MapActor.staractor")).string();
}

bool Extract(const std::string& mapPath, const std::string& working) {
    StarMap stored;
    if (!stored.LoadFromFile(mapPath) || stored.mapActor.empty()) return false;
    std::error_code ec;
    fs::create_directories(fs::path(working).parent_path(), ec);
    {
        std::ofstream out(working);
        out << stored.mapActor;
        if (!out) return false;
    }
    workingCopies[working] = { mapPath, fs::last_write_time(working, ec), fs::file_size(working, ec) };
    ActorClassCache::Get().Invalidate(working);
    return true;
}

template <typename T>
bool Pop(std::vector<T>& queue, T& out) {
    if (queue.empty()) return false;
    out = queue.front();
    queue.erase(queue.begin());
    return true;
}

}

std::vector<std::string> Interfaces() {
    std::vector<std::string> names;
    for (const ProgrammingInterfaceInfo* info : ProgrammingInterfaceRegistry::Get().GetAvailableForActors()) {
        if (info->createActorEditorTab) names.push_back(info->name);
    }
    return names;
}

bool Create(const std::string& fullPath, const std::string& assetName, const std::string& base, const std::string& interfaceName) {
    const ProgrammingInterfaceInfo* info = ProgrammingInterfaceRegistry::Get().Find(interfaceName);
    if (!info || !info->SupportsActors() || !info->IsAvailable() || !info->createActorEditorTab) return false;

    std::error_code ec;
    if (fs::exists(fullPath, ec) || ec) return false;
    fs::create_directories(fs::path(fullPath).parent_path(), ec);

    ActorAssetData data;
    data.assetName = assetName;
    data.parentClass = base;
    data.programmingInterface = info->name;
    if (info->createActorContent) data.behaviorContent = info->createActorContent();
    if (data.behaviorContent) data.behaviorContent->SetParentClass(data.parentClass);
    return ActorAsset::Save(fullPath, data);
}

bool IsHidden(const std::string& fullPath) {
    if (!ActorClassCache::IsClassPath(fullPath)) return false;
    ActorClassCache& classes = ActorClassCache::Get();
    return classes.GetOrLoad(fullPath) && classes.EngineBaseOf(fullPath) == EngineClasses::GameActor;
}

std::string OpenMapActor(const StarMap& map) {
    if (map.sourcePath.empty()) return std::string();
    LevelReferences::Build(map);
    const std::string working = WorkingPath(map.sourcePath);
    Sync();
    return Extract(map.sourcePath, working) ? working : std::string();
}

bool CreateMapActor(StarMap& map, const std::string& interfaceName) {
    if (map.sourcePath.empty()) return false;
    const std::string working = WorkingPath(map.sourcePath);
    std::error_code ec;
    fs::remove(working, ec);
    if (!Create(working, "Map", EngineClasses::MapActor, interfaceName)) return false;
    std::ifstream in(working);
    std::stringstream text;
    text << in.rdbuf();
    if (!StarMap::WriteMapActor(map.sourcePath, text.str())) return false;
    map.mapActor = text.str();
    return true;
}

bool RemoveMapActor(StarMap& map) {
    if (map.sourcePath.empty() || !StarMap::WriteMapActor(map.sourcePath, std::string())) return false;
    map.mapActor.clear();
    const std::string working = WorkingPath(map.sourcePath);
    workingCopies.erase(working);
    RequestClose(working);
    std::error_code ec;
    fs::remove(working, ec);
    ActorClassCache::Get().Invalidate(working);
    return true;
}

std::string CreateShared(const std::string& base, const std::string& interfaceName) {
    std::string name = "New" + std::string(base);
    std::error_code ec;
    for (int n = 1; fs::exists(ContentPathResolver::Resolve(name + ".staractor"), ec); n++) {
        name = "New" + std::string(base) + "_" + std::to_string(n);
    }
    const std::string fullPath = ContentPathResolver::Resolve(name + ".staractor");
    if (!Create(fullPath, name, base, interfaceName)) return std::string();
    return ContentPathResolver::MakeRelative(fullPath);
}

void Sync() {
    for (auto& entry : workingCopies) {
        std::error_code ec;
        const fs::file_time_type written = fs::last_write_time(entry.first, ec);
        const uintmax_t size = fs::file_size(entry.first, ec);
        if (ec || (written == entry.second.written && size == entry.second.size)) continue;
        std::ifstream in(entry.first);
        std::stringstream text;
        text << in.rdbuf();
        if (text.str().empty() || !StarMap::WriteMapActor(entry.second.mapPath, text.str())) continue;
        entry.second.written = written;
        entry.second.size = size;
    }
}

void Refresh(StarMap& map) {
    Sync();
    StarMap stored;
    if (!map.sourcePath.empty() && stored.LoadFromFile(map.sourcePath)) map.mapActor = stored.mapActor;
}

std::vector<std::string> UsersOf(const std::string& fullPath) {
    const std::string root = ContentPathResolver::Resolve(".");
    std::vector<std::string> users = AssetReferences::FindUsers(root, fullPath);
    const std::string relative = fs::path(fullPath).lexically_normal().lexically_relative(fs::path(root).lexically_normal()).generic_string();
    const ProjectSettings& s = Project::Get().GetSettings();
    for (const std::string* value : { &s.editorDefaultMapPath, &s.gameDefaultMapPath, &s.gameActorClass, &s.modeActorClass,
                                      &s.playerActorClass, &s.iconPath }) {
        std::string copy = *value;
        if (!AssetReferences::ReplacePath(copy, relative, "?", fs::is_directory(fullPath))) continue;
        users.push_back("Project Settings");
        break;
    }
    return users;
}

void Relocated(const std::string& from, const std::string& to) {
    Sync();
    workingCopies.clear();
    const std::string root = ContentPathResolver::Resolve(".");
    std::error_code ec;
    const bool folder = fs::is_directory(to, ec);
    const fs::path base = fs::path(root).lexically_normal();
    const std::string oldRelative = fs::path(from).lexically_normal().lexically_relative(base).generic_string();
    const std::string newRelative = fs::path(to).lexically_normal().lexically_relative(base).generic_string();

    ActorClassCache& classes = ActorClassCache::Get();
    for (const std::string& file : AssetReferences::Relocate(root, from, to)) classes.Invalidate(file);
    classes.Invalidate(from);
    classes.Invalidate(to);

    ProjectSettings& s = Project::Get().GetSettings();
    bool changed = false;
    for (std::string* value : { &s.editorDefaultMapPath, &s.gameDefaultMapPath, &s.gameActorClass, &s.modeActorClass,
                                &s.playerActorClass, &s.iconPath }) {
        changed |= AssetReferences::ReplacePath(*value, oldRelative, newRelative, folder);
        changed |= AssetReferences::ReplacePath(*value, fs::path(from).generic_string(), fs::path(to).generic_string(), folder);
    }
    if (changed) Project::Get().Save();
    RequestReload(from, to);
}

void FollowActorRenames(StarMap& map) {
    if (map.sourcePath.empty()) return;
    Sync();
    StarMap stored;
    if (!stored.LoadFromFile(map.sourcePath) || stored.mapActor.empty()) return;
    const std::string working = WorkingPath(map.sourcePath);
    if (IsUnsaved(working)) return;
    std::string text = stored.mapActor;
    if (!AssetReferences::ReplaceActorNames(text, LevelReferences::Renames(stored, map))) return;
    if (!StarMap::WriteMapActor(map.sourcePath, text)) return;
    map.mapActor = text;
    workingCopies.erase(working);
    RequestClose(working);
}

void SetHasUnsaved(bool value) { unsavedWork = value; }
bool HasUnsaved() { return unsavedWork; }
void RequestReload(const std::string& from, const std::string& to) { reloadRequests.push_back({ from, to }); }

bool ConsumeReload(std::string& from, std::string& to) {
    if (reloadRequests.empty()) return false;
    from = reloadRequests.front().first;
    to = reloadRequests.front().second;
    reloadRequests.erase(reloadRequests.begin());
    return true;
}

void RequestOpen(const std::string& fullPath) { openRequests.push_back(fullPath); }
void RequestClose(const std::string& fullPath) { closeRequests.push_back(fullPath); }
void RequestMapActor() { mapActorRequested = true; }
bool ConsumeOpen(std::string& fullPath) { return Pop(openRequests, fullPath); }
bool ConsumeClose(std::string& fullPath) { return Pop(closeRequests, fullPath); }

bool ConsumeMapActor() {
    const bool requested = mapActorRequested;
    mapActorRequested = false;
    return requested;
}

void SetUnsaved(const std::vector<std::string>& paths) { unsaved = paths; }

bool IsUnsaved(const std::string& fullPath) {
    return std::find(unsaved.begin(), unsaved.end(), fullPath) != unsaved.end();
}

}
