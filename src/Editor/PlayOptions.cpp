#include "PlayOptions.h"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include "Core/Project.h"

static std::vector<std::string> AllDevices() {
    std::vector<std::string> devices{ "Keyboard+Mouse" };
    for (int pad = 0; pad < Players::MaxLocal; pad++) devices.push_back("Gamepad " + std::to_string(pad));
    return devices;
}

std::vector<std::string> PlayOptions::DeviceChoices(int slot) const {
    std::vector<std::string> choices;
    if (slot == 0) choices.push_back("");
    for (const std::string& device : AllDevices()) {
        bool taken = false;
        for (int other = 0; other < localPlayers; other++) {
            if (other != slot && devices[other] == device) taken = true;
        }
        if (!taken) choices.push_back(device);
    }
    return choices;
}

void PlayOptions::Normalize() {
    localPlayers = std::clamp(localPlayers, 1, Players::MaxLocal);
    if (!devices[0].empty() && !Players::IsKnownDevice(devices[0])) devices[0].clear();
    for (int slot = 1; slot < localPlayers; slot++) {
        const auto earlier = devices.begin() + slot;
        if (Players::IsKnownDevice(devices[slot]) && std::find(devices.begin(), earlier, devices[slot]) == earlier) continue;
        for (const std::string& device : AllDevices()) {
            if (std::find(devices.begin(), earlier, device) != earlier) continue;
            devices[slot] = device;
            break;
        }
    }
}

bool PlayOptions::Load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t split = line.find('=');
        if (split == std::string::npos) continue;
        const std::string key = line.substr(0, split);
        const std::string value = line.substr(split + 1);
        if (key == "players") localPlayers = std::atoi(value.c_str());
        for (int slot = 0; slot < Players::MaxLocal; slot++) {
            if (key == "device" + std::to_string(slot + 1)) devices[slot] = value;
        }
    }
    Normalize();
    return true;
}

bool PlayOptions::Save(const std::string& path) const {
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "players=" << localPlayers << "\n";
    for (int slot = 0; slot < Players::MaxLocal; slot++) out << "device" << slot + 1 << "=" << devices[slot] << "\n";
    return out.good();
}

void PlayOptions::AddPlayers() const {
    Players::SetPrimaryDevice(devices[0]);
    for (int slot = 1; slot < localPlayers; slot++) Players::AddLocal(devices[slot]);
}

std::string PlayOptions::FilePath() {
    return (std::filesystem::path(Project::Get().GetRootPath()) / "Saved" / "PlayOptions.txt").string();
}
