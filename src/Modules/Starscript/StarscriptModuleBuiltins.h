#pragma once
#include "StarscriptBuiltins.h"
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace Starscript {

class ModuleBuiltinRegistry {
public:
    using ReservedCheck = std::function<bool(const std::string&)>;

    static ModuleBuiltinRegistry& Get();

    bool Register(const std::string& moduleName, const std::vector<BuiltinDef>& defs, const ReservedCheck& isReserved,
                  std::string& outError);
    void Unregister(const std::string& moduleName);

    const BuiltinDef* Find(const std::string& name) const;
    void Collect(std::vector<const BuiltinDef*>& out) const;

    static bool IsValidName(const std::string& name);

private:
    struct Entry {
        std::string moduleName;
        std::string name;
        BuiltinDef def;
        bool active = true;
    };

    std::deque<Entry> entries;
};

}
