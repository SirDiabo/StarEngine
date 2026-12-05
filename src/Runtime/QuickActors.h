#pragma once
#include "ComponentDecl.h"
#include <string>
#include <vector>

namespace QuickActors {

struct Kind {
    std::string kindName;
    std::vector<ComponentDecl> components;
};

const std::vector<Kind>& All();
const Kind* Find(const std::string& kindName);
bool IsKind(const std::string& kindName);
std::vector<ComponentDecl> MakeComponents(const std::string& kindName);

}
