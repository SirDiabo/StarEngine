#include "EngineClasses.h"

#include <algorithm>

#include "ActorClassCache.h"
#include "Core/PathSafety.h"

namespace EngineClasses {

bool IsName(const std::string& name) {
    return name == "Object" || name == Actor || name == "MapActor" || name == GameActor || name == "ModeActor" || name == "PlayerActor";
}

bool IsProjectClassRef(const std::string& path) {
    return ActorClassCache::IsClassPath(path) && PathSafety::IsSafeRelativePath(path) && path.find_first_of("\r\n") == std::string::npos;
}

const std::vector<std::string>& GameEvents() {
    static const std::vector<std::string> events = { "Init", "Quit", "LevelLoading", "LevelLoaded" };
    return events;
}

bool IsGameEvent(const std::string& name) {
    const std::vector<std::string>& events = GameEvents();
    return std::find(events.begin(), events.end(), name) != events.end();
}

}
