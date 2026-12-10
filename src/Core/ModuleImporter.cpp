#include "ModuleImporter.h"
#include "ModuleManifest.h"
#include "ModuleThumbnail.h"
#include "ModuleVersion.h"
#include "PathSafety.h"
#include "SafeProcess.h"
#include "StarEngineHome.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

static bool MoveDirectory(const fs::path& from, const fs::path& to, std::string& outError) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);

    fs::rename(from, to, ec);
    if (!ec) return true;

    ec.clear();
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) {
        outError = "Move failed: " + ec.message();
        return false;
    }
    fs::remove_all(from, ec);
    return true;
}

static void RemoveTree(const fs::path& path) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return;
    for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (it->is_symlink(entryEc)) continue;
        fs::permissions(it->path(), fs::perms::owner_write, fs::perm_options::add, entryEc);
    }
    ec.clear();
    fs::remove_all(path, ec);
}

static bool FindManifestFile(const fs::path& dir, fs::path& outPath, ModuleManifest& outManifest) {
    std::error_code ec;
    for (const auto& fileEntry : fs::directory_iterator(dir, ec)) {
        if (fileEntry.path().extension() != ".starmodule") continue;
        if (!ModuleManifest::LoadFromFile(fileEntry.path().string(), outManifest)) return false;
        outPath = fileEntry.path();
        return true;
    }
    return false;
}

static bool CloneRepository(const std::string& ownerRepo, const std::string& tag, const fs::path& destDir,
                             std::string& outError, const ModuleImporter::OutputFn& onOutput) {
    if (!ModuleCatalog::IsValidRepoId(ownerRepo)) {
        outError = "Expected a repository in \"owner/repo\" form (letters, digits, . _ - only).";
        return false;
    }
    if (!tag.empty() && !ModuleCatalog::IsValidTag(tag)) {
        outError = "The release tag \"" + tag + "\" is not valid.";
        return false;
    }

    const std::string url = "https://github.com/" + ownerRepo + ".git";
    std::vector<std::string> argv = {"git", "-c", "protocol.ext.allow=never", "clone", "--depth", "1"};
    if (!tag.empty()) {
        argv.push_back("--branch");
        argv.push_back(tag);
    }
    argv.insert(argv.end(), {"--recurse-submodules", "--shallow-submodules", "--", url, destDir.string()});

    std::string output;
    if (SafeProcess::Run(argv, output, onOutput) != 0) {
        outError = "Clone failed: " + output;
        RemoveTree(destDir);
        return false;
    }
    return true;
}

std::string ModuleImporter::GetCatalogUrl() {
    return "https://raw.githubusercontent.com/sirdiabo/starengine-catalog/main/catalog.txt";
}

std::string ModuleImporter::GetEngineVersion() {
#ifdef STARENGINE_VERSION
    return STARENGINE_VERSION;
#else
    return "";
#endif
}

static bool ReadCatalogCache(const fs::path& cachePath, std::string& outText) {
    std::error_code ec;
    if (!fs::is_regular_file(cachePath, ec)) return false;
    const uintmax_t size = fs::file_size(cachePath, ec);
    if (ec || size > ModuleCatalog::kMaxCatalogBytes) return false;
    std::ifstream in(cachePath, std::ios::binary);
    if (!in.is_open()) return false;
    std::ostringstream buffer;
    buffer << in.rdbuf();
    outText = buffer.str();
    return true;
}

static void WriteCatalogCache(const fs::path& cachePath, const std::string& text) {
    fs::path temp = cachePath;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return;
        out.write(text.data(), (std::streamsize)text.size());
        if (!out.good()) return;
    }
    std::error_code ec;
    fs::rename(temp, cachePath, ec);
    if (ec) fs::remove(temp, ec);
}

bool ModuleImporter::GetCatalog(bool forceRefresh, std::vector<CatalogEntry>& outEntries, std::string& outError,
                                 bool* outUsedStaleCache) {
    if (outUsedStaleCache) *outUsedStaleCache = false;
    outEntries.clear();

    const fs::path cachePath = fs::path(StarEngineHome::Directory()) / "catalog_cache.txt";
    std::error_code ec;
    const bool haveCache = fs::is_regular_file(cachePath, ec);

    ModuleCatalog::ParseResult parsed;
    std::string cachedText;
    const bool cacheReadable = haveCache && ReadCatalogCache(cachePath, cachedText);

    if (!forceRefresh && cacheReadable) {
        const auto age = fs::file_time_type::clock::now() - fs::last_write_time(cachePath, ec);
        const bool fresh = !ec && age >= std::chrono::seconds(0) && age < std::chrono::hours(24);
        if (fresh && ModuleCatalog::Parse(cachedText, parsed)) {
            outEntries = parsed.entries;
            return true;
        }
    }

    std::string downloaded;
    std::vector<std::string> argv = {"curl", "-fsSL", "--proto", "=https", "--proto-redir", "=https",
                                      "--max-filesize", std::to_string(ModuleCatalog::kMaxCatalogBytes),
                                      "--max-time", "20", GetCatalogUrl()};
    const bool reached = SafeProcess::RunCaptureStdout(argv, downloaded) == 0;
    if (reached) {
        if (ModuleCatalog::Parse(downloaded, parsed)) {
            WriteCatalogCache(cachePath, downloaded);
            outEntries = parsed.entries;
            return true;
        }
        outError = parsed.error;
    } else {
        outError = "Could not reach the module catalog. Check your connection.";
    }

    if (cacheReadable && ModuleCatalog::Parse(cachedText, parsed)) {
        outEntries = parsed.entries;
        if (outUsedStaleCache) *outUsedStaleCache = true;
        outError.clear();
        return true;
    }
    return false;
}

static fs::path CatalogThumbnailDirectory() {
    return fs::path(StarEngineHome::Directory()) / "catalog_thumbs";
}

std::string ModuleImporter::CatalogThumbnailPath(const CatalogEntry& entry) {
    if (!ModuleCatalog::IsValidThumbFileName(entry.thumb)) return "";
    const fs::path path = CatalogThumbnailDirectory() / entry.thumb;
    std::error_code ec;
    return fs::is_regular_file(path, ec) ? path.string() : "";
}

void ModuleImporter::FetchCatalogThumbnails(const std::vector<CatalogEntry>& entries, bool force) {
    const fs::path directory = CatalogThumbnailDirectory();
    std::error_code ec;
    fs::create_directories(directory, ec);

    const std::string baseUrl = "https://raw.githubusercontent.com/sirdiabo/starengine-catalog/main/thumbs/";
    int consecutiveFailures = 0;
    for (const CatalogEntry& entry : entries) {
        if (!ModuleCatalog::IsValidThumbFileName(entry.thumb)) continue;
        const fs::path target = directory / entry.thumb;
        if (!force && fs::is_regular_file(target, ec)) continue;

        fs::path partial = target;
        partial += ".part";
        fs::remove(partial, ec);

        std::vector<std::string> argv = {"curl", "-fsSL", "--proto", "=https", "--proto-redir", "=https",
                                          "--max-filesize", std::to_string(ModuleThumbnail::kMaxFileBytes),
                                          "--max-time", "15", "-o", partial.string(), baseUrl + entry.thumb};
        std::string output;
        std::vector<unsigned char> bytes;
        std::string decoder;
        const bool downloaded = SafeProcess::Run(argv, output) == 0 && ModuleThumbnail::Load(partial, bytes, decoder);
        if (!downloaded) {
            fs::remove(partial, ec);
            if (++consecutiveFailures >= 2) break;
            continue;
        }
        consecutiveFailures = 0;
        fs::rename(partial, target, ec);
        if (ec) fs::remove(partial, ec);
    }
}

bool ModuleImporter::CloneFromRepository(const std::string& ownerRepo,
                                           const std::string& tag,
                                           const std::string& projectModulesDir,
                                           std::string& outDestDir,
                                           std::string& outError,
                                           const OutputFn& onOutput) {
    if (!ModuleCatalog::IsValidRepoId(ownerRepo)) {
        outError = "Expected a repository in \"owner/repo\" form (letters, digits, . _ - only).";
        return false;
    }
    std::string repoName = ownerRepo.substr(ownerRepo.find('/') + 1);

    fs::path destDir = fs::path(projectModulesDir) / repoName;
    if (fs::exists(destDir)) {
        outError = "A module already exists at Modules/" + repoName;
        return false;
    }

    std::error_code ec;
    fs::create_directories(projectModulesDir, ec);

    if (!CloneRepository(ownerRepo, tag, destDir, outError, onOutput)) return false;

    fs::path manifestPath;
    ModuleManifest manifest;
    if (!FindManifestFile(destDir, manifestPath, manifest)) {
        outError = "Cloned " + ownerRepo + " but it has no .starmodule manifest at its root.";
        RemoveTree(destDir);
        return false;
    }

    manifest.repository = ownerRepo;
    ModuleManifest::SaveToFile(manifestPath.string(), manifest);

    outDestDir = destDir.string();
    return true;
}

bool ModuleImporter::UpdateModule(const CatalogEntry& entry,
                                    const std::string& installedDir,
                                    const std::vector<std::string>& allowedRoots,
                                    const std::string& stagingRoot,
                                    std::string& outError,
                                    const OutputFn& onOutput) {
    if (!ModuleManifest::IsValidName(entry.name) || !ModuleCatalog::IsValidRepoId(entry.repository)
        || !ModuleCatalog::IsValidTag(entry.tag)) {
        outError = "The catalog entry for this module is not valid.";
        return false;
    }

    const fs::path installed(installedDir);
    std::error_code ec;
    bool allowedLocation = false;
    for (const std::string& root : allowedRoots) {
        if (!root.empty() && PathSafety::IsDirectChildOf(root, installed)) allowedLocation = true;
    }
    if (!allowedLocation) {
        outError = "Only modules in the project's or the engine's Modules folder can be updated.";
        return false;
    }
    if (!fs::is_directory(installed, ec)) {
        outError = "The installed module folder could not be found.";
        return false;
    }

    fs::path installedManifestPath;
    ModuleManifest installedManifest;
    if (!FindManifestFile(installed, installedManifestPath, installedManifest) || installedManifest.name != entry.name) {
        outError = "The installed folder does not contain the module \"" + entry.name + "\".";
        return false;
    }

    const fs::path staging = fs::path(stagingRoot) / entry.name;
    const fs::path backup = fs::path(stagingRoot) / (entry.name + "_previous");
    RemoveTree(staging);
    RemoveTree(backup);
    fs::create_directories(stagingRoot, ec);

    if (!CloneRepository(entry.repository, entry.tag, staging, outError, onOutput)) return false;

    fs::path freshManifestPath;
    ModuleManifest fresh;
    if (!FindManifestFile(staging, freshManifestPath, fresh)) {
        outError = "The release " + entry.tag + " has no valid .starmodule manifest at its root.";
        RemoveTree(staging);
        return false;
    }
    if (fresh.name != entry.name) {
        outError = "The release " + entry.tag + " contains the module \"" + fresh.name + "\", not \"" + entry.name + "\".";
        RemoveTree(staging);
        return false;
    }
    ModuleVersion freshVersion, catalogVersion;
    if (!ModuleVersionUtil::Parse(fresh.version, freshVersion) || !ModuleVersionUtil::Parse(entry.version, catalogVersion)
        || ModuleVersionUtil::Compare(freshVersion, catalogVersion) != 0) {
        outError = "The release " + entry.tag + " reports version \"" + fresh.version + "\" but the catalog lists \""
                 + entry.version + "\". The module's manifest needs the same version as its release.";
        RemoveTree(staging);
        return false;
    }

    fresh.repository = entry.repository;
    ModuleManifest::SaveToFile(freshManifestPath.string(), fresh);

    if (!MoveDirectory(installed, backup, outError)) {
        RemoveTree(staging);
        return false;
    }
    std::string moveError;
    if (!MoveDirectory(staging, installed, moveError)) {
        RemoveTree(installed);
        std::string restoreError;
        MoveDirectory(backup, installed, restoreError);
        outError = "Could not install the update: " + moveError;
        return false;
    }
    RemoveTree(backup);
    return true;
}

bool ModuleImporter::RelocateModule(const std::string& fromDir,
                                     const std::string& toModulesDir,
                                     std::string& outDestDir,
                                     std::string& outError) {
    fs::path from(fromDir);
    fs::path to = fs::path(toModulesDir) / from.filename();

    if (fs::exists(to)) {
        outError = "A module already exists at " + to.string();
        return false;
    }

    if (!MoveDirectory(from, to, outError)) return false;

    outDestDir = to.string();
    return true;
}

bool ModuleImporter::CopyFromDisk(const std::string& manifestPath,
                                   const std::string& projectModulesDir,
                                   std::string& outDestDir,
                                   std::string& outError) {
    ModuleManifest manifest;
    if (!ModuleManifest::LoadFromFile(manifestPath, manifest)) {
        outError = "Failed to read manifest (missing, or the module name is invalid; names may only contain letters, digits and underscores and must start with a letter): " + manifestPath;
        return false;
    }

    fs::path sourceDir = fs::path(manifestPath).parent_path();
    fs::path destDir = fs::path(projectModulesDir) / manifest.name;

    std::error_code ec;
    if (fs::exists(destDir) && fs::equivalent(sourceDir, destDir, ec)) {
        outError = "Module already lives in this project's Modules folder.";
        return false;
    }
    if (fs::exists(destDir)) {
        outError = "A module named \"" + manifest.name + "\" is already imported.";
        return false;
    }

    fs::create_directories(destDir.parent_path(), ec);
    fs::copy(sourceDir, destDir, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);

    if (ec) {
        outError = "Import failed: " + ec.message();
        return false;
    }

    if (fs::exists(destDir / ".git")) {
        std::string gitOutput;
        std::vector<std::string> gitArgs = {"git", "-c", "protocol.ext.allow=never", "-C", destDir.string(), "submodule", "update", "--init", "--recursive"};
        int rc = SafeProcess::Run(gitArgs, gitOutput);
        if (rc != 0) {
            outError = "Imported, but failed to init submodules (git rc=" + std::to_string(rc) + "): " + gitOutput;
            return false;
        }
    }

    outDestDir = destDir.string();
    return true;
}
