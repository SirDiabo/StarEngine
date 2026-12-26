#pragma once

#include <cstdint>
#include <string>

class Actor;

struct PlayerInfo {
    int id = 0;
    std::string name = "Player";
    int ping = 0;
    bool isLocal = true;
    bool isHost = true;
};

namespace Players {

Actor* Join(const PlayerInfo& info);
void Leave(int id);

}
