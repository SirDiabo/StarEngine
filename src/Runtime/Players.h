#pragma once

#include <cstdint>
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
    uint64_t connectionId = 0;
};

struct PlayerSnapshot {
    PlayerInfo info;
    uint32_t possessedNetId = 0;
    uint32_t viewNetId = 0;
    uint32_t possessOrder = 0;
};

namespace Players {

constexpr int MaxLocal = 4;
constexpr int MaxPlayers = 64;
constexpr int MaxId = 0x00FFFFFF;
constexpr uint32_t NetIdBase = 0x20000000u;

struct View {
    Actor* player = nullptr;
    Actor* viewTarget = nullptr;
    float x = 0.0f;
    float y = 0.0f;
    float width = 1.0f;
    float height = 1.0f;
};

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
void SetPrimaryDevice(const std::string& device);

inline bool IsKnownDevice(const std::string& device) {
    if (device == "Keyboard+Mouse") return true;
    for (int pad = 0; pad < MaxLocal; pad++) {
        if (device == "Gamepad " + std::to_string(pad)) return true;
    }
    return false;
}
bool HasConnection(uint64_t connectionId);
void AddForConnection(uint64_t connectionId, const std::string& device);
void RemoveForConnection(uint64_t connectionId, int id);
void RemoveConnection(uint64_t connectionId);
void SetPing(uint64_t connectionId, int ping);

std::vector<PlayerSnapshot> Capture();
std::vector<std::string> Mirror(const std::vector<PlayerSnapshot>& players, uint64_t localConnectionId);
void GoOffline();

Actor* Find(int id);
bool IsPrimary(const Actor* player);
bool IsJoined(const Actor* player);

bool Possess(Actor* player, Actor* target);
bool Unpossess(Actor* player);
Actor* Possessed(const Actor* player);
Actor* Owner(const Actor* actor);
bool IsOwnedBy(const Actor* actor, uint64_t connectionId);
bool IsOwnedLocally(const Actor* actor);

Actor* GetViewTarget(const Actor* player);
void SetViewTarget(Actor* player, Actor* target);

std::vector<InputSource> InputSources(const Actor* actor);

void SetSplitscreen(bool enabled);
std::vector<View> Views();
bool UsesMouse(const Actor* player);
std::string WidgetDevice(const Actor* player, const std::string& componentDevice);
void Forget(const Actor* actor);

}
