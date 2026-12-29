#include "ReplicationMode.h"

std::string ReplicationModeToString(ReplicationMode mode) {
    switch (mode) {
        case ReplicationMode::Replicated: return "Replicated";
        case ReplicationMode::ServerOnly: return "ServerOnly";
        case ReplicationMode::RunOnServer: return "Server";
        case ReplicationMode::RunOnAll: return "All";
        case ReplicationMode::RunOnOwner: return "Owner";
        default: return "Local";
    }
}

ReplicationMode ReplicationModeFromString(const std::string& text) {
    if (text == "Replicated") return ReplicationMode::Replicated;
    if (text == "ServerOnly") return ReplicationMode::ServerOnly;
    if (text == "Server") return ReplicationMode::RunOnServer;
    if (text == "All") return ReplicationMode::RunOnAll;
    if (text == "Owner") return ReplicationMode::RunOnOwner;
    return ReplicationMode::Local;
}
