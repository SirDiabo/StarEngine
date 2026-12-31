#pragma once

#include <string>
#include <vector>

namespace EngineClasses {

constexpr const char* Actor = "Actor";
constexpr const char* MapActor = "Map";
constexpr const char* GameActor = "Game";
constexpr const char* ModeActor = "Mode";
constexpr const char* PlayerActor = "Player";

struct EngineEvent {
    std::string name;
    std::string base;
    std::string param;
    std::string paramKind;
    std::string otherBase = {};
};

bool IsName(const std::string& name);
inline std::string Canonical(const std::string& name) {
    if (name == "MapActor") return MapActor;
    if (name == "GameActor") return GameActor;
    if (name == "ModeActor") return ModeActor;
    if (name == "PlayerActor") return PlayerActor;
    return name;
}
bool IsObjectKind(const std::string& kind);
bool AllowsMember(const std::string& member);
bool IsProjectClassRef(const std::string& path);
const std::vector<EngineEvent>& Events();
bool IsEngineEvent(const std::string& name);

}
