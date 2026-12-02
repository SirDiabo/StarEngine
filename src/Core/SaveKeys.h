#pragma once
#include <string>

namespace SaveKeys {

inline std::string ActorKey(const std::string& persistentId, const std::string& name) {
    return persistentId.empty() ? name : "#" + persistentId;
}

inline std::string ComponentKey(const std::string& declId, const std::string& name) {
    return declId.empty() ? name : "#" + declId;
}

inline std::string Field(const std::string& actorKey, const std::string& componentKey, const std::string& fieldName) {
    return actorKey + "." + componentKey + "." + fieldName;
}

inline std::string Variable(const std::string& actorKey, const std::string& name, bool isArray) {
    return actorKey + "." + name + (isArray ? "[]" : "");
}

template<typename Map>
const std::string* Lookup(const Map& entries, const std::string& key, const std::string& legacyKey) {
    auto it = entries.find(key);
    if (it != entries.end()) return &it->second;
    if (legacyKey != key) {
        auto legacy = entries.find(legacyKey);
        if (legacy != entries.end()) return &legacy->second;
    }
    return nullptr;
}

}
