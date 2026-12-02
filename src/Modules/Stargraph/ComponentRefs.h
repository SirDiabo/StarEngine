#pragma once
#include "Runtime/ComponentDecl.h"
#include <string>
#include <vector>

namespace ComponentRefs {

inline const ComponentDecl* Find(const std::vector<ComponentDecl>& components, const std::string& ref) {
    if (ref.empty()) return nullptr;
    for (const ComponentDecl& comp : components) {
        if (!comp.id.empty() && comp.id == ref) return &comp;
    }
    for (const ComponentDecl& comp : components) {
        if (comp.name == ref) return &comp;
    }
    return nullptr;
}

inline std::string Normalize(const std::vector<ComponentDecl>& components, const std::string& ref) {
    const ComponentDecl* comp = Find(components, ref);
    return (comp && !comp->id.empty()) ? comp->id : ref;
}

inline std::string Label(const std::vector<ComponentDecl>& components, const std::string& ref) {
    const ComponentDecl* comp = Find(components, ref);
    return comp ? comp->name : ref;
}

}
