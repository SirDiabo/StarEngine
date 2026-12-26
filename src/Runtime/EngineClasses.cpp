#include "EngineClasses.h"

#include "ActorClassCache.h"
#include "Core/PathSafety.h"

namespace EngineClasses {

bool IsName(const std::string& name) {
    return name == "Object" || name == Actor || name == MapActor || name == GameActor || name == ModeActor || name == PlayerActor;
}

bool IsProjectClassRef(const std::string& path) {
    return ActorClassCache::IsClassPath(path) && PathSafety::IsSafeRelativePath(path) && path.find_first_of("\r\n") == std::string::npos;
}

const std::vector<EngineEvent>& Events() {
    static const std::vector<EngineEvent> events = {
        { "Init", GameActor, "", "" },
        { "Quit", GameActor, "", "" },
        { "LevelLoading", GameActor, "Level", "" },
        { "LevelLoaded", GameActor, "Level", "" },
        { "PlayerJoin", ModeActor, "Player", PlayerActor },
        { "PlayerLeave", ModeActor, "Player", PlayerActor },
    };
    return events;
}

bool IsEngineEvent(const std::string& name) {
    for (const EngineEvent& event : Events()) {
        if (event.name == name) return true;
    }
    return false;
}

}
