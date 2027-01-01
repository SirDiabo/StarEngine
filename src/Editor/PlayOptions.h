#pragma once
#include <array>
#include <string>
#include <vector>
#include "Runtime/Players.h"

struct PlayOptions {
    int localPlayers = 1;
    std::array<std::string, Players::MaxLocal> devices{ "", "Gamepad 0", "Gamepad 1", "Gamepad 2" };

    std::vector<std::string> DeviceChoices(int slot) const;
    void Normalize();
    bool Load(const std::string& path);
    bool Save(const std::string& path) const;
    void AddPlayers() const;

    static std::string FilePath();
};
