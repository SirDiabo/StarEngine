#include "ChainedBehavior.h"

void ChainedBehavior::AddLevel(std::unique_ptr<ActorBehavior> level) {
    if (!level) return;
    level->SetChain(this, (int)levels.size());
    levels.push_back(std::move(level));
}

int ChainedBehavior::HandlerLevel(const std::string& eventName, int below) const {
    int start = below < 0 || below > (int)levels.size() ? (int)levels.size() : below;
    for (int i = start - 1; i >= 0; i--) {
        if (levels[(size_t)i]->DefinesEvent(eventName)) return i;
    }
    return -1;
}

bool ChainedBehavior::RunEventAt(int level, Actor* owner, const std::string& eventName, const BehaviorCallParams& params) {
    if (level < 0 || level >= (int)levels.size()) return false;
    ActorBehavior* target = levels[(size_t)level].get();
    if (eventName == "BeginPlay") target->OnBeginPlay(owner);
    else if (eventName == "Tick") target->OnTickEvent(owner, currentDelta);
    else if (eventName == "EndPlay") target->OnEndPlay(owner);
    else if (eventName == "Destroyed") target->OnDestroyed(owner);
    else target->OnCustomEvent(owner, eventName, params);
    return true;
}

void ChainedBehavior::OnBeginPlay(Actor* owner) { RunEventAt(HandlerLevel("BeginPlay", -1), owner, "BeginPlay", {}); }

void ChainedBehavior::OnTick(Actor* owner, float deltaTime) {
    currentDelta = deltaTime;
    for (auto& level : levels) level->OnLatentUpdate(owner, deltaTime);
    RunEventAt(HandlerLevel("Tick", -1), owner, "Tick", {});
}

void ChainedBehavior::OnEndPlay(Actor* owner) { RunEventAt(HandlerLevel("EndPlay", -1), owner, "EndPlay", {}); }

void ChainedBehavior::OnDestroyed(Actor* owner) { RunEventAt(HandlerLevel("Destroyed", -1), owner, "Destroyed", {}); }

void ChainedBehavior::OnCustomEvent(Actor* owner, const std::string& eventName, const BehaviorCallParams& params) {
    RunEventAt(HandlerLevel(eventName, -1), owner, eventName, params);
}

void ChainedBehavior::OnComponentEvent(Actor* owner, Component* component, const std::string& eventName, const BehaviorCallParams& params) {
    for (int i = (int)levels.size() - 1; i >= 0; i--) levels[(size_t)i]->OnComponentEvent(owner, component, eventName, params);
}

void ChainedBehavior::CollectSavableVariables(std::vector<SavableVariable>& out) {
    for (auto& level : levels) level->CollectSavableVariables(out);
}

void ChainedBehavior::ApplySavedVariable(const SavableVariable& saved) {
    for (auto& level : levels) level->ApplySavedVariable(saved);
}

void ChainedBehavior::ApplyExposedVariable(const SavableVariable& value) {
    for (auto& level : levels) level->ApplyExposedVariable(value);
}

void ChainedBehavior::VisitReplicatedVariables(const ReplicatedVariableVisitor& visitor) {
    for (auto& level : levels) level->VisitReplicatedVariables(visitor);
}

bool ChainedBehavior::FindReplicatedVariable(const std::string& name, ReplicationMode& outMode) {
    for (auto& level : levels) {
        if (level->FindReplicatedVariable(name, outMode)) return true;
    }
    return false;
}

void ChainedBehavior::SetReplicatedVariable(const std::string& name, const std::string& value) {
    for (auto& level : levels) {
        ReplicationMode mode;
        if (level->FindReplicatedVariable(name, mode)) {
            level->SetReplicatedVariable(name, value);
            return;
        }
    }
}

bool ChainedBehavior::FindEventReplication(const std::string& eventName, ReplicationMode& outMode) {
    const int level = HandlerLevel(eventName, -1);
    return level >= 0 && levels[(size_t)level]->FindEventReplication(eventName, outMode);
}

bool ChainedBehavior::IsEventUnreliable(const std::string& eventName) {
    const int level = HandlerLevel(eventName, -1);
    return level >= 0 && levels[(size_t)level]->IsEventUnreliable(eventName);
}

bool ChainedBehavior::IsEventAnyone(const std::string& eventName) {
    const int level = HandlerLevel(eventName, -1);
    return level >= 0 && levels[(size_t)level]->IsEventAnyone(eventName);
}

bool ChainedBehavior::HasNetworkMembers() {
    for (auto& level : levels) {
        if (level->HasNetworkMembers()) return true;
    }
    return false;
}

std::vector<EventParamKind> ChainedBehavior::DescribeEventParams(const std::string& eventName,
                                                                 const std::vector<std::pair<std::string, std::string>>& params) {
    const int level = HandlerLevel(eventName, -1);
    if (level < 0) return ActorBehavior::DescribeEventParams(eventName, params);
    return levels[(size_t)level]->DescribeEventParams(eventName, params);
}

bool ChainedBehavior::DefinesEvent(const std::string& eventName) const {
    return HandlerLevel(eventName, -1) >= 0;
}

bool ChainedBehavior::CallActorFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) {
    for (int i = (int)levels.size() - 1; i >= 0; i--) {
        if (levels[(size_t)i]->CallActorFunction(owner, name, args, result)) return true;
    }
    return false;
}

bool ChainedBehavior::GetActorVariable(const std::string& name, std::string& value) {
    for (auto& level : levels) {
        if (level->GetActorVariable(name, value)) return true;
    }
    return false;
}

bool ChainedBehavior::SetActorVariable(const std::string& name, const std::string& value) {
    for (auto& level : levels) {
        if (level->SetActorVariable(name, value)) return true;
    }
    return false;
}

bool ChainedBehavior::CallParentEvent(int level, Actor* owner, const std::string& eventName, const BehaviorCallParams& params) {
    return RunEventAt(HandlerLevel(eventName, level), owner, eventName, params);
}

bool ChainedBehavior::CallParentFunction(int level, Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) {
    for (int i = level - 1; i >= 0; i--) {
        if (levels[(size_t)i]->CallActorFunction(owner, name, args, result)) return true;
    }
    return false;
}

bool ChainedBehavior::CallChainEvent(Actor* owner, const std::string& eventName, const BehaviorCallParams& params) {
    return RunEventAt(HandlerLevel(eventName, -1), owner, eventName, params);
}

bool ChainedBehavior::GetChainArray(const std::string& name, std::vector<std::string>& values) {
    for (auto& level : levels) {
        if (level->GetActorArray(name, values)) return true;
    }
    return false;
}

bool ChainedBehavior::SetChainArray(const std::string& name, const std::vector<std::string>& values) {
    for (auto& level : levels) {
        if (level->SetActorArray(name, values)) return true;
    }
    return false;
}

bool ChainedBehavior::IsOverridden(int level, const std::string& name, bool isEvent) const {
    for (size_t i = (size_t)(level + 1); i < levels.size(); i++) {
        if (isEvent ? levels[i]->DefinesEvent(name) : levels[i]->DefinesFunction(name)) return true;
    }
    return false;
}

bool ChainedBehavior::CallActorFunctionMulti(Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                             std::vector<std::pair<std::string, std::string>>& results) {
    return CallParentFunctionMulti((int)levels.size(), owner, name, args, results);
}

bool ChainedBehavior::CallParentFunctionMulti(int level, Actor* owner, const std::string& name, const BehaviorCallParams& args,
                                              std::vector<std::pair<std::string, std::string>>& results) {
    for (int i = level - 1; i >= 0; i--) {
        if (levels[(size_t)i]->CallActorFunctionMulti(owner, name, args, results)) return true;
    }
    return false;
}
