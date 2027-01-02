#pragma once
#include "ComponentDecl.h"
#include <istream>
#include <map>
#include <ostream>
#include <string>
#include <vector>

struct ComponentOverride {
    std::string componentId;
    std::string componentName;
    std::map<std::string, std::string> fields;
    std::map<std::string, std::vector<std::string>> arrayFields;
};

struct VariableOverride {
    std::string name;
    bool isArray = false;
    std::string value;
    std::vector<std::string> arrayValues;
};

struct ActorInstance {
    std::string id;
    std::string name;
    std::string className;
    std::string classAssetPath;

    std::vector<ComponentDecl> components;
    std::string actorKind;
    std::vector<ComponentOverride> overrides;
    std::vector<VariableOverride> variableOverrides;

    float posX = 0, posY = 0, posZ = 0;
    float rotX = 0, rotY = 0, rotZ = 0;
    float scaleX = 1, scaleY = 1, scaleZ = 1;

    int replicates = -1;
    int replicateMovement = -1;
    int extrapolateMovement = -1;
};

class StarMap {
public:
    bool SaveToFile(const std::string& path) const;
    bool LoadFromFile(const std::string& path);
    bool SaveToStream(std::ostream& out) const;
    bool LoadFromStream(std::istream& in);
    std::string SerializeToString() const;
    bool LoadFromString(const std::string& text);

    void AddInstance(const ActorInstance& instance);
    void RemoveInstance(size_t index);

    const std::vector<ActorInstance>& GetInstances() const { return instances; }
    std::vector<ActorInstance>& GetInstances() { return instances; }

    std::string mapName;
    int formatVersion = 1;
    mutable std::string sourcePath;
    mutable std::string mapActor;
    std::string modeActor;

    static bool WriteMapActor(const std::string& path, const std::string& text);

private:
    std::vector<ActorInstance> instances;
};
