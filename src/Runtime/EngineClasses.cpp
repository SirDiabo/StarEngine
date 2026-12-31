#include "EngineClasses.h"

#include "ActorClassCache.h"
#include "Core/ObjectKindRegistry.h"
#include "Core/PathSafety.h"

namespace EngineClasses {

bool IsName(const std::string& name) {
    return name == "Object" || name == Actor || name == MapActor || name == GameActor || name == ModeActor || name == PlayerActor;
}

bool IsObjectKind(const std::string& kind) {
    if (kind.empty()) return false;
    for (const char* base : { MapActor, GameActor, ModeActor, PlayerActor }) {
        if (kind == base || ObjectKindRegistry::Get().IsCompatible(kind, base)) return true;
    }
    return false;
}

bool AllowsMember(const std::string& member) {
    for (const char* allowed : { "name", "owner", "id", "ping", "is_local", "is_host", "show_mouse_cursor", "view_target",
                                 "possess", "unpossess", "possessed",
                                 "is_valid", "get_component", "add_component" }) {
        if (member == allowed) return true;
    }
    return false;
}

bool IsProjectClassRef(const std::string& path) {
    return ActorClassCache::IsClassPath(path) && PathSafety::IsSafeRelativePath(path) && path.find_first_of("\r\n") == std::string::npos;
}

const std::vector<EngineEvent>& Events() {
    static const std::vector<EngineEvent> events = {
        { "Init", GameActor, "", "" },
        { "Quit", GameActor, "", "" },
        { "Join", GameActor, "", "", MapActor },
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
