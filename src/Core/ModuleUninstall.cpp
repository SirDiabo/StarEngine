#include "ModuleUninstall.h"
#include "CMakeBuild.h"
#include "PathSafety.h"
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace {

constexpr const char* kMarkerName = "module_rebuild_pending";
constexpr int kBuildSearchDepth = 3;

bool IsRealDirectory(const fs::path& path) {
    std::error_code ec;
    return fs::symlink_status(path, ec).type() == fs::file_type::directory && !ec;
}

bool HasManifest(const fs::path& dir) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".starmodule") return true;
    }
    return false;
}

void MakeWritable(const fs::path& root) {
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (it->is_symlink(entryEc)) continue;
        fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, entryEc);
    }
}

bool RemoveModuleFolder(const fs::path& dir, std::string& outError) {
    MakeWritable(dir);

    std::error_code ec;
    std::vector<fs::path> children;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".starmodule") children.push_back(it->path());
    }
    if (ec) {
        outError = "Could not read the module folder: " + ec.message();
        return false;
    }

    for (const fs::path& child : children) {
        fs::remove_all(child, ec);
        if (ec) {
            outError = "Could not delete " + child.filename().string() + ": " + ec.message()
                     + ". Close any program using the module folder and uninstall again.";
            return false;
        }
    }

    fs::remove_all(dir, ec);
    if (ec) {
        outError = "Could not delete the module folder: " + ec.message();
        return false;
    }
    return true;
}

}

namespace ModuleUninstall {

bool CanRemove(const fs::path& moduleDir, const std::vector<std::string>& allowedRoots) {
    if (moduleDir.empty() || !IsRealDirectory(moduleDir)) return false;
    for (const std::string& root : allowedRoots) {
        if (!root.empty() && PathSafety::IsDirectChildOf(root, moduleDir)) return HasManifest(moduleDir);
    }
    return false;
}

std::vector<fs::path> FindBuildDirectories(const fs::path& exePath, const fs::path& editorBuildDir,
                                           const fs::path& engineRoot) {
    std::vector<fs::path> out;
    if (!editorBuildDir.empty()) out.push_back(editorBuildDir);
    if (exePath.empty() || engineRoot.empty()) return out;

    std::error_code ec;
    fs::path dir = exePath.parent_path();
    for (int i = 0; i < kBuildSearchDepth && !dir.empty(); i++, dir = dir.parent_path()) {
        if (!fs::is_regular_file(dir / "CMakeCache.txt", ec)) continue;
        if (CMakeBuild::CacheSourceMismatch(dir.string(), engineRoot.string())) continue;
        if (!editorBuildDir.empty() && fs::equivalent(dir, editorBuildDir, ec)) continue;
        out.push_back(dir);
    }
    return out;
}

bool Remove(const fs::path& moduleDir, const std::vector<std::string>& allowedRoots,
            const std::vector<fs::path>& buildDirs, std::string& outError,
            std::vector<std::string>& outWarnings) {
    if (!CanRemove(moduleDir, allowedRoots)) {
        outError = "Only modules in the project's or the engine's Modules folder can be uninstalled, "
                   "and linked folders are left alone.";
        return false;
    }

    const std::string folderName = moduleDir.filename().string();
    if (!RemoveModuleFolder(moduleDir, outError)) return false;

    for (const fs::path& buildDir : buildDirs) {
        const fs::path modulesDir = buildDir / "modules";
        const fs::path output = modulesDir / folderName;
        if (!IsRealDirectory(output) || !PathSafety::IsDirectChildOf(modulesDir, output)) continue;
        MakeWritable(output);
        std::error_code ec;
        fs::remove_all(output, ec);
        if (ec) outWarnings.push_back("Could not delete the build output " + output.string() + ": " + ec.message());
    }
    return true;
}

bool MarkRebuildPending(const fs::path& buildDir) {
    if (buildDir.empty()) return false;
    std::error_code ec;
    fs::create_directories(buildDir, ec);
    std::ofstream out(buildDir / kMarkerName, std::ios::binary | std::ios::trunc);
    out << "1\n";
    out.close();
    return !out.fail();
}

void ClearRebuildPending(const fs::path& buildDir) {
    if (buildDir.empty()) return;
    std::error_code ec;
    fs::remove(buildDir / kMarkerName, ec);
}

bool IsRebuildPending(const fs::path& buildDir, const fs::path& exePath) {
    if (buildDir.empty()) return false;
    std::error_code ec;
    const auto marked = fs::last_write_time(buildDir / kMarkerName, ec);
    if (ec) return false;
    const auto built = fs::last_write_time(exePath, ec);
    if (ec) return true;
    return marked > built;
}

}
