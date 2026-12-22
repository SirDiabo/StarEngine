#include "ActorClassCache.h"
#include "Core/ContentPathResolver.h"
#include "Core/ObjectKindRegistry.h"

ActorClassCache& ActorClassCache::Get() {
    static ActorClassCache instance;
    return instance;
}

static std::string CanonicalKey(const std::string& assetPath) {
    std::string relative = ContentPathResolver::MakeRelative(assetPath);
    return relative.empty() ? assetPath : relative;
}

void ActorClassCache::RegisterKindFor(const std::string& assetPath, const ActorAssetData& data) {
    if (assetPath.find('.') == std::string::npos) return;
    ObjectKindRegistry::Get().RegisterKind(assetPath, IsClassPath(data.parentClass) ? data.parentClass : "Actor");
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
    RegisterKindFor(assetPath, *data);

    const ActorAssetData* result = data.get();
    cache.emplace(key, std::move(data));
    return result;
}

void ActorClassCache::Invalidate(const std::string& assetPath) {
    signatures.clear();
    cache.erase(CanonicalKey(assetPath));
}

void ActorClassCache::Clear() {
    signatures.clear();
    cache.clear();
}

bool ActorClassCache::RegisterVirtual(const std::string& assetPath, std::unique_ptr<ActorAssetData> data) {
    if (assetPath.empty() || !data) return false;
    const std::string key = CanonicalKey(assetPath);
    if (virtualClasses.count(key)) return false;
    cache.erase(key);
    signatures.clear();
    RegisterKindFor(assetPath, *data);
    virtualClasses.emplace(key, std::move(data));
    return true;
}

void ActorClassCache::UnregisterVirtual(const std::string& assetPath) {
    signatures.clear();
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

bool ActorClassCache::IsClassPath(const std::string& parentClass) {
    const std::string suffix = ".staractor";
    return parentClass.size() > suffix.size() && parentClass.compare(parentClass.size() - suffix.size(), suffix.size(), suffix) == 0;
}

ActorClassChain ActorClassCache::ResolveChain(const std::string& classPath) {
    constexpr size_t kMaxDepth = 16;
    ActorClassChain chain;
    std::vector<std::pair<std::string, const ActorAssetData*>> walked;
    std::string current = classPath;
    while (true) {
        for (const auto& entry : walked) {
            if (CanonicalKey(entry.first) == CanonicalKey(current)) {
                chain.error = "the class '" + classPath + "' inherits from itself through '" + current + "'";
                current.clear();
                break;
            }
        }
        if (current.empty()) break;
        if (walked.size() >= kMaxDepth) {
            chain.error = "the class '" + classPath + "' has more than " + std::to_string(kMaxDepth) + " levels of inheritance";
            break;
        }
        const ActorAssetData* data = GetOrLoad(current);
        if (!data) {
            chain.error = walked.empty() ? "the class '" + current + "' could not be loaded"
                                         : "the parent class '" + current + "' of '" + walked.back().first + "' could not be loaded";
            break;
        }
        walked.emplace_back(current, data);
        if (!IsClassPath(data->parentClass)) break;
        current = data->parentClass;
    }
    for (auto it = walked.rbegin(); it != walked.rend(); ++it) {
        chain.paths.push_back(it->first);
        chain.levels.push_back(it->second);
    }
    return chain;
}

const ClassSignature& ActorClassCache::GetSignature(const std::string& classPath, std::vector<std::string>* errors) {
    const std::string key = CanonicalKey(classPath);
    auto found = signatures.find(key);
    if (found == signatures.end()) {
        CachedSignature built;
        const ActorClassChain chain = ResolveChain(classPath);
        if (!chain.error.empty()) built.errors.push_back(chain.error);
        for (size_t level = 0; level < chain.levels.size(); level++) {
            const ClassSignature& own = ActorAsset::GetSignature(*chain.levels[level]);
            if (level == 0) built.signature.interfaceName = own.interfaceName;
            for (const SigVariable& variable : own.variables) {
                if (built.signature.FindVariable(variable.name)) {
                    built.errors.push_back("'" + chain.paths[level] + "' declares the variable '" + variable.name + "' that a parent class already has");
                    continue;
                }
                built.signature.variables.push_back(variable);
            }
            for (const SigFunction& function : own.functions) {
                bool replaced = false;
                for (SigFunction& existing : built.signature.functions) {
                    if (existing.name == function.name) { existing = function; replaced = true; }
                }
                if (!replaced) built.signature.functions.push_back(function);
            }
            for (const SigEvent& event : own.events) {
                bool replaced = false;
                for (SigEvent& existing : built.signature.events) {
                    if (existing.name == event.name) { existing = event; replaced = true; }
                }
                if (!replaced) built.signature.events.push_back(event);
            }
        }
        found = signatures.emplace(key, std::move(built)).first;
    }
    if (errors) *errors = found->second.errors;
    return found->second.signature;
}

bool ActorClassCache::IsSameOrDerived(const std::string& candidatePath, const std::string& basePath) {
    const std::string wanted = CanonicalKey(basePath);
    const ActorClassChain chain = ResolveChain(candidatePath);
    for (const std::string& path : chain.paths) {
        if (CanonicalKey(path) == wanted) return true;
    }
    return false;
}
