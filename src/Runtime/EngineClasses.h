#pragma once

#include <string>
#include <vector>

namespace EngineClasses {

constexpr const char* Actor = "Actor";
constexpr const char* GameActor = "GameActor";

bool IsName(const std::string& name);
bool IsProjectClassRef(const std::string& path);
const std::vector<std::string>& GameEvents();
bool IsGameEvent(const std::string& name);

}
