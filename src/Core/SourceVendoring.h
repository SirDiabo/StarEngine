#pragma once
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace SourceVendoring {

std::string NewGroupName(const std::string& contentRoot, const std::string& baseName);

std::string GroupOf(const std::string& vendoredRelativePath);

std::string Vendor(const std::string& contentRoot, const std::string& absoluteSourcePath,
                    const std::string& groupName, bool replaceExisting = false);

bool ReserveFile(const std::string& contentRoot, const std::string& groupName, const std::string& fileName,
                  std::filesystem::path& outAbsolutePath, std::string& outRelativePath);

std::set<std::string> CollectReferencedPaths(const std::filesystem::path& contentRoot,
                                              const std::set<std::filesystem::path>& excludedAssetFiles);

std::vector<std::filesystem::path> PlanRemoval(const std::filesystem::path& contentRoot,
                                                const std::set<std::filesystem::path>& removedAssetFiles);

std::string ReadVendoredPath(const std::filesystem::path& assetFile);

}
