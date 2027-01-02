#include "StarMap.h"
#include "Core/ContentPathResolver.h"
#include "Core/CookedFile.h"
#include "Core/SafeParse.h"
#include "Runtime/ComponentRegistry.h"
#include "Runtime/ComponentIds.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <utility>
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

namespace {

std::string FormatVec3(float x, float y, float z) {
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "%.9g,%.9g,%.9g", x, y, z);
    return buffer;
}

bool ParseVec3(const std::string& text, float& x, float& y, float& z) {
    size_t first = text.find(',');
    size_t second = first == std::string::npos ? std::string::npos : text.find(',', first + 1);
    if (second == std::string::npos) return false;
    x = SafeParse::ToFloat(text.substr(0, first));
    y = SafeParse::ToFloat(text.substr(first + 1, second - first - 1));
    z = SafeParse::ToFloat(text.substr(second + 1));
    return true;
}

void WriteCompFields(std::ostream& out, const std::string& prefix, const ComponentDecl& comp) {
    const ComponentTypeInfo* typeInfo = ComponentRegistry::Get().Find(comp.componentType);
    if (typeInfo) {
        for (const ComponentFieldDesc& fd : typeInfo->fields) {
            auto it = comp.fields.find(fd.key);
            if (it == comp.fields.end() || it->second == fd.defaultValue) continue;
            out << prefix << fd.key << "=" << it->second << "\n";
        }
    } else {
        for (const auto& kv : comp.fields) out << prefix << kv.first << "=" << kv.second << "\n";
    }
    for (const auto& kv : comp.arrayFields) {
        const auto& arr = kv.second;
        if (arr.empty()) continue;
        std::string key = prefix + kv.first;
        out << key << ".Count=" << arr.size() << "\n";
        for (size_t a = 0; a < arr.size(); a++) out << key << "." << a << "=" << arr[a] << "\n";
    }
}

void WriteInlineComponent(std::ostream& out, const std::string& prefix, const ComponentDecl& comp) {
    out << prefix << "Type=" << comp.componentType << "\n";
    out << prefix << "Name=" << comp.name << "\n";
    out << prefix << "Id=" << comp.id << "\n";
    if (!comp.parentId.empty()) out << prefix << "ParentId=" << comp.parentId << "\n";
    if (comp.posX != 0 || comp.posY != 0 || comp.posZ != 0) out << prefix << "Pos=" << FormatVec3(comp.posX, comp.posY, comp.posZ) << "\n";
    if (comp.rotX != 0 || comp.rotY != 0 || comp.rotZ != 0) out << prefix << "Rot=" << FormatVec3(comp.rotX, comp.rotY, comp.rotZ) << "\n";
    if (comp.scaleX != 1 || comp.scaleY != 1 || comp.scaleZ != 1) out << prefix << "Scale=" << FormatVec3(comp.scaleX, comp.scaleY, comp.scaleZ) << "\n";
    WriteCompFields(out, prefix + "Comp.", comp);
}

}

namespace {

std::string NormalizedSourcePath(const std::string& path) {
    std::string normalized = ContentPathResolver::MakeRelative(path);
    for (char& c : normalized) {
        if (c == '\\') c = '/';
    }
    return normalized;
}

}

bool StarMap::SaveToFile(const std::string& path) const {
    StarMap stored;
    if (!sourcePath.empty() && stored.LoadFromFile(sourcePath)) mapActor = stored.mapActor;
    std::ofstream out(path);
    if (!out.is_open()) return false;
    if (!SaveToStream(out)) return false;
    sourcePath = NormalizedSourcePath(path);
    return true;
}

std::string StarMap::SerializeToString() const {
    std::ostringstream out;
    SaveToStream(out);
    return out.str();
}

bool StarMap::WriteMapActor(const std::string& path, const std::string& text) {
    StarMap map;
    if (!map.LoadFromFile(path)) return false;
    map.mapActor = text;
    std::ofstream out(ContentPathResolver::Resolve(path));
    return out.is_open() && map.SaveToStream(out);
}

bool StarMap::LoadFromString(const std::string& text) {
    std::istringstream in(text);
    return LoadFromStream(in);
}

bool StarMap::SaveToStream(std::ostream& out) const {
    out << "[StarMap]\n";
    out << "Version=" << formatVersion << "\n";
    out << "Name=" << mapName << "\n";
    if (!modeActor.empty()) out << "ModeActor=" << modeActor << "\n";
    out << "\n";
    if (!mapActor.empty()) {
        out << "[MapActor]\n";
        std::istringstream lines(mapActor);
        std::string line;
        while (std::getline(lines, line)) out << "L=" << line << "\n";
        out << "\n";
    }

    out << "[Instances]\n";
    out << "Count=" << instances.size() << "\n";
    out << "\n";

    for (size_t i = 0; i < instances.size(); i++) {
        const ActorInstance& inst = instances[i];
        out << "[Instance" << i << "]\n";
        out << "Name=" << inst.name << "\n";
        out << "Class=" << inst.className << "\n";
        out << "Graph=" << inst.classAssetPath << "\n";
        out << "Id=" << inst.id << "\n";
        out << "ActorKind=" << inst.actorKind << "\n";
        if (!inst.variableOverrides.empty()) {
            out << "VariableCount=" << inst.variableOverrides.size() << "\n";
            for (size_t v = 0; v < inst.variableOverrides.size(); v++) {
                const VariableOverride& var = inst.variableOverrides[v];
                const std::string prefix = "Variable" + std::to_string(v) + ".";
                out << prefix << "Name=" << var.name << "\n";
                out << prefix << "IsArray=" << (var.isArray ? "true" : "false") << "\n";
                if (var.isArray) {
                    out << prefix << "Count=" << var.arrayValues.size() << "\n";
                    for (size_t item = 0; item < var.arrayValues.size(); item++) {
                        out << prefix << "Item" << item << "=" << var.arrayValues[item] << "\n";
                    }
                } else {
                    out << prefix << "Value=" << var.value << "\n";
                }
            }
        }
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
        if (!inst.components.empty()) {
            out << "InlineCount=" << inst.components.size() << "\n";
            for (size_t c = 0; c < inst.components.size(); c++) {
                WriteInlineComponent(out, "Inline" + std::to_string(c) + ".", inst.components[c]);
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
        if (inst.replicates >= 0) out << "ActorReplicates=" << inst.replicates << "\n";
        if (inst.replicateMovement >= 0) out << "ReplicateMovement=" << inst.replicateMovement << "\n";
        if (inst.extrapolateMovement >= 0) out << "ExtrapolateMovement=" << inst.extrapolateMovement << "\n";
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

    void ReadCompFields(const Section& section, const std::string& prefix, ComponentDecl& comp) {
        std::unordered_set<std::string> arrayKeys;
        for (const auto& entry : section.entries) {
            const std::string& key = entry.first;
            if (key.rfind(prefix, 0) != 0) continue;
            std::string compKey = key.substr(prefix.size());
            if (compKey.size() > 6 && compKey.compare(compKey.size() - 6, 6, ".Count") == 0) {
                std::string baseKey = compKey.substr(0, compKey.size() - 6);
                int count = SafeParse::ToInt(entry.second);
                arrayKeys.insert(baseKey);
                if (count > 0) {
                    std::vector<std::string> arr((size_t)count);
                    for (int a = 0; a < count; a++) {
                        if (const std::string* av = Find(section, prefix + baseKey + "." + std::to_string(a))) arr[(size_t)a] = *av;
                    }
                    comp.arrayFields[baseKey] = std::move(arr);
                }
            }
        }
        for (const auto& entry : section.entries) {
            const std::string& key = entry.first;
            if (key.rfind(prefix, 0) != 0) continue;
            std::string compKey = key.substr(prefix.size());
            bool isArrayPart = false;
            for (const std::string& baseKey : arrayKeys) {
                if (compKey == baseKey + ".Count" || compKey.rfind(baseKey + ".", 0) == 0) { isArrayPart = true; break; }
            }
            if (!isArrayPart) comp.fields[compKey] = entry.second;
        }
    }

    void ReadInlineComponent(const Section& section, const std::string& prefix, ComponentDecl& comp) {
        if (const std::string* v = Find(section, prefix + "Type")) comp.componentType = *v;
        if (const std::string* v = Find(section, prefix + "Name")) comp.name = *v;
        if (const std::string* v = Find(section, prefix + "Id")) comp.id = *v;
        if (const std::string* v = Find(section, prefix + "ParentId")) comp.parentId = *v;
        if (comp.name.empty()) comp.name = comp.componentType;
        if (const std::string* v = Find(section, prefix + "Pos")) ParseVec3(*v, comp.posX, comp.posY, comp.posZ);
        if (const std::string* v = Find(section, prefix + "Rot")) ParseVec3(*v, comp.rotX, comp.rotY, comp.rotZ);
        if (const std::string* v = Find(section, prefix + "Scale")) ParseVec3(*v, comp.scaleX, comp.scaleY, comp.scaleZ);
        ReadCompFields(section, prefix + "Comp.", comp);
    }
}

bool StarMap::LoadFromFile(const std::string& path) {
    std::unique_ptr<std::istream> stream = CookedFile::OpenStream(path);
    if (!stream) return false;
    std::istream& in = *stream;
    if (!LoadFromStream(in)) return false;
    sourcePath = NormalizedSourcePath(path);
    return true;
}

bool StarMap::LoadFromStream(std::istream& in) {
    instances.clear();
    mapActor.clear();
    modeActor.clear();
    auto sections = ParseFile(in);

    for (const Section& section : sections) {
        if (section.name == "StarMap") {
            if (const std::string* v = Find(section, "Name")) mapName = *v;
            if (const std::string* v = Find(section, "Version")) formatVersion = SafeParse::ToInt(*v);
            if (const std::string* v = Find(section, "ModeActor")) modeActor = *v;
        } else if (section.name == "MapActor") {
            for (const auto& entry : section.entries) {
                if (entry.first == "L") mapActor += entry.second + "\n";
            }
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
            if (const std::string* v = Find(section, "ActorKind")) inst.actorKind = *v;

            if (const std::string* v = Find(section, "InlineCount")) {
                int inlineCount = SafeParse::ToInt(*v);
                for (int c = 0; c < inlineCount; c++) {
                    ComponentDecl comp;
                    ReadInlineComponent(section, "Inline" + std::to_string(c) + ".", comp);
                    inst.components.push_back(comp);
                }
            } else {
                const std::string* legacyType = Find(section, "ComponentType");
                const std::string* legacyHas = Find(section, "HasComponent");
                if (legacyHas && *legacyHas == "true" && legacyType && !legacyType->empty()) {
                    ComponentDecl comp;
                    comp.componentType = *legacyType;
                    comp.name = *legacyType;
                    ReadCompFields(section, "Comp.", comp);
                    inst.components.push_back(comp);
                } else if (inst.classAssetPath.empty() && (inst.className == "StaticMeshActor" || !legacyMesh.empty())) {
                    inst.className = "Actor";
                    ComponentDecl comp;
                    comp.componentType = "MeshComponent";
                    comp.name = "MeshComponent";
                    if (!legacyMesh.empty()) comp.fields["Mesh"] = legacyMesh;
                    if (!legacyCastsShadow) comp.fields["MeshCastsShadow"] = "false";
                    if (!legacyMaterials.empty()) comp.arrayFields["Material"] = legacyMaterials;
                    inst.components.push_back(comp);
                    if (inst.actorKind.empty()) inst.actorKind = "MeshActor";
                }
            }
            ComponentIds::EnsureIds(inst.components);
            if (const std::string* v = Find(section, "Id")) inst.id = *v;
            if (const std::string* v = Find(section, "VariableCount")) {
                int variableCount = SafeParse::ToInt(*v);
                for (int n = 0; n < variableCount; n++) {
                    const std::string prefix = "Variable" + std::to_string(n) + ".";
                    const std::string* name = Find(section, prefix + "Name");
                    if (!name || name->empty()) continue;
                    VariableOverride var;
                    var.name = *name;
                    if (const std::string* arr = Find(section, prefix + "IsArray")) var.isArray = (*arr == "true");
                    if (var.isArray) {
                        if (const std::string* count = Find(section, prefix + "Count")) {
                            int itemCount = SafeParse::ToInt(*count);
                            if (itemCount > 0) var.arrayValues.resize((size_t)itemCount);
                            for (int item = 0; item < itemCount; item++) {
                                if (const std::string* iv = Find(section, prefix + "Item" + std::to_string(item))) var.arrayValues[(size_t)item] = *iv;
                            }
                        }
                    } else if (const std::string* value = Find(section, prefix + "Value")) {
                        var.value = *value;
                    }
                    inst.variableOverrides.push_back(var);
                }
            }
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
            if (const std::string* v = Find(section, "ActorReplicates")) inst.replicates = *v == "1" ? 1 : 0;
            if (const std::string* v = Find(section, "ReplicateMovement")) inst.replicateMovement = *v == "1" ? 1 : 0;
            if (const std::string* v = Find(section, "ExtrapolateMovement")) inst.extrapolateMovement = *v == "1" ? 1 : 0;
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