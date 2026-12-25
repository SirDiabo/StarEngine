#include "ObjectPinRef.h"
#include "StargraphBehavior.h"
#include "Runtime/ChainedBehavior.h"
#include "Nodes_Functions.h"
#include "NodeRegistry.h"
#include "GraphExecutor.h"
#include "Runtime/Actor.h"

void RegisterFunctionNodes() {
    NodeTemplate functionEntry;
    functionEntry.type = "Function_Entry";
    functionEntry.category = "Functions";
    functionEntry.moduleName = "Stargraph";
    functionEntry.isEvent = true;
    functionEntry.hideFromContextMenu = true;
    functionEntry.createPins = [](Node* node) {
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    NodeRegistry::Get().RegisterNode(functionEntry);

    NodeTemplate returnNode;
    returnNode.type = "Return";
    returnNode.category = "Functions";
    returnNode.moduleName = "Stargraph";
    returnNode.hideFromContextMenu = true;
    returnNode.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
    };
    NodeRegistry::Get().RegisterNode(returnNode);

    NodeTemplate callFunction;
    callFunction.type = "Call_Function";
    callFunction.category = "Functions";
    callFunction.moduleName = "Stargraph";
    callFunction.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Function Name", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    callFunction.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;

        std::string functionName;
        std::vector<std::pair<std::string, std::string>> args;
        for (const Pin& p : node.inputs) {
            if (p.name == "Function Name") functionName = p.defaultValue;
            else if (p.name != "In") args.emplace_back(p.name, p.defaultValue);
        }
        if (functionName.empty()) return;

        Stargraph& classGraph = ctx.rootGraph ? *ctx.rootGraph : graph;
        std::vector<std::pair<std::string, std::string>> results;
        Stargraph* target = &classGraph;
        ChainedBehavior* chain = dynamic_cast<ChainedBehavior*>(ctx.actor->GetBehavior());
        if (chain) {
            for (int i = (int)chain->LevelCount() - 1; i >= 0; i--) {
                ActorBehavior* level = chain->LevelAt((size_t)i);
                if (!level->DefinesFunction(functionName)) continue;
                if (auto* stargraph = dynamic_cast<StargraphBehavior*>(level)) {
                    target = &stargraph->GetGraph();
                } else {
                    std::vector<std::pair<std::string, std::string>> levelResults;
                    if (!level->CallActorFunctionMulti(ctx.actor, functionName, args, levelResults)) return;
                    size_t next = 0;
                    for (Pin& p : node.outputs) {
                        if (p.type != PinType::Exec && next < levelResults.size()) p.defaultValue = levelResults[next++].second;
                    }
                    return;
                }
                break;
            }
        }
        ExecutionContext callContext = ctx;
        if (target != &classGraph) callContext.rootGraph = target;
        if (!GraphExecutor::RunFunction(*target, functionName, callContext, args, results)) return;

        for (const auto& result : results) {
            for (Pin& p : node.outputs) {
                if (p.name == result.first) { p.defaultValue = result.second; break; }
            }
        }
    };
    NodeRegistry::Get().RegisterNode(callFunction);

    NodeTemplate external;
    external.type = "Call_Actor_Function";
    external.category = "Functions";
    external.moduleName = "Stargraph";
    external.hideFromContextMenu = true;
    external.createPins = [](Node* node) {
        node->inputs.push_back({ "In", PinType::Exec, true, false });
        node->inputs.push_back({ "Target", PinType::Object, true, false, 0, "", false, "Actor" });
        node->inputs.push_back({ "Function Name", PinType::String, true, false, 0, "" });
        node->outputs.push_back({ "Out", PinType::Exec, false, true });
    };
    external.execute = [](Node& node, Stargraph&, ExecutionContext& ctx) {
        std::string targetRef;
        std::string functionName;
        BehaviorCallParams args;
        for (const Pin& p : node.inputs) {
            if (p.type == PinType::Exec) continue;
            if (p.name == "Target") targetRef = p.defaultValue;
            else if (p.name == "Function Name") functionName = p.defaultValue;
            else args.emplace_back(p.name, p.defaultValue);
        }
        if (targetRef.empty() || functionName.empty()) return;
        Actor* target = ObjectPinRef::ResolveAs<Actor>(node, targetRef, "Actor", ctx);
        if (!target || !target->GetBehavior()) return;
        std::vector<std::pair<std::string, std::string>> results;
        if (!target->GetBehavior()->CallActorFunctionMulti(target, functionName, args, results)) return;
        size_t next = 0;
        for (Pin& p : node.outputs) {
            if (p.type != PinType::Exec && next < results.size()) p.defaultValue = results[next++].second;
        }
    };
    NodeRegistry::Get().RegisterNode(external);
}
