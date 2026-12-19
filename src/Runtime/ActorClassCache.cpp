#include "ActorClassCache.h"
#include "Core/ContentPathResolver.h"

ActorClassCache& ActorClassCache::Get() {
    static ActorClassCache instance;
    return instance;
}

static std::string CanonicalKey(const std::string& assetPath) {
    std::string relative = ContentPathResolver::MakeRelative(assetPath);
    return relative.empty() ? assetPath : relative;
}

const ActorAssetData* ActorClassCache::GetOrLoad(const std::string& assetPath) {
    if (assetPath.empty()) return nullptr;
    std::string key = CanonicalKey(assetPath);

    auto virtualIt = virtualClasses.find(key);
    if (virtualIt != virtualClasses.end()) return virtualIt->second.get();

    auto it = cache.find(key);
    if (it != cache.end()) return it->second.get();

    auto data = std::make_unique<ActorAssetData>();
    if (!ActorAsset::Load(assetPath, *data)) return nullptr;

    const ActorAssetData* result = data.get();
    cache.emplace(key, std::move(data));
    return result;
}

void ActorClassCache::Invalidate(const std::string& assetPath) {
    cache.erase(CanonicalKey(assetPath));
}

void ActorClassCache::Clear() {
    cache.clear();
}

bool ActorClassCache::RegisterVirtual(const std::string& assetPath, std::unique_ptr<ActorAssetData> data) {
    if (assetPath.empty() || !data) return false;
    const std::string key = CanonicalKey(assetPath);
    if (virtualClasses.count(key)) return false;
    cache.erase(key);
    virtualClasses.emplace(key, std::move(data));
    return true;
}

void ActorClassCache::UnregisterVirtual(const std::string& assetPath) {
    virtualClasses.erase(CanonicalKey(assetPath));
}

bool ActorClassCache::IsVirtual(const std::string& assetPath) const {
    return virtualClasses.count(CanonicalKey(assetPath)) > 0;
}

std::vector<std::string> ActorClassCache::GetVirtualPaths() const {
    std::vector<std::string> paths;
    paths.reserve(virtualClasses.size());
    for (const auto& entry : virtualClasses) paths.push_back(entry.first);
    return paths;
}
