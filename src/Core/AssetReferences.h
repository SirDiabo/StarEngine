#pragma once

#include <string>
#include <utility>
#include <vector>

namespace AssetReferences {

bool ReplacePath(std::string& text, const std::string& from, const std::string& to, bool folder);
bool ReplaceScriptType(std::string& text, const std::string& from, const std::string& to);
bool ReplaceActorNames(std::string& text, const std::vector<std::pair<std::string, std::string>>& renames);
std::vector<std::string> FindUsers(const std::string& contentRoot, const std::string& target);
std::vector<std::string> Relocate(const std::string& contentRoot, const std::string& from, const std::string& to);

}
