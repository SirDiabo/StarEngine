#pragma once
#include <string>
#include <utility>
#include <vector>

class Actor;

using BehaviorCallParams = std::vector<std::pair<std::string, std::string>>;

class BehaviorChain {
public:
    virtual ~BehaviorChain() = default;

    virtual bool CallParentEvent(int level, Actor* owner, const std::string& eventName, const BehaviorCallParams& params) = 0;
    virtual bool CallParentFunction(int level, Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) = 0;
    virtual bool GetChainVariable(const std::string& name, std::string& value) = 0;
    virtual bool SetChainVariable(const std::string& name, const std::string& value) = 0;
    virtual bool IsOverridden(int level, const std::string& name, bool isEvent) const = 0;
    virtual bool CallChainEvent(Actor* owner, const std::string& eventName, const BehaviorCallParams& params) = 0;
    virtual bool GetChainArray(const std::string& name, std::vector<std::string>& values) = 0;
    virtual bool SetChainArray(const std::string& name, const std::vector<std::string>& values) = 0;
    virtual bool CallChainFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) = 0;
};
