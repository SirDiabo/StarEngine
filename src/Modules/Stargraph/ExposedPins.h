#pragma once
#include "Core/ExposedVariable.h"
#include "Runtime/SpawnVariable.h"
#include <set>
#include <string>
#include <vector>

class Stargraph;
struct Node;

namespace ExposedPins {

void Sync(Stargraph& graph, Node& node, const std::vector<ExposedVariable>& exposed, const std::set<std::string>& fixedPins);
std::vector<SpawnVariable> Collect(const Node& node, const std::set<std::string>& fixedPins);

}
