#include "ActorAsset.h"
#include "EngineClasses.h"
#include "ActorBehavior.h"
#include "ComponentRegistry.h"
#include "ComponentIds.h"
#include "Core/ContentPathResolver.h"
#include "Core/CookedFile.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Core/SafeParse.h"
#include "raylib.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_set>

using SectionFileIO::ParsedSection;
using SectionFileIO::FindEntry;

ActorAssetData::~ActorAssetData() {
    delete behaviorContent;
}

namespace ActorAsset {

void WriteHeader(std::ostream& out, const ActorAssetHeader& header) {
    out << "[Actor]\n";
    out << "Version=" << header.version << "\n";
    out << "Name=" << header.assetName << "\n";
    out << "ParentClass=" << header.parentClass << "\n";
    out << "ProgrammingInterface=" << header.programmingInterface << "\n";
    out << "\n";
}

void WriteSettings(std::ostream& out, const ActorSettings& settings) {
    const ActorSettings defaults;
    if (settings == defaults) return;
    out << "[ActorSettings]\n";
    if (settings.movementSpeed != defaults.movementSpeed) out << "MovementSpeed=" << settings.movementSpeed << "\n";
    if (settings.acceleration != defaults.acceleration) out << "Acceleration=" << settings.acceleration << "\n";
    if (settings.brakingDeceleration != defaults.brakingDeceleration) out << "BrakingDeceleration=" << settings.brakingDeceleration << "\n";
    if (settings.mass != defaults.mass) out << "Mass=" << settings.mass << "\n";
    if (settings.showMouseCursor != defaults.showMouseCursor) out << "ShowMouseCursor=" << (settings.showMouseCursor ? "true" : "false") << "\n";
    if (settings.useControlYaw != defaults.useControlYaw) out << "UseControlYaw=" << (settings.useControlYaw ? "true" : "false") << "\n";
    if (settings.useControlPitch != defaults.useControlPitch) out << "UseControlPitch=" << (settings.useControlPitch ? "true" : "false") << "\n";
    if (settings.useControlRoll != defaults.useControlRoll) out << "UseControlRoll=" << (settings.useControlRoll ? "true" : "false") << "\n";
    if (settings.replicates != defaults.replicates) out << "ActorReplicates=" << (settings.replicates ? "true" : "false") << "\n";
    if (settings.replicateMovement != defaults.replicateMovement) out << "ReplicateMovement=" << (settings.replicateMovement ? "true" : "false") << "\n";
    if (settings.extrapolateMovement != defaults.extrapolateMovement) out << "ExtrapolateMovement=" << (settings.extrapolateMovement ? "true" : "false") << "\n";
    if (settings.tickRate != defaults.tickRate) out << "TickRate=" << settings.tickRate << "\n";
    if (settings.maxTickDistance != defaults.maxTickDistance) out << "MaxTickDistance=" << settings.maxTickDistance << "\n";
    if (settings.farTickRate != defaults.farTickRate) out << "FarTickRate=" << settings.farTickRate << "\n";
    if (settings.maxDrawDistance != defaults.maxDrawDistance) out << "MaxDrawDistance=" << settings.maxDrawDistance << "\n";
    if (settings.playerClass != defaults.playerClass) out << "PlayerClass=" << settings.playerClass << "\n";
    out << "\n";
}

void WriteComponents(std::ostream& out, const std::vector<ComponentDecl>& components) {
    out << "[Components]\n";
    out << "Count=" << components.size() << "\n";
    out << "\n";
    for (size_t i = 0; i < components.size(); i++) {
        const ComponentDecl& comp = components[i];
        out << "[Component" << comp.name << "]\n";
        out << "Type=" << comp.componentType << "\n";
        out << "Name=" << comp.name << "\n";
        out << "Id=" << comp.id << "\n";
        out << "ParentId=" << comp.parentId << "\n";
        if (comp.posX != 0.0f) out << "PosX=" << comp.posX << "\n";
        if (comp.posY != 0.0f) out << "PosY=" << comp.posY << "\n";
        if (comp.posZ != 0.0f) out << "PosZ=" << comp.posZ << "\n";
        if (comp.rotX != 0.0f) out << "RotX=" << comp.rotX << "\n";
        if (comp.rotY != 0.0f) out << "RotY=" << comp.rotY << "\n";
        if (comp.rotZ != 0.0f) out << "RotZ=" << comp.rotZ << "\n";
        if (comp.scaleX != 1.0f) out << "ScaleX=" << comp.scaleX << "\n";
        if (comp.scaleY != 1.0f) out << "ScaleY=" << comp.scaleY << "\n";
        if (comp.scaleZ != 1.0f) out << "ScaleZ=" << comp.scaleZ << "\n";
        const ComponentTypeInfo* typeInfo = ComponentRegistry::Get().Find(comp.componentType);
        if (typeInfo) {
            for (const ComponentFieldDesc& f : typeInfo->fields) {
                auto it = comp.fields.find(f.key);
                if (it == comp.fields.end() || it->second == f.defaultValue) continue;
                out << f.key << "=" << it->second << "\n";
            }
        }
        for (const auto& kv : comp.arrayFields) {
            const auto& arr = kv.second;
            if (!arr.empty()) {
                out << kv.first << "Count=" << arr.size() << "\n";
                for (size_t m = 0; m < arr.size(); m++) out << kv.first << m << "=" << arr[m] << "\n";
            }
        }
        {
            std::string savable;
            for (const auto& kv : comp.savableFields) {
                if (kv.second.empty()) continue;
                if (!savable.empty()) savable += ",";
                savable += kv.first + ":" + kv.second;
            }
            out << "SavableFields=" << savable << "\n";
        }
        out << "\n";
    }
}

ActorAssetHeader ReadHeader(const std::vector<ParsedSection>& sections) {
    ActorAssetHeader header;
    for (const ParsedSection& section : sections) {
        if (section.name == "Actor") {
            header.found = true;
            if (const std::string* v = FindEntry(section, "Version")) header.version = SafeParse::ToInt(*v);
            if (const std::string* v = FindEntry(section, "Name")) header.assetName = *v;
            if (const std::string* v = FindEntry(section, "ParentClass")) header.parentClass = *v;
            if (const std::string* v = FindEntry(section, "ProgrammingInterface")) header.programmingInterface = *v;
            return header;
        }
    }

    if (!sections.empty()) {
        const ParsedSection& first = sections.front();
        if (const ProgrammingInterfaceInfo* legacy = ProgrammingInterfaceRegistry::Get().FindByLegacyActorSection(first.name)) {
            header.found = true;
            header.isLegacy = true;
            header.legacySection = first.name;
            header.programmingInterface = legacy->name;
            if (const std::string* v = FindEntry(first, "Version")) header.version = SafeParse::ToInt(*v);
            if (const std::string* v = FindEntry(first, "Name")) header.assetName = *v;
            if (const std::string* v = FindEntry(first, "ParentClass")) header.parentClass = *v;
        }
    }
    return header;
}

static float ReadSettingFloat(const ParsedSection& section, const char* key, float fallback) {
    const std::string* v = FindEntry(section, key);
    if (!v) return fallback;
    float value = SafeParse::ToFloat(*v, fallback);
    if (!std::isfinite(value) || value < 0.0f || value > 1.0e9f) return fallback;
    return value;
}

static bool ReadSettingBool(const ParsedSection& section, const char* key, bool fallback) {
    const std::string* v = FindEntry(section, key);
    if (!v) return fallback;
    if (*v == "true" || *v == "1") return true;
    if (*v == "false" || *v == "0") return false;
    return fallback;
}

ActorSettings ReadSettings(const std::vector<ParsedSection>& sections) {
    ActorSettings settings;
    for (const ParsedSection& section : sections) {
        if (section.name != "ActorSettings") continue;
        settings.movementSpeed = ReadSettingFloat(section, "MovementSpeed", settings.movementSpeed);
        settings.acceleration = ReadSettingFloat(section, "Acceleration", settings.acceleration);
        settings.brakingDeceleration = ReadSettingFloat(section, "BrakingDeceleration", settings.brakingDeceleration);
        settings.mass = ReadSettingFloat(section, "Mass", settings.mass);
        settings.showMouseCursor = ReadSettingBool(section, "ShowMouseCursor", settings.showMouseCursor);
        settings.useControlYaw = ReadSettingBool(section, "UseControlYaw", settings.useControlYaw);
        settings.useControlPitch = ReadSettingBool(section, "UseControlPitch", settings.useControlPitch);
        settings.useControlRoll = ReadSettingBool(section, "UseControlRoll", settings.useControlRoll);
        settings.replicates = ReadSettingBool(section, "ActorReplicates", settings.replicates);
        settings.replicateMovement = ReadSettingBool(section, "ReplicateMovement", settings.replicateMovement);
        settings.extrapolateMovement = ReadSettingBool(section, "ExtrapolateMovement", settings.extrapolateMovement);
        settings.tickRate = ReadSettingFloat(section, "TickRate", settings.tickRate);
        settings.maxTickDistance = ReadSettingFloat(section, "MaxTickDistance", settings.maxTickDistance);
        settings.farTickRate = ReadSettingFloat(section, "FarTickRate", settings.farTickRate);
        settings.maxDrawDistance = ReadSettingFloat(section, "MaxDrawDistance", settings.maxDrawDistance);
        if (const std::string* v = FindEntry(section, "PlayerClass")) settings.playerClass = *v;
        break;
    }
    return settings;
}

void ReadComponents(const std::vector<ParsedSection>& sections, std::vector<ComponentDecl>& outComponents) {
    outComponents.clear();
    std::vector<std::string> legacyParents;
    for (const ParsedSection& section : sections) {
        if (section.name == "Components" || section.name.rfind("Component", 0) != 0) continue;

        ComponentDecl comp;
        if (const std::string* v = FindEntry(section, "Type")) comp.componentType = *v;
        if (const std::string* v = FindEntry(section, "Name")) comp.name = *v;
        if (const std::string* v = FindEntry(section, "Id")) comp.id = *v;
        if (const std::string* v = FindEntry(section, "ParentId")) comp.parentId = *v;
        legacyParents.push_back(FindEntry(section, "Parent") ? *FindEntry(section, "Parent") : std::string());
        if (const std::string* v = FindEntry(section, "PosX")) comp.posX = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "PosY")) comp.posY = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "PosZ")) comp.posZ = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "RotX")) comp.rotX = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "RotY")) comp.rotY = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "RotZ")) comp.rotZ = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "ScaleX")) comp.scaleX = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "ScaleY")) comp.scaleY = SafeParse::ToFloat(*v);
        if (const std::string* v = FindEntry(section, "ScaleZ")) comp.scaleZ = SafeParse::ToFloat(*v);
        std::unordered_set<std::string> consumed = {
            "Type", "Name", "Parent", "Id", "ParentId", "PosX", "PosY", "PosZ", "RotX", "RotY", "RotZ",
            "ScaleX", "ScaleY", "ScaleZ", "SavableFields"
        };
        for (const auto& entry : section.entries) {
            const std::string& key = entry.first;
            if (key.size() > 5 && key.compare(key.size() - 5, 5, "Count") == 0) {
                std::string baseKey = key.substr(0, key.size() - 5);
                int count = SafeParse::ToInt(entry.second);
                consumed.insert(key);
                if (count > 0) {
                    std::vector<std::string> arr;
                    arr.resize((size_t)count);
                    for (int m = 0; m < count; m++) {
                        std::string elemKey = baseKey + std::to_string(m);
                        consumed.insert(elemKey);
                        if (const std::string* mv = FindEntry(section, elemKey)) arr[(size_t)m] = *mv;
                    }
                    comp.arrayFields[baseKey] = std::move(arr);
                }
            }
        }
        for (const auto& entry : section.entries) {
            if (consumed.count(entry.first)) continue;
            comp.fields[entry.first] = entry.second;
        }
        if (const std::string* v = FindEntry(section, "SavableFields")) {
            std::stringstream ss(*v);
            std::string entry;
            while (std::getline(ss, entry, ',')) {
                size_t colon = entry.find(':');
                if (colon == std::string::npos) continue;
                comp.savableFields[entry.substr(0, colon)] = entry.substr(colon + 1);
            }
        }
        outComponents.push_back(comp);
    }

    ComponentIds::EnsureIds(outComponents);
    for (size_t i = 0; i < outComponents.size() && i < legacyParents.size(); i++) {
        if (!outComponents[i].parentId.empty() || legacyParents[i].empty()) continue;
        for (const ComponentDecl& candidate : outComponents) {
            if (candidate.name == legacyParents[i]) {
                outComponents[i].parentId = candidate.id;
                break;
            }
        }
    }
}

static const std::pair<const char*, float ActorSettings::*> kFloatSettings[] = {
    { "MovementSpeed", &ActorSettings::movementSpeed }, { "Acceleration", &ActorSettings::acceleration },
    { "BrakingDeceleration", &ActorSettings::brakingDeceleration }, { "Mass", &ActorSettings::mass },
    { "TickRate", &ActorSettings::tickRate }, { "MaxTickDistance", &ActorSettings::maxTickDistance },
    { "FarTickRate", &ActorSettings::farTickRate }, { "MaxDrawDistance", &ActorSettings::maxDrawDistance } };
static const std::pair<const char*, bool ActorSettings::*> kBoolSettings[] = {
    { "ShowMouseCursor", &ActorSettings::showMouseCursor }, { "UseControlYaw", &ActorSettings::useControlYaw },
    { "UseControlPitch", &ActorSettings::useControlPitch }, { "UseControlRoll", &ActorSettings::useControlRoll },
    { "ActorReplicates", &ActorSettings::replicates }, { "ReplicateMovement", &ActorSettings::replicateMovement },
    { "ExtrapolateMovement", &ActorSettings::extrapolateMovement } };

static std::string Escape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

static std::string Unescape(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] != '\\' || i + 1 >= text.size()) { out += text[i]; continue; }
        const char next = text[++i];
        out += next == 'n' ? '\n' : next == 'r' ? '\r' : next;
    }
    return out;
}

void ApplySettingOverrides(ActorSettings& settings, const std::map<std::string, std::string>& values) {
    for (const auto& field : kFloatSettings) {
        auto it = values.find(field.first);
        if (it != values.end()) settings.*field.second = SafeParse::ToFloat(it->second);
    }
    for (const auto& field : kBoolSettings) {
        auto it = values.find(field.first);
        if (it != values.end()) settings.*field.second = it->second == "true";
    }
    const auto playerClass = values.find("PlayerClass");
    if (playerClass != values.end()) settings.playerClass = playerClass->second;
}

std::map<std::string, std::string> DiffSettings(const ActorSettings& parent, const ActorSettings& child) {
    std::map<std::string, std::string> out;
    for (const auto& field : kFloatSettings) {
        if (parent.*field.second == child.*field.second) continue;
        std::ostringstream text;
        text << child.*field.second;
        out[field.first] = text.str();
    }
    for (const auto& field : kBoolSettings) {
        if (parent.*field.second != child.*field.second) out[field.first] = child.*field.second ? "true" : "false";
    }
    if (parent.playerClass != child.playerClass) out["PlayerClass"] = child.playerClass;
    return out;
}

void WriteOverrides(std::ostream& out, const ClassOverrides& overrides) {
    if (!overrides.settings.empty()) {
        out << "[OverrideSettings]\n";
        for (const auto& entry : overrides.settings) out << entry.first << "=" << Escape(entry.second) << "\n";
        out << "\n";
    }
    int index = 0;
    for (const ComponentOverride& component : overrides.values.overrides) {
        out << "[OverrideComponent" << index++ << "]\n";
        out << "Id=" << component.componentId << "\n";
        out << "Name=" << Escape(component.componentName) << "\n";
        for (const auto& field : component.fields) out << "Field." << field.first << "=" << Escape(field.second) << "\n";
        for (const auto& array : component.arrayFields) {
            out << "Array=" << array.first << "\n";
            for (const std::string& item : array.second) out << "Item=" << Escape(item) << "\n";
        }
        out << "\n";
    }
    index = 0;
    for (const VariableOverride& variable : overrides.values.variableOverrides) {
        out << "[OverrideVariable" << index++ << "]\n";
        out << "Name=" << variable.name << "\n";
        if (variable.isArray) {
            out << "IsArray=true\n";
            for (const std::string& item : variable.arrayValues) out << "Item=" << Escape(item) << "\n";
        } else {
            out << "Value=" << Escape(variable.value) << "\n";
        }
        out << "\n";
    }
}

ClassOverrides ReadOverrides(const std::vector<SectionFileIO::ParsedSection>& sections) {
    ClassOverrides result;
    for (const auto& section : sections) {
        if (section.name == "OverrideSettings" || section.name == "ActorSettings") {
            for (const auto& entry : section.entries) result.settings[entry.first] = Unescape(entry.second);
        } else if (section.name.rfind("OverrideComponent", 0) == 0) {
            ComponentOverride component;
            std::string array;
            for (const auto& entry : section.entries) {
                if (entry.first == "Id") component.componentId = entry.second;
                else if (entry.first == "Name") component.componentName = Unescape(entry.second);
                else if (entry.first == "Array") { array = entry.second; component.arrayFields[array].clear(); }
                else if (entry.first == "Item" && !array.empty()) component.arrayFields[array].push_back(Unescape(entry.second));
                else if (entry.first.rfind("Field.", 0) == 0) component.fields[entry.first.substr(6)] = Unescape(entry.second);
            }
            result.values.overrides.push_back(std::move(component));
        } else if (section.name.rfind("OverrideVariable", 0) == 0) {
            VariableOverride variable;
            for (const auto& entry : section.entries) {
                if (entry.first == "Name") variable.name = entry.second;
                else if (entry.first == "IsArray") variable.isArray = entry.second == "true";
                else if (entry.first == "Value") variable.value = Unescape(entry.second);
                else if (entry.first == "Item") variable.arrayValues.push_back(Unescape(entry.second));
            }
            result.values.variableOverrides.push_back(std::move(variable));
        }
    }
    return result;
}

bool Write(std::ostream& out, const ActorAssetData& data) {
    ActorAssetHeader header;
    header.assetName = data.assetName;
    header.parentClass = data.parentClass;
    header.programmingInterface = data.programmingInterface;
    WriteHeader(out, header);
    const bool child = data.parentClass.size() > 10 && data.parentClass.compare(data.parentClass.size() - 10, 10, ".staractor") == 0;
    if (!child) WriteSettings(out, data.settings);
    WriteComponents(out, data.components);
    if (child) WriteOverrides(out, data.overrides);

    if (!data.programmingInterface.empty() && data.behaviorContent) {
        const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(data.programmingInterface);
        if (provider && provider->saveActorContent) provider->saveActorContent(out, *data.behaviorContent, ContentPrefix);
    }
    return true;
}

bool Save(const std::string& path, const ActorAssetData& data) {
    std::string resolvedPath = ContentPathResolver::Resolve(path);
    std::ofstream out(resolvedPath);
    if (!out.is_open()) {
        TraceLog(LOG_WARNING, "ActorAsset: failed to open \"%s\" for writing", resolvedPath.c_str());
        return false;
    }
    return Write(out, data);
}

bool Read(std::istream& in, ActorAssetData& outData, bool loadBehavior) {
    std::vector<ParsedSection> sections = SectionFileIO::ParseSections(in);
    ActorAssetHeader header = ReadHeader(sections);
    if (!header.found) return false;

    outData.assetName = header.assetName;
    outData.parentClass = header.parentClass;
    outData.parentClass = EngineClasses::Canonical(outData.parentClass);
    outData.programmingInterface = header.programmingInterface;
    outData.settings = ReadSettings(sections);
    ReadComponents(sections, outData.components);
    outData.overrides = ReadOverrides(sections);

    delete outData.behaviorContent;
    outData.behaviorContent = nullptr;
    if (loadBehavior && !header.programmingInterface.empty()) {
        const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(header.programmingInterface);
        if (provider && provider->loadActorContent) {
            outData.behaviorContent = provider->loadActorContent(sections, header.isLegacy ? std::string() : std::string(ContentPrefix));
            if (outData.behaviorContent) {
                outData.behaviorContent->scriptParent = outData.parentClass;
                outData.behaviorContent->SetParentClass(outData.parentClass);
            }
        }
    }
    return true;
}

bool Load(const std::string& path, ActorAssetData& outData, bool loadBehavior) {
    std::unique_ptr<std::istream> stream = CookedFile::OpenStream(path);
    if (!stream) return false;
    std::istream& in = *stream;
    return Read(in, outData, loadBehavior);
}

std::string PeekInterface(const std::string& path) {
    std::unique_ptr<std::istream> stream = CookedFile::OpenStream(path);
    if (!stream) return std::string();
    std::istream& in = *stream;
    ActorAssetHeader header = ReadHeader(SectionFileIO::ParseSections(in));
    return header.found ? header.programmingInterface : std::string();
}

ActorBehavior* CreateBehavior(const ActorAssetData& data) {
    if (!data.behaviorContent) return nullptr;
    if (ActorBehavior* own = data.behaviorContent->CreateOwnBehavior()) return own;
    if (data.programmingInterface.empty()) return nullptr;
    const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(data.programmingInterface);
    if (!provider || !provider->createActorBehavior) return nullptr;
    return provider->createActorBehavior(*data.behaviorContent, data.components);
}

const std::vector<ExposedVariable>& GetExposedVariables(const ActorAssetData& data) {
    if (!data.exposedComputed) {
        data.exposedComputed = true;
        if (!data.programmingInterface.empty() && data.behaviorContent) {
            const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(data.programmingInterface);
            if (provider && provider->listExposedVariables) {
                data.exposedVariables = provider->listExposedVariables(*data.behaviorContent, data.components);
            }
        }
    }
    return data.exposedVariables;
}

const ClassSignature& GetSignature(const ActorAssetData& data) {
    if (!data.signatureComputed) {
        data.signatureComputed = true;
        if (!data.programmingInterface.empty() && data.behaviorContent) {
            const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(data.programmingInterface);
            if (provider && provider->describeClass) {
                data.signature = provider->describeClass(*data.behaviorContent, data.components);
                data.signature.interfaceName = data.programmingInterface;
            }
        }
    }
    return data.signature;
}

}
