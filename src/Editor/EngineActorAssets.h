#pragma once

#include <string>
#include <vector>

class StarMap;

namespace EngineActorAssets {

std::vector<std::string> Interfaces();
bool Create(const std::string& fullPath, const std::string& assetName, const std::string& base, const std::string& interfaceName);
bool IsHidden(const std::string& fullPath);

std::string OpenMapActor(const StarMap& map);
bool CreateMapActor(StarMap& map, const std::string& interfaceName);
bool RemoveMapActor(StarMap& map);
std::string CreateShared(const std::string& base, const std::string& interfaceName);
void Sync();
void Refresh(StarMap& map);

void RequestOpen(const std::string& fullPath);
void RequestClose(const std::string& fullPath);
void RequestMapActor();
bool ConsumeOpen(std::string& fullPath);
bool ConsumeClose(std::string& fullPath);
bool ConsumeMapActor();
void SetUnsaved(const std::vector<std::string>& paths);
bool IsUnsaved(const std::string& fullPath);

}
