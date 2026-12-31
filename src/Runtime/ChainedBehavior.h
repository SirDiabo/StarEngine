#pragma once
#include "ActorBehavior.h"
#include "BehaviorChain.h"
#include <memory>
#include <vector>

class ChainedBehavior : public ActorBehavior, public BehaviorChain {
public:
    void AddLevel(std::unique_ptr<ActorBehavior> level);
    size_t LevelCount() const { return levels.size(); }
    ActorBehavior* LevelAt(size_t index) const { return index < levels.size() ? levels[index].get() : nullptr; }

    void OnBeginPlay(Actor* owner) override;
    void OnTick(Actor* owner, float deltaTime) override;
    void OnEndPlay(Actor* owner) override;
    void OnDestroyed(Actor* owner) override;
    void OnCustomEvent(Actor* owner, const std::string& eventName, const BehaviorCallParams& params) override;
    void OnComponentEvent(Actor* owner, Component* component, const std::string& eventName, const BehaviorCallParams& params) override;

    void CollectSavableVariables(std::vector<SavableVariable>& out) override;
    void ApplySavedVariable(const SavableVariable& saved) override;
    void ApplyExposedVariable(const SavableVariable& value) override;
    void VisitReplicatedVariables(const ReplicatedVariableVisitor& visitor) override;
    bool FindReplicatedVariable(const std::string& name, ReplicationMode& outMode) override;
    void SetReplicatedVariable(const std::string& name, const std::string& value) override;
    bool FindEventReplication(const std::string& eventName, ReplicationMode& outMode) override;
    bool IsEventUnreliable(const std::string& eventName) override;
    bool IsEventAnyone(const std::string& eventName) override;
    bool HasNetworkMembers() override;
    std::vector<EventParamKind> DescribeEventParams(const std::string& eventName,
                                                    const std::vector<std::pair<std::string, std::string>>& params) override;

    bool DefinesEvent(const std::string& eventName) const override;
    bool CallActorFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) override;
    bool GetActorVariable(const std::string& name, std::string& value) override;
    bool SetActorVariable(const std::string& name, const std::string& value) override;

    bool CallParentEvent(int level, Actor* owner, const std::string& eventName, const BehaviorCallParams& params) override;
    bool CallParentFunction(int level, Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) override;
    bool GetChainVariable(const std::string& name, std::string& value) override { return GetActorVariable(name, value); }
    bool SetChainVariable(const std::string& name, const std::string& value) override { return SetActorVariable(name, value); }
    bool IsOverridden(int level, const std::string& name, bool isEvent) const override;
    bool GetActorArray(const std::string& name, std::vector<std::string>& values) override { return GetChainArray(name, values); }
    bool SetActorArray(const std::string& name, const std::vector<std::string>& values) override { return SetChainArray(name, values); }
    bool CallActorFunctionMulti(Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                std::vector<std::pair<std::string, std::string>>& results) override;
    bool CallParentFunctionMulti(int level, Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                 std::vector<std::pair<std::string, std::string>>& results);
    bool CallChainEvent(Actor* owner, const std::string& eventName, const BehaviorCallParams& params) override;
    bool GetChainArray(const std::string& name, std::vector<std::string>& values) override;
    bool SetChainArray(const std::string& name, const std::vector<std::string>& values) override;
    bool CallChainFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) override {
        return CallActorFunction(owner, name, args, result);
    }

private:
    int HandlerLevel(const std::string& eventName, int below) const;
    bool RunEventAt(int level, Actor* owner, const std::string& eventName, const BehaviorCallParams& params);

    std::vector<std::unique_ptr<ActorBehavior>> levels;
    float currentDelta = 0.0f;
};
