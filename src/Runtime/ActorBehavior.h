#pragma once
#include "BehaviorChain.h"
#include "ReplicationMode.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

class Actor;
class Component;

struct SavableVariable {
    std::string name;
    std::string saveFile;
    bool isArray = false;
    std::string value;
    std::vector<std::string> arrayValues;
};

using ReplicatedVariableVisitor = std::function<void(const std::string& name, const std::string& value, ReplicationMode mode)>;

enum class EventParamKind {
    Value,
    Object,
    ObjectList
};

class ActorBehavior {
public:
    virtual ~ActorBehavior() = default;

    virtual void OnBeginPlay(Actor* owner) = 0;
    virtual void OnTick(Actor* owner, float deltaTime) = 0;
    virtual void OnEndPlay(Actor* owner) = 0;

    virtual void OnCustomEvent(Actor* owner, const std::string& eventName,
                                const std::vector<std::pair<std::string, std::string>>& params) {}

    virtual void OnComponentEvent(Actor* owner, Component* component, const std::string& eventName,
                                   const std::vector<std::pair<std::string, std::string>>& params) {}

    virtual void OnDestroyed(Actor* owner) {}

    virtual void CollectSavableVariables(std::vector<SavableVariable>& out) {}
    virtual void ApplySavedVariable(const SavableVariable& saved) {}
    virtual void ApplyExposedVariable(const SavableVariable& value) {}

    virtual void VisitReplicatedVariables(const ReplicatedVariableVisitor& visitor) {}
    virtual bool FindReplicatedVariable(const std::string& name, ReplicationMode& outMode) { return false; }
    virtual void SetReplicatedVariable(const std::string& name, const std::string& value) {}
    virtual bool FindEventReplication(const std::string& eventName, ReplicationMode& outMode) { return false; }
    virtual bool IsEventUnreliable(const std::string& eventName) { return false; }
    virtual bool IsEventAnyone(const std::string& eventName) { return false; }
    virtual bool HasNetworkMembers() { return false; }
    virtual std::vector<EventParamKind> DescribeEventParams(const std::string& eventName,
                                                            const std::vector<std::pair<std::string, std::string>>& params) {
        return std::vector<EventParamKind>(params.size(), EventParamKind::Value);
    }
    virtual bool CallActorFunctionMulti(Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                        std::vector<std::pair<std::string, std::string>>& results) {
        std::string result;
        if (!CallActorFunction(owner, name, args, result)) return false;
        results.assign(1, { std::string(), result });
        return true;
    }
    virtual bool DefinesFunction(const std::string& name) const { return false; }
    virtual bool DefinesEvent(const std::string& eventName) const { return true; }
    virtual bool CallActorFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) { return false; }
    virtual void OnLatentUpdate(Actor* owner, float deltaTime) {}
    virtual void OnTickEvent(Actor* owner, float deltaTime) { OnTick(owner, deltaTime); }
    virtual bool GetActorArray(const std::string& name, std::vector<std::string>& values) { return false; }
    virtual bool SetActorArray(const std::string& name, const std::vector<std::string>& values) { return false; }
    virtual bool GetActorVariable(const std::string& name, std::string& value) { return false; }
    virtual bool SetActorVariable(const std::string& name, const std::string& value) { return false; }
    virtual void SetChain(BehaviorChain* chain, int level) {}
};
