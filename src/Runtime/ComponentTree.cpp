#include "ComponentTree.h"
#include <unordered_map>
#include <unordered_set>

namespace ComponentTree {

std::vector<const ComponentDecl*> ParentChain(const std::vector<ComponentDecl>& components, const ComponentDecl& target) {
    std::vector<const ComponentDecl*> chain;
    const ComponentDecl* current = &target;
    int guard = 0;
    while (current && guard++ < 64) {
        chain.push_back(current);
        if (current->parentId.empty()) break;
        const ComponentDecl* next = nullptr;
        for (const ComponentDecl& candidate : components) {
            if (candidate.id == current->parentId) {
                next = &candidate;
                break;
            }
        }
        current = next;
    }
    return chain;
}

std::vector<Entry> Flatten(const std::vector<ComponentDecl>& components) {
    std::unordered_map<std::string, size_t> indexById;
    for (size_t i = 0; i < components.size(); i++) indexById[components[i].id] = i;

    std::vector<std::vector<size_t>> children(components.size());
    std::vector<size_t> roots;
    for (size_t i = 0; i < components.size(); i++) {
        auto parent = indexById.find(components[i].parentId);
        if (components[i].parentId.empty() || parent == indexById.end() || parent->second == i) roots.push_back(i);
        else children[parent->second].push_back(i);
    }

    std::vector<Entry> out;
    std::unordered_set<size_t> visited;
    struct Visit {
        const std::vector<std::vector<size_t>>& children;
        std::vector<Entry>& out;
        std::unordered_set<size_t>& visited;
        void Run(size_t index, int depth) {
            if (!visited.insert(index).second) return;
            out.push_back({ index, depth });
            for (size_t child : children[index]) Run(child, depth + 1);
        }
    } visit{ children, out, visited };

    for (size_t root : roots) visit.Run(root, 0);
    for (size_t i = 0; i < components.size(); i++) visit.Run(i, 0);
    return out;
}

std::vector<std::string> ValidParentIds(const std::vector<ComponentDecl>& components, const std::string& selfId) {
    std::unordered_set<std::string> excluded = { selfId };
    bool changed = true;
    while (changed) {
        changed = false;
        for (const ComponentDecl& comp : components) {
            if (excluded.count(comp.parentId) && !excluded.count(comp.id)) {
                excluded.insert(comp.id);
                changed = true;
            }
        }
    }

    std::vector<std::string> options = { "" };
    for (const ComponentDecl& comp : components) {
        if (!excluded.count(comp.id)) options.push_back(comp.id);
    }
    return options;
}

bool Remove(std::vector<ComponentDecl>& components, const std::string& id) {
    size_t index = components.size();
    for (size_t i = 0; i < components.size(); i++) {
        if (components[i].id == id) { index = i; break; }
    }
    if (index == components.size()) return false;

    const std::string newParent = components[index].parentId;
    for (ComponentDecl& comp : components) {
        if (comp.parentId == id) comp.parentId = newParent;
    }
    components.erase(components.begin() + index);
    return true;
}

std::string UniqueName(const std::vector<ComponentDecl>& components, const std::string& wanted) {
    auto taken = [&](const std::string& name) {
        for (const ComponentDecl& comp : components) {
            if (comp.name == name) return true;
        }
        return false;
    };
    if (!taken(wanted)) return wanted;
    for (int n = 2; n < 10000; n++) {
        std::string candidate = wanted + "_" + std::to_string(n);
        if (!taken(candidate)) return candidate;
    }
    return wanted;
}

}
