#pragma once
#include "Runtime/ActorBehavior.h"
#include "StarscriptRuntime.h"

namespace Starscript {

class StarscriptBehavior : public ActorBehavior {
public:
    explicit StarscriptBehavior(std::shared_ptr<Program> program);

    void OnBeginPlay(Actor* owner) override;
    void OnTick(Actor* owner, float deltaTime) override;
    void OnLatentUpdate(Actor* owner, float deltaTime) override;
    void OnTickEvent(Actor* owner, float deltaTime) override;
    bool DefinesFunction(const std::string& name) const override;
    bool GetActorArray(const std::string& name, std::vector<std::string>& values) override;
    bool SetActorArray(const std::string& name, const std::vector<std::string>& values) override;
    void OnEndPlay(Actor* owner) override;
    void OnDestroyed(Actor* owner) override;
    void OnCustomEvent(Actor* owner, const std::string& eventName, const std::vector<std::pair<std::string, std::string>>& params) override;
    void OnComponentEvent(Actor* owner, Component* component, const std::string& eventName,
                          const std::vector<std::pair<std::string, std::string>>& params) override;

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
    void SetChain(BehaviorChain* newChain, int level) override { chain = newChain; chainLevel = level; instance.SetChain(newChain, level); }
    BehaviorChain* GetChain() const { return chain; }
    int GetChainLevel() const { return chainLevel; }

    Instance& GetInstance() { return instance; }

private:
    void ReportCompileErrors();

    std::shared_ptr<Program> program;
    Instance instance;
    bool reportedCompileErrors = false;
    BehaviorChain* chain = nullptr;
    int chainLevel = 0;
};

}
