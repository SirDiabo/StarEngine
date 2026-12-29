#pragma once
#include <string>

enum class ReplicationMode {
    Local,
    Replicated,
    ServerOnly,
    RunOnServer,
    RunOnAll,
    RunOnOwner
};

inline bool IsEventMode(ReplicationMode mode) {
    return mode == ReplicationMode::RunOnServer || mode == ReplicationMode::RunOnAll || mode == ReplicationMode::RunOnOwner;
}

std::string ReplicationModeToString(ReplicationMode mode);
ReplicationMode ReplicationModeFromString(const std::string& text);
