#pragma once

#include <string>
#include <vector>

struct ExecutionContext;
class Stargraph;
struct Node;
struct Variable;

void RegisterVariableNodes();
Variable* ResolveVariableForNode(Node& variableNode, Stargraph& graph, ExecutionContext& ctx);
bool IsReadOnlyTarget(Node& node, ExecutionContext& ctx);
void SetBehaviorArray(Node& node, ExecutionContext& ctx, const std::vector<std::string>& items);