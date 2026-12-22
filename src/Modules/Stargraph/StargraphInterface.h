#pragma once
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Stargraph.h"

class StargraphBehaviorContent : public IBehaviorContent {
public:
    Stargraph graph;

    void SetParentClass(const std::string& parentClass) override {
        graph.parentClass = parentClass;
        for (FunctionDef& function : graph.GetFunctions()) function.graph.parentClass = parentClass;
    }
};

void RegisterStargraphInterface();
ClassSignature DescribeStargraphClass(const Stargraph& graph);
