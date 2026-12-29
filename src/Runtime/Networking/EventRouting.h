#pragma once

#include <string>
#include <utility>
#include <vector>

#include "Runtime/ReplicationMode.h"

class Actor;
struct ReplicatedEventCall;

namespace EventRouting {

using Params = std::vector<std::pair<std::string, std::string>>;

bool Route(Actor* target, const std::string& eventName, ReplicationMode mode, bool unreliable, const Params& params);
void Receive(const ReplicatedEventCall& call, bool isHost);

}
