#pragma once
#include "Runtime/ReplicationMode.h"
#include <string>
#include <vector>

enum class SigKind { Void, Bool, Int, Float, String, Vec3, Rotator, Object };

struct SigType {
    SigKind kind = SigKind::Void;
    bool isArray = false;
    std::string objectKind;

    bool operator==(const SigType& other) const {
        return kind == other.kind && isArray == other.isArray && objectKind == other.objectKind;
    }
    bool operator!=(const SigType& other) const { return !(*this == other); }
    std::string ToText() const;
};

struct SigParam {
    std::string name;
    SigType type;
};

struct SigVariable {
    std::string name;
    SigType type;
    ReplicationMode replication = ReplicationMode::Local;
    bool exposeOnSpawn = false;
    std::string defaultValue;
    std::vector<std::string> arrayDefaults;
};

struct SigFunction {
    std::string name;
    std::vector<SigParam> params;
    std::vector<SigParam> returns;
    bool pure = false;
};

struct SigEvent {
    std::string name;
    std::vector<SigParam> params;
    ReplicationMode replication = ReplicationMode::Local;
    bool unreliable = false;
    bool anyone = false;
};

struct ClassSignature {
    std::string interfaceName;
    std::vector<SigVariable> variables;
    std::vector<SigFunction> functions;
    std::vector<SigEvent> events;

    const SigVariable* FindVariable(const std::string& name) const;
    const SigFunction* FindFunction(const std::string& name) const;
    const SigEvent* FindEvent(const std::string& name) const;
};
