#include "ComponentIds.h"
#include <cstdint>
#include <cstdio>
#include <random>
#include <unordered_set>

namespace ComponentIds {

std::string Generate() {
    static std::mt19937_64 engine{ std::random_device{}() };
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%012llx", (unsigned long long)(engine() & 0xffffffffffffULL));
    return buffer;
}

std::string LegacyFromName(const std::string& name, int occurrence) {
    uint64_t hash = 1469598103934665603ULL;
    for (unsigned char c : name) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    hash ^= (uint64_t)occurrence;
    hash *= 1099511628211ULL;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "L%011llx", (unsigned long long)(hash & 0xfffffffffffULL));
    return buffer;
}

void EnsureIds(std::vector<ComponentDecl>& components) {
    std::unordered_set<std::string> used;
    for (size_t i = 0; i < components.size(); i++) {
        ComponentDecl& comp = components[i];
        if (comp.id.empty()) {
            int occurrence = 0;
            for (size_t j = 0; j < i; j++) {
                if (components[j].name == comp.name) occurrence++;
            }
            comp.id = LegacyFromName(comp.name, occurrence);
        }
        while (used.count(comp.id)) comp.id = Generate();
        used.insert(comp.id);
    }
}

const ComponentDecl* FindById(const std::vector<ComponentDecl>& components, const std::string& id) {
    if (id.empty()) return nullptr;
    for (const ComponentDecl& comp : components) {
        if (comp.id == id) return &comp;
    }
    return nullptr;
}

ComponentDecl* FindById(std::vector<ComponentDecl>& components, const std::string& id) {
    if (id.empty()) return nullptr;
    for (ComponentDecl& comp : components) {
        if (comp.id == id) return &comp;
    }
    return nullptr;
}

}
