#pragma once

#include <string>
#include <vector>

namespace EngineClasses {

constexpr const char* Actor = "Actor";
constexpr const char* MapActor = "MapActor";
constexpr const char* GameActor = "GameActor";
constexpr const char* ModeActor = "ModeActor";
constexpr const char* PlayerActor = "PlayerActor";

struct EngineEvent {
    std::string name;
    std::string base;
    std::string param;
    std::string paramKind;
};

bool IsName(const std::string& name);
bool IsProjectClassRef(const std::string& path);
const std::vector<EngineEvent>& Events();
bool IsEngineEvent(const std::string& name);

}
