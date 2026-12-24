#pragma once
#include <string>
class Stargraph;

void RegisterInheritanceNodes();
bool AddInheritedOverride(Stargraph& graph, const std::string& name, bool isEvent);
