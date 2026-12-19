#pragma once
#include "ActorAsset.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class ActorClassCache {
public:
    static ActorClassCache& Get();

    const ActorAssetData* GetOrLoad(const std::string& assetPath);
    void Invalidate(const std::string& assetPath);
    void Clear();

    bool RegisterVirtual(const std::string& assetPath, std::unique_ptr<ActorAssetData> data);
    void UnregisterVirtual(const std::string& assetPath);
    bool IsVirtual(const std::string& assetPath) const;
    std::vector<std::string> GetVirtualPaths() const;

private:
    std::unordered_map<std::string, std::unique_ptr<ActorAssetData>> cache;
    std::unordered_map<std::string, std::unique_ptr<ActorAssetData>> virtualClasses;
};
