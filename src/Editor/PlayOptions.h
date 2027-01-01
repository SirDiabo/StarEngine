#pragma once
#include <array>
#include <string>
#include <vector>
#include "Runtime/Players.h"
#include "Runtime/Networking/NetEmulation.h"

struct PlayOptions {
    static constexpr int MaxClients = 3;

    int localPlayers = 1;
    std::array<std::string, Players::MaxLocal> devices{ "", "Gamepad 0", "Gamepad 1", "Gamepad 2" };

    int clients = 0;
    bool emulate = false;
    std::string preset = "Average";
    float pingMs = 100.0f;
    float jitterMs = 20.0f;
    float lossPercent = 1.0f;
    std::string emulationTarget = "Everyone";

    std::vector<std::string> DeviceChoices(int slot) const;
    void ApplyPreset(const std::string& name);
    NetEmulationSettings Emulation(bool host) const;
    void Normalize();
    bool Load(const std::string& path);
    bool Save(const std::string& path) const;
    void AddPlayers() const;

    static std::string FilePath();
};
