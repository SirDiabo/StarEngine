#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace ModuleUninstall {

bool CanRemove(const std::filesystem::path& moduleDir, const std::vector<std::string>& allowedRoots);

std::vector<std::filesystem::path> FindBuildDirectories(const std::filesystem::path& exePath,
                                                        const std::filesystem::path& editorBuildDir,
                                                        const std::filesystem::path& engineRoot);

bool Remove(const std::filesystem::path& moduleDir,
            const std::vector<std::string>& allowedRoots,
            const std::vector<std::filesystem::path>& buildDirs,
            std::string& outError,
            std::vector<std::string>& outWarnings);

bool MarkRebuildPending(const std::filesystem::path& buildDir);
void ClearRebuildPending(const std::filesystem::path& buildDir);
bool IsRebuildPending(const std::filesystem::path& buildDir, const std::filesystem::path& exePath);

}
