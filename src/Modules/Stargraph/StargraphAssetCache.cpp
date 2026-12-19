#include "StargraphAssetCache.h"
#include "Core/ContentPathResolver.h"
#include "Runtime/ActorAsset.h"
#include "Runtime/ActorClassCache.h"
#include "StargraphInterface.h"

StargraphAssetCache& StargraphAssetCache::Get() {
    static StargraphAssetCache instance;
    return instance;
}

static std::string CanonicalKey(const std::string& classAssetPath) {
    std::string relative = ContentPathResolver::MakeRelative(classAssetPath);
    return relative.empty() ? classAssetPath : relative;
}

const Stargraph* StargraphAssetCache::GetOrLoad(const std::string& classAssetPath) {
    if (classAssetPath.empty()) return nullptr;
    std::string key = CanonicalKey(classAssetPath);

    if (ActorClassCache::Get().IsVirtual(classAssetPath)) {
        const ActorAssetData* data = ActorClassCache::Get().GetOrLoad(classAssetPath);
        if (!data || data->programmingInterface != "Stargraph") return nullptr;
        const StargraphBehaviorContent* content = dynamic_cast<const StargraphBehaviorContent*>(data->behaviorContent);
        return content ? &content->graph : nullptr;
    }

    auto it = cache.find(key);
    if (it != cache.end()) return &it->second;

    Stargraph graph;
    if (!graph.LoadFromFile(classAssetPath)) return nullptr;

    auto inserted = cache.emplace(key, std::move(graph));
    return &inserted.first->second;
}

void StargraphAssetCache::Invalidate(const std::string& classAssetPath) {
    cache.erase(CanonicalKey(classAssetPath));
}

void StargraphAssetCache::Clear() {
    cache.clear();
}
