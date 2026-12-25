#pragma once
#include <map>
#include "Runtime/StarMap.h"
#include "Core/ClassSignature.h"
#include "ActorSettings.h"
#include "ComponentDecl.h"
#include "Core/ExposedVariable.h"
#include "Core/SectionFileIO.h"
#include <istream>
#include <ostream>
#include <string>
#include <vector>

class IBehaviorContent;
class ActorBehavior;

struct ClassOverrides {
    ActorInstance values;
    std::map<std::string, std::string> settings;
};

struct ActorAssetData {
    ClassOverrides overrides;
    std::string assetName;
    std::string parentClass = "Actor";
    std::string programmingInterface;
    ActorSettings settings;
    std::vector<ComponentDecl> components;
    IBehaviorContent* behaviorContent = nullptr;
    mutable bool exposedComputed = false;
    mutable std::vector<ExposedVariable> exposedVariables;
    mutable bool signatureComputed = false;
    mutable ClassSignature signature;

    ActorAssetData() = default;
    ActorAssetData(const ActorAssetData&) = delete;
    ActorAssetData& operator=(const ActorAssetData&) = delete;
    ~ActorAssetData();
};

struct ActorAssetHeader {
    std::string assetName;
    std::string parentClass = "Actor";
    std::string programmingInterface;
    int version = 1;
    bool isLegacy = false;
    std::string legacySection;
    bool found = false;
};

namespace ActorAsset {

constexpr const char* ContentPrefix = "Actor.";

bool Load(const std::string& path, ActorAssetData& outData, bool loadBehavior = true);
bool Read(std::istream& in, ActorAssetData& outData, bool loadBehavior = true);
void WriteOverrides(std::ostream& out, const ClassOverrides& overrides);
ClassOverrides ReadOverrides(const std::vector<SectionFileIO::ParsedSection>& sections);
void ApplySettingOverrides(ActorSettings& settings, const std::map<std::string, std::string>& values);
std::map<std::string, std::string> DiffSettings(const ActorSettings& parent, const ActorSettings& child);
bool Save(const std::string& path, const ActorAssetData& data);
bool Write(std::ostream& out, const ActorAssetData& data);

std::string PeekInterface(const std::string& path);

void WriteHeader(std::ostream& out, const ActorAssetHeader& header);
void WriteSettings(std::ostream& out, const ActorSettings& settings);
ActorSettings ReadSettings(const std::vector<SectionFileIO::ParsedSection>& sections);
void WriteComponents(std::ostream& out, const std::vector<ComponentDecl>& components);
ActorAssetHeader ReadHeader(const std::vector<SectionFileIO::ParsedSection>& sections);
void ReadComponents(const std::vector<SectionFileIO::ParsedSection>& sections, std::vector<ComponentDecl>& outComponents);

ActorBehavior* CreateBehavior(const ActorAssetData& data);
const std::vector<ExposedVariable>& GetExposedVariables(const ActorAssetData& data);
const ClassSignature& GetSignature(const ActorAssetData& data);

}
