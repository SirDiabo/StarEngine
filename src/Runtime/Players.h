#pragma once

#include <string>
#include <vector>

class Actor;

struct PlayerInfo {
    int id = 0;
    std::string name = "Player";
    int ping = 0;
    bool isLocal = true;
    bool isHost = true;
    std::string device;
};

namespace Players {

constexpr int MaxLocal = 4;

struct InputSource {
    Actor* player = nullptr;
    int id = -1;
    std::vector<std::string> devices;
};

void Reset();
void ReservePrimary(bool isHost);
void SpawnForLevel(bool isHost);

Actor* Join(const PlayerInfo& info);
void Leave(int id);
Actor* AddLocal(const std::string& device);
bool RemoveLocal(Actor* player);

Actor* Find(int id);
bool IsPrimary(const Actor* player);
bool IsJoined(const Actor* player);

bool Possess(Actor* player, Actor* target);
bool Unpossess(Actor* player);
Actor* Possessed(const Actor* player);
Actor* Owner(const Actor* actor);

Actor* GetViewTarget(const Actor* player);
void SetViewTarget(Actor* player, Actor* target);

std::vector<InputSource> InputSources(const Actor* actor);
void Forget(const Actor* actor);

}
