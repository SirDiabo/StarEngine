#pragma once
#include "ComponentDecl.h"
#include <string>
#include <vector>

namespace ComponentIds {

std::string Generate();
std::string LegacyFromName(const std::string& name, int occurrence);
void EnsureIds(std::vector<ComponentDecl>& components);
const ComponentDecl* FindById(const std::vector<ComponentDecl>& components, const std::string& id);
ComponentDecl* FindById(std::vector<ComponentDecl>& components, const std::string& id);

}
