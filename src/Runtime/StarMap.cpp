#include "StarMap.h"
#include "Core/CookedFile.h"
#include "Core/SafeParse.h"
#include "Runtime/ComponentRegistry.h"
#include "Runtime/ComponentIds.h"
#include <fstream>
#include <sstream>
#include <vector>
#include <unordered_set>

namespace {

void EnsureInstanceIds(std::vector<ActorInstance>& instances) {
    std::unordered_set<std::string> used;
    for (size_t i = 0; i < instances.size(); i++) {
        ActorInstance& inst = instances[i];
        if (inst.id.empty()) {
            int occurrence = 0;
            for (size_t j = 0; j < i; j++) {
                if (instances[j].name == inst.name) occurrence++;
            }
            inst.id = ComponentIds::LegacyFromName(inst.name, occurrence);
        }
        while (used.count(inst.id)) inst.id = ComponentIds::Generate();
        used.insert(inst.id);
    }
}

}

bool StarMap::SaveToFile(const std::string& path) const {
    std::ofstream out(path);
    if (!out.is_open()) return false;
    return SaveToStream(out);
}

std::string StarMap::SerializeToString() const {
    std::ostringstream out;
    SaveToStream(out);
    return out.str();
}

bool StarMap::LoadFromString(const std::string& text) {
    std::istringstream in(text);
    return LoadFromStream(in);
}

bool StarMap::SaveToStream(std::ostream& out) const {
    out << "[StarMap]\n";
    out << "Version=" << formatVersion << "\n";
    out << "Name=" << mapName << "\n";
    out << "\n";

    out << "[Instances]\n";
    out << "Count=" << instances.size() << "\n";
    out << "\n";

    for (size_t i = 0; i < instances.size(); i++) {
        const ActorInstance& inst = instances[i];
        out << "[Instance" << i << "]\n";
        out << "Name=" << inst.name << "\n";
        out << "Class=" << inst.className << "\n";
        out << "Graph=" << inst.classAssetPath << "\n";
        out << "HasComponent=" << (inst.hasComponent ? "true" : "false") << "\n";
        out << "Id=" << inst.id << "\n";
        out << "ActorKind=" << inst.actorKind << "\n";
        if (!inst.overrides.empty()) {
            out << "OverrideCount=" << inst.overrides.size() << "\n";
            for (size_t o = 0; o < inst.overrides.size(); o++) {
                const ComponentOverride& ovr = inst.overrides[o];
                const std::string prefix = "Override" + std::to_string(o) + ".";
                out << prefix << "ComponentId=" << ovr.componentId << "\n";
                out << prefix << "Component=" << ovr.componentName << "\n";
                out << prefix << "FieldCount=" << ovr.fields.size() << "\n";
                size_t f = 0;
                for (const auto& kv : ovr.fields) {
                    out << prefix << "Field" << f << ".Key=" << kv.first << "\n";
                    out << prefix << "Field" << f << ".Value=" << kv.second << "\n";
                    f++;
                }
                out << prefix << "ArrayCount=" << ovr.arrayFields.size() << "\n";
                size_t a = 0;
                for (const auto& kv : ovr.arrayFields) {
                    out << prefix << "Array" << a << ".Key=" << kv.first << "\n";
                    out << prefix << "Array" << a << ".Count=" << kv.second.size() << "\n";
                    for (size_t item = 0; item < kv.second.size(); item++) {
                        out << prefix << "Array" << a << ".Item" << item << "=" << kv.second[item] << "\n";
                    }
                    a++;
                }
            }
        }
        if (inst.hasComponent) {
            out << "ComponentType=" << inst.component.componentType << "\n";
            const ComponentTypeInfo* typeInfo = ComponentRegistry::Get().Find(inst.component.componentType);
            if (typeInfo) {
                for (const ComponentFieldDesc& fd : typeInfo->fields) {
                    auto it = inst.component.fields.find(fd.key);
                    if (it == inst.component.fields.end() || it->second == fd.defaultValue) continue;
                    out << "Comp." << fd.key << "=" << it->second << "\n";
                }
            }
            for (const auto& kv : inst.component.arrayFields) {
                const auto& arr = kv.second;
                if (arr.empty()) continue;
                std::string key = std::string("Comp.") + kv.first;
                out << key << ".Count=" << arr.size() << "\n";
                for (size_t a = 0; a < arr.size(); a++) out << key << "." << a << "=" << arr[a] << "\n";
            }
        }
        out << "PosX=" << inst.posX << "\n";
        out << "PosY=" << inst.posY << "\n";
        out << "PosZ=" << inst.posZ << "\n";
        out << "RotX=" << inst.rotX << "\n";
        out << "RotY=" << inst.rotY << "\n";
        out << "RotZ=" << inst.rotZ << "\n";
        out << "ScaleX=" << inst.scaleX << "\n";
        out << "ScaleY=" << inst.scaleY << "\n";
        out << "ScaleZ=" << inst.scaleZ << "\n";
        out << "\n";
    }

    return true;
}

namespace {
    struct Section {
        std::string name;
        std::vector<std::pair<std::string, std::string>> entries;
    };

    std::vector<Section> ParseFile(std::istream& in) {
        std::vector<Section> sections;
        std::string line;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            if (line.front() == '[' && line.back() == ']') {
                sections.push_back({line.substr(1, line.size() - 2), {}});
                continue;
            }
            if (sections.empty()) continue;
            size_t sep = line.find('=');
            if (sep == std::string::npos) continue;
            sections.back().entries.push_back({line.substr(0, sep), line.substr(sep + 1)});
        }
        return sections;
    }

    const std::string* Find(const Section& s, const std::string& key) {
        for (const auto& e : s.entries) if (e.first == key) return &e.second;
        return nullptr;
    }
}

bool StarMap::LoadFromFile(const std::string& path) {
    std::unique_ptr<std::istream> stream = CookedFile::OpenStream(path);
    if (!stream) return false;
    std::istream& in = *stream;
    return LoadFromStream(in);
}

bool StarMap::LoadFromStream(std::istream& in) {
    instances.clear();
    auto sections = ParseFile(in);

    for (const Section& section : sections) {
        if (section.name == "StarMap") {
            if (const std::string* v = Find(section, "Name")) mapName = *v;
            if (const std::string* v = Find(section, "Version")) formatVersion = SafeParse::ToInt(*v);
        } else if (section.name != "Instances" && section.name.rfind("Instance", 0) == 0) {
            ActorInstance inst;
            if (const std::string* v = Find(section, "Name"))   inst.name  = *v;
            if (const std::string* v = Find(section, "Class"))  inst.className = *v;
            if (const std::string* v = Find(section, "Graph"))  inst.classAssetPath = *v;
            std::string legacyMesh;
            bool legacyCastsShadow = true;
            std::vector<std::string> legacyMaterials;
            if (const std::string* v = Find(section, "Mesh"))   legacyMesh = *v;
            if (const std::string* v = Find(section, "CastsShadow")) legacyCastsShadow = (*v == "true");
            if (const std::string* v = Find(section, "MaterialCount")) {
                int count = SafeParse::ToInt(*v);
                if (count > 0) legacyMaterials.resize((size_t)count);
                for (int m = 0; m < count; m++) {
                    if (const std::string* mv = Find(section, "Material" + std::to_string(m)))
                        legacyMaterials[m] = *mv;
                }
            }
            if (const std::string* v = Find(section, "HasComponent")) inst.hasComponent = (*v == "true");
            if (const std::string* v = Find(section, "ActorKind")) inst.actorKind = *v;
            if (const std::string* v = Find(section, "ComponentType")) inst.component.componentType = *v;
            if (inst.hasComponent) {
                std::unordered_set<std::string> consumedArrayKeys;
                for (const auto& entry : section.entries) {
                    const std::string& key = entry.first;
                    if (key.rfind("Comp.", 0) != 0) continue;
                    std::string compKey = key.substr(5);
                    if (compKey.size() > 6 && compKey.compare(compKey.size() - 6, 6, ".Count") == 0) {
                        std::string baseKey = compKey.substr(0, compKey.size() - 6);
                        int count = SafeParse::ToInt(entry.second);
                        consumedArrayKeys.insert(baseKey);
                        if (count > 0) {
                            std::vector<std::string> arr;
                            arr.resize((size_t)count);
                            for (int a = 0; a < count; a++) {
                                if (const std::string* av = Find(section, key.substr(0, key.size() - 6) + "." + std::to_string(a)))
                                    arr[(size_t)a] = *av;
                            }
                            inst.component.arrayFields[baseKey] = std::move(arr);
                        }
                    }
                }
                for (const auto& entry : section.entries) {
                    const std::string& key = entry.first;
                    if (key.rfind("Comp.", 0) != 0) continue;
                    std::string compKey = key.substr(5);
                    bool isArrayPart = false;
                    for (const std::string& baseKey : consumedArrayKeys) {
                        if (compKey == baseKey + ".Count" || compKey.rfind(baseKey + ".", 0) == 0) { isArrayPart = true; break; }
                    }
                    if (isArrayPart) continue;
                    inst.component.fields[compKey] = entry.second;
                }
            }
            if (!inst.hasComponent && inst.classAssetPath.empty() && (inst.className == "StaticMeshActor" || !legacyMesh.empty())) {
                inst.className = "Actor";
                inst.hasComponent = true;
                inst.component = ComponentDecl();
                inst.component.componentType = "MeshComponent";
                if (!legacyMesh.empty()) inst.component.fields["Mesh"] = legacyMesh;
                if (!legacyCastsShadow) inst.component.fields["MeshCastsShadow"] = "false";
                if (!legacyMaterials.empty()) inst.component.arrayFields["Material"] = legacyMaterials;
                if (inst.actorKind.empty()) inst.actorKind = "MeshActor";
            }
            if (const std::string* v = Find(section, "Id")) inst.id = *v;
            if (const std::string* v = Find(section, "OverrideCount")) {
                int overrideCount = SafeParse::ToInt(*v);
                for (int o = 0; o < overrideCount; o++) {
                    const std::string prefix = "Override" + std::to_string(o) + ".";
                    const std::string* componentName = Find(section, prefix + "Component");
                    const std::string* componentId = Find(section, prefix + "ComponentId");
                    if ((!componentName || componentName->empty()) && (!componentId || componentId->empty())) continue;
                    ComponentOverride ovr;
                    if (componentName) ovr.componentName = *componentName;
                    if (componentId) ovr.componentId = *componentId;
                    if (const std::string* fv = Find(section, prefix + "FieldCount")) {
                        int fieldCount = SafeParse::ToInt(*fv);
                        for (int f = 0; f < fieldCount; f++) {
                            const std::string fieldPrefix = prefix + "Field" + std::to_string(f);
                            const std::string* key = Find(section, fieldPrefix + ".Key");
                            const std::string* value = Find(section, fieldPrefix + ".Value");
                            if (key && value) ovr.fields[*key] = *value;
                        }
                    }
                    if (const std::string* av = Find(section, prefix + "ArrayCount")) {
                        int arrayCount = SafeParse::ToInt(*av);
                        for (int a = 0; a < arrayCount; a++) {
                            const std::string arrayPrefix = prefix + "Array" + std::to_string(a);
                            const std::string* key = Find(section, arrayPrefix + ".Key");
                            if (!key) continue;
                            std::vector<std::string> items;
                            if (const std::string* cv = Find(section, arrayPrefix + ".Count")) {
                                int itemCount = SafeParse::ToInt(*cv);
                                if (itemCount > 0) items.resize((size_t)itemCount);
                                for (int item = 0; item < itemCount; item++) {
                                    if (const std::string* iv = Find(section, arrayPrefix + ".Item" + std::to_string(item))) items[item] = *iv;
                                }
                            }
                            ovr.arrayFields[*key] = items;
                        }
                    }
                    inst.overrides.push_back(ovr);
                }
            }
            if (const std::string* v = Find(section, "PosX"))   inst.posX   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "PosY"))   inst.posY   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "PosZ"))   inst.posZ   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "RotX"))   inst.rotX   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "RotY"))   inst.rotY   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "RotZ"))   inst.rotZ   = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "ScaleX")) inst.scaleX = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "ScaleY")) inst.scaleY = SafeParse::ToFloat(*v);
            if (const std::string* v = Find(section, "ScaleZ")) inst.scaleZ = SafeParse::ToFloat(*v);
            instances.push_back(inst);
        }
    }

    EnsureInstanceIds(instances);
    return true;
}

void StarMap::AddInstance(const ActorInstance& instance) {
    instances.push_back(instance);
    ActorInstance& added = instances.back();
    bool duplicate = false;
    for (size_t i = 0; i + 1 < instances.size(); i++) {
        if (instances[i].id == added.id) duplicate = true;
    }
    if (added.id.empty() || duplicate) added.id = ComponentIds::Generate();
}

void StarMap::RemoveInstance(size_t index) {
    if (index < instances.size()) instances.erase(instances.begin() + index);
}