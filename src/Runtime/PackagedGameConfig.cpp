#include "PackagedGameConfig.h"
#include "Core/SafeParse.h"
#include <fstream>
#include <sstream>

namespace {

constexpr size_t kMaxProjectModuleSettings = 64 * 256;

}

bool PackagedGameConfig::LoadFromText(const std::string& text, PackagedGameConfig& out) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t sep = line.find('=');
        if (sep == std::string::npos) continue;

        std::string key = line.substr(0, sep);
        std::string value = line.substr(sep + 1);

        if (key == "name") out.name = value;
        else if (key == "renderScale") out.renderScale = SafeParse::ToFloat(value);
        else if (key == "shadingType") out.shadingType = value;
        else if (key == "lightingQuality") out.lightingQuality = value;
        else if (key == "defaultMap") out.defaultMap = value;
        else if (key == "renderer") out.renderer = value;
        else if (key == "gameVersion") out.gameVersion = value;
        else if (key == "gameActor") out.gameActorClass = value;
        else if (key == "modeActor") out.modeActorClass = value;
        else if (key == "playerActor") out.playerActorClass = value;
        else if (key.rfind("module.", 0) == 0) out.moduleSettings[key.substr(7)] = value;
        else if (key.rfind("setting.", 0) == 0 && out.projectModuleSettings.size() < kMaxProjectModuleSettings) out.projectModuleSettings[key.substr(8)] = value;
    }
    return true;
}

bool PackagedGameConfig::LoadFromFile(const std::string& path, PackagedGameConfig& out) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    std::ostringstream text;
    text << in.rdbuf();
    return LoadFromText(text.str(), out);
}

std::string PackagedGameConfig::ToText() const {
    std::ostringstream out;
    out << "name=" << name << "\n";
    out << "renderScale=" << renderScale << "\n";
    out << "shadingType=" << shadingType << "\n";
    out << "lightingQuality=" << lightingQuality << "\n";
    out << "defaultMap=" << defaultMap << "\n";
    out << "renderer=" << renderer << "\n";
    out << "gameVersion=" << gameVersion << "\n";
    out << "gameActor=" << gameActorClass << "\n";
    out << "modeActor=" << modeActorClass << "\n";
    out << "playerActor=" << playerActorClass << "\n";
    for (const auto& entry : moduleSettings) {
        out << "module." << entry.first << "=" << entry.second << "\n";
    }
    for (const auto& entry : projectModuleSettings) {
        out << "setting." << entry.first << "=" << entry.second << "\n";
    }
    return out.str();
}