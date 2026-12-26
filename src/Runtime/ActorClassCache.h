#pragma once
#include <map>
#include "ActorAsset.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct ActorClassChain {
    std::vector<const ActorAssetData*> levels;
    std::vector<std::string> paths;
    std::string error;
};

class ActorClassCache {
public:
    static ActorClassCache& Get();

    struct MergedClass {
        ActorSettings settings;
        std::vector<ComponentDecl> components;
        std::vector<VariableOverride> variables;
    };
    const MergedClass& Merged(const std::string& classPath);
    std::vector<ExposedVariable> ExposedVariables(const std::string& classPath);
    bool DefaultValue(const std::string& classPath, const std::string& name, bool isArray, std::string& value,
                      std::vector<std::string>& items);
    std::vector<ComponentDecl> InheritedComponents(const std::string& parentClass);
    std::vector<std::string> AllClasses() const;
    std::vector<std::string> FindClassesByName(const std::string& name) const;
    const ActorAssetData* GetOrLoad(const std::string& assetPath);
    void Invalidate(const std::string& assetPath);
    void Clear();

    bool RegisterVirtual(const std::string& assetPath, std::unique_ptr<ActorAssetData> data);
    void UnregisterVirtual(const std::string& assetPath);
    bool IsVirtual(const std::string& assetPath) const;
    std::vector<std::string> GetVirtualPaths() const;

    static bool IsClassPath(const std::string& parentClass);
    ActorClassChain ResolveChain(const std::string& classPath);
    const ClassSignature& GetSignature(const std::string& classPath, std::vector<std::string>* errors = nullptr);
    void SetEngineComponents(const std::string& base, std::vector<ComponentDecl> components);
    std::string EngineBaseOf(const std::string& classRef);
    bool IsSameOrDerived(const std::string& candidatePath, const std::string& basePath);

private:
    std::map<std::string, MergedClass> merged;
    std::map<std::string, std::vector<ComponentDecl>> engineComponents;
    const ActorAssetData* LoadClass(const std::string& assetPath);
    void ApplyInheritance(const ActorClassChain& chain);
    void RegisterKindFor(const std::string& assetPath, const ActorAssetData& data);

    std::unordered_map<std::string, std::unique_ptr<ActorAssetData>> cache;
    std::unordered_map<std::string, std::unique_ptr<ActorAssetData>> virtualClasses;
    struct CachedSignature {
        ClassSignature signature;
        std::vector<std::string> errors;
    };
    std::unordered_map<std::string, CachedSignature> signatures;
};
