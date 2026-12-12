#include "StarscriptModuleBuiltins.h"
#include <set>

namespace Starscript {

namespace {

constexpr size_t kMaxNameLength = 64;
constexpr size_t kMaxParams = 16;

}

ModuleBuiltinRegistry& ModuleBuiltinRegistry::Get() {
    static ModuleBuiltinRegistry registry;
    return registry;
}

bool ModuleBuiltinRegistry::IsValidName(const std::string& name) {
    if (name.empty() || name.size() > kMaxNameLength) return false;
    for (size_t i = 0; i < name.size(); i++) {
        const char c = name[i];
        const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
        const bool digit = c >= '0' && c <= '9';
        if (!(letter || (digit && i > 0))) return false;
    }
    return true;
}

bool ModuleBuiltinRegistry::Register(const std::string& moduleName, const std::vector<BuiltinDef>& defs,
                                     const ReservedCheck& isReserved, std::string& outError) {
    outError.clear();
    if (moduleName.empty()) {
        outError = "module name is empty";
        return false;
    }

    std::set<std::string> seen;
    for (const BuiltinDef& def : defs) {
        const std::string name = def.name ? def.name : "";
        if (!IsValidName(name)) {
            outError = "'" + name + "' is not a valid function name";
            return false;
        }
        if (!def.fn) {
            outError = "'" + name + "' has no implementation";
            return false;
        }
        if (def.params.size() > kMaxParams || def.minArgs > def.params.size()) {
            outError = "'" + name + "' has an invalid parameter list";
            return false;
        }
        if (isReserved && isReserved(name)) {
            outError = "'" + name + "' is already used by Starscript";
            return false;
        }
        if (!seen.insert(name).second) {
            outError = "'" + name + "' is declared twice";
            return false;
        }
        const BuiltinDef* existing = Find(name);
        if (existing) {
            outError = "'" + name + "' is already registered by another module";
            return false;
        }
    }

    for (const BuiltinDef& def : defs) {
        Entry entry;
        entry.moduleName = moduleName;
        entry.name = def.name;
        entry.def = def;
        entries.push_back(std::move(entry));
        Entry& stored = entries.back();
        stored.def.name = stored.name.c_str();
    }
    return true;
}

void ModuleBuiltinRegistry::Unregister(const std::string& moduleName) {
    for (Entry& entry : entries) {
        if (entry.moduleName == moduleName) entry.active = false;
    }
}

const BuiltinDef* ModuleBuiltinRegistry::Find(const std::string& name) const {
    for (const Entry& entry : entries) {
        if (entry.active && entry.name == name) return &entry.def;
    }
    return nullptr;
}

void ModuleBuiltinRegistry::Collect(std::vector<const BuiltinDef*>& out) const {
    for (const Entry& entry : entries) {
        if (entry.active) out.push_back(&entry.def);
    }
}

}
