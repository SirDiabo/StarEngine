#include <memory>
#include "Runtime/ActorBehavior.h"
#include "Runtime/ComponentIds.h"
#include "Runtime/ActorOverrides.h"
#include <filesystem>
#include "ActorClassCache.h"
#include "EngineClasses.h"
#include "Core/ContentPathResolver.h"
#include "Core/ObjectKindRegistry.h"
#include "Core/ProgrammingInterfaceRegistry.h"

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
    const std::string parentKind = IsClassPath(data.parentClass) || EngineClasses::IsName(data.parentClass) ? data.parentClass : EngineClasses::Actor;
    ObjectKindRegistry::Get().RegisterKind(assetPath, parentKind);
    const std::string relative = ContentPathResolver::MakeRelative(assetPath);
    if (relative != assetPath) ObjectKindRegistry::Get().RegisterKind(relative, parentKind);
}

const ActorAssetData* ActorClassCache::GetOrLoad(const std::string& assetPath) {
    const ActorAssetData* data = LoadClass(assetPath);
    if (data && IsClassPath(data->parentClass)) ResolveChain(assetPath);
    return data;
}

const ActorClassCache::MergedClass& ActorClassCache::Merged(const std::string& classPath) {
    auto found = merged.find(classPath);
    if (found != merged.end()) return found->second;

    MergedClass out;
    const ActorClassChain chain = ResolveChain(classPath);
    for (size_t level = 0; level < chain.levels.size(); level++) {
        const ActorAssetData& data = *chain.levels[level];
        if (level == 0) {
            out.settings = data.settings;
        } else {
            ActorAsset::ApplySettingOverrides(out.settings, data.overrides.settings);
            out.components = ActorOverrides::ResolveAll(out.components, data.overrides.values);
            for (const VariableOverride& variable : data.overrides.values.variableOverrides) {
                bool replaced = false;
                for (VariableOverride& existing : out.variables) {
                    if (existing.name == variable.name) { existing = variable; replaced = true; }
                }
                if (!replaced) out.variables.push_back(variable);
            }
        }
        for (const ComponentDecl& decl : data.components) {
            if (!decl.id.empty() && ComponentIds::FindById(out.components, decl.id)) continue;
            out.components.push_back(decl);
        }
    }
    return merged.emplace(classPath, std::move(out)).first->second;
}

std::vector<ExposedVariable> ActorClassCache::ExposedVariables(const std::string& classPath) {
    std::vector<ExposedVariable> out;
    for (const ActorAssetData* level : ResolveChain(classPath).levels) {
        const std::vector<ExposedVariable>& own = ActorAsset::GetExposedVariables(*level);
        out.insert(out.end(), own.begin(), own.end());
    }
    for (const VariableOverride& variable : Merged(classPath).variables) {
        for (ExposedVariable& exposed : out) {
            if (exposed.name != variable.name) continue;
            exposed.defaultValue = variable.value;
            exposed.arrayDefaults = variable.arrayValues;
        }
    }
    return out;
}

bool ActorClassCache::DefaultValue(const std::string& classPath, const std::string& name, bool isArray, std::string& value,
                                   std::vector<std::string>& items) {
    for (const VariableOverride& variable : Merged(classPath).variables) {
        if (variable.name != name) continue;
        value = variable.value;
        items = variable.arrayValues;
        return true;
    }
    for (const ActorAssetData* level : ResolveChain(classPath).levels) {
        std::unique_ptr<ActorBehavior> behavior(ActorAsset::CreateBehavior(*level));
        if (!behavior) continue;
        if (isArray ? behavior->GetActorArray(name, items) : behavior->GetActorVariable(name, value)) return true;
    }
    return false;
}

std::vector<ComponentDecl> ActorClassCache::InheritedComponents(const std::string& parentClass) {
    if (!IsClassPath(parentClass)) {
        const auto found = engineComponents.find(parentClass);
        return found != engineComponents.end() ? found->second : std::vector<ComponentDecl>{};
    }
    return Merged(parentClass).components;
}

std::vector<std::string> ActorClassCache::AllClasses() const {
    std::vector<std::string> found;
    std::error_code ec;
    std::filesystem::recursive_directory_iterator it(ContentPathResolver::Resolve("."), std::filesystem::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".staractor")
            found.push_back(ContentPathResolver::MakeRelative(it->path().lexically_normal().generic_string()));
    }
    return found;
}

std::vector<std::string> ActorClassCache::FindClassesByName(const std::string& name) const {
    std::vector<std::string> found;
    for (const std::string& path : AllClasses()) {
        if (std::filesystem::path(path).stem().string() == name) found.push_back(path);
    }
    return found;
}

static void MergeSignature(ClassSignature& merged, const ClassSignature& own, const std::string& path, std::vector<std::string>* errors) {
    for (const SigVariable& variable : own.variables) {
        if (merged.FindVariable(variable.name)) {
            if (errors) errors->push_back("'" + path + "' declares the variable '" + variable.name + "' that a parent class already has");
            continue;
        }
        merged.variables.push_back(variable);
    }
    for (const SigFunction& function : own.functions) {
        bool replaced = false;
        for (SigFunction& existing : merged.functions) {
            if (existing.name == function.name) { existing = function; replaced = true; }
        }
        if (!replaced) merged.functions.push_back(function);
    }
    for (const SigEvent& event : own.events) {
        bool replaced = false;
        for (SigEvent& existing : merged.events) {
            if (existing.name == event.name) { existing = event; replaced = true; }
        }
        if (!replaced) merged.events.push_back(event);
    }
}

static std::string InheritanceKey(const ClassSignature& signature, const std::vector<ComponentDecl>& components) {
    std::string key = "parent\n";
    auto params = [&key](const std::vector<SigParam>& list) {
        for (const SigParam& p : list) key += p.name + ':' + p.type.ToText() + ',';
        key += ';';
    };
    for (const SigVariable& v : signature.variables) key += "v " + v.name + ':' + v.type.ToText() + '\n';
    for (const SigFunction& f : signature.functions) { key += "f " + f.name + ' '; params(f.params); params(f.returns); key += '\n'; }
    for (const SigEvent& e : signature.events) {
        key += "e " + e.name + ' ' + std::to_string((int)e.replication) + (e.unreliable ? "r" : "") + (e.anyone ? "a " : " ");
        params(e.params);
        key += '\n';
    }
    for (const ComponentDecl& c : components) key += "c " + c.id + ' ' + c.name + ' ' + c.componentType + '\n';
    return key;
}

void ActorClassCache::ApplyInheritance(const ActorClassChain& chain) {
    ClassSignature signature;
    std::vector<ComponentDecl> components;
    for (size_t level = 0; level < chain.levels.size(); level++) {
        const ActorAssetData& data = *chain.levels[level];
        if (level == 0) {
            const auto engine = engineComponents.find(data.parentClass);
            if (engine != engineComponents.end()) components = engine->second;
        }
        if ((level > 0 || !components.empty()) && data.behaviorContent) {
            IBehaviorContent& content = *data.behaviorContent;
            std::string key = InheritanceKey(signature, components);
            if (content.inheritedKey != key) {
                content.inheritedKey = std::move(key);
                content.inheritedSignature = signature;
                content.inheritedComponents = components;
                content.OnInheritedChanged();
                data.signatureComputed = false;
                data.signature = ClassSignature();
                data.exposedComputed = false;
                data.exposedVariables.clear();
            }
        }
        MergeSignature(signature, ActorAsset::GetSignature(data), chain.paths[level], nullptr);
        components.insert(components.end(), data.components.begin(), data.components.end());
    }
}

const ActorAssetData* ActorClassCache::LoadClass(const std::string& assetPath) {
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
    merged.clear();
    signatures.clear();
    cache.erase(CanonicalKey(assetPath));
}

void ActorClassCache::Clear() {
    merged.clear();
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
        const ActorAssetData* data = LoadClass(current);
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
    ApplyInheritance(chain);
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
            MergeSignature(built.signature, own, chain.paths[level], &built.errors);
        }
        found = signatures.emplace(key, std::move(built)).first;
    }
    if (errors) *errors = found->second.errors;
    return found->second.signature;
}

void ActorClassCache::SetEngineComponents(const std::string& base, std::vector<ComponentDecl> components) {
    engineComponents[base] = std::move(components);
    signatures.clear();
}

std::string ActorClassCache::EngineBaseOf(const std::string& classRef) {
    if (EngineClasses::IsName(EngineClasses::Canonical(classRef))) return EngineClasses::Canonical(classRef);
    if (!IsClassPath(classRef)) return EngineClasses::Actor;
    const ActorClassChain chain = ResolveChain(classRef);
    if (chain.levels.empty() || !EngineClasses::IsName(chain.levels.front()->parentClass)) return EngineClasses::Actor;
    return chain.levels.front()->parentClass;
}

bool ActorClassCache::IsSameOrDerived(const std::string& candidatePath, const std::string& basePath) {
    const std::string wanted = CanonicalKey(basePath);
    const ActorClassChain chain = ResolveChain(candidatePath);
    for (const std::string& path : chain.paths) {
        if (CanonicalKey(path) == wanted) return true;
    }
    return false;
}
