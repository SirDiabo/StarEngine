#pragma once
#include "ModuleCatalog.h"
#include <functional>
#include <string>
#include <vector>

class ModuleImporter {
public:
    using OutputFn = std::function<void(const std::string&)>;

    static std::string GetCatalogUrl();

    static std::string GetEngineVersion();

    static bool GetCatalog(bool forceRefresh, std::vector<CatalogEntry>& outEntries, std::string& outError,
                            bool* outUsedStaleCache = nullptr);

    static std::string CatalogThumbnailPath(const CatalogEntry& entry);

    static void FetchCatalogThumbnails(const std::vector<CatalogEntry>& entries, bool force);

    static bool CloneFromRepository(const std::string& ownerRepo,
                                     const std::string& tag,
                                     const std::string& projectModulesDir,
                                     std::string& outDestDir,
                                     std::string& outError,
                                     const OutputFn& onOutput = nullptr);

    static bool UpdateModule(const CatalogEntry& entry,
                              const std::string& installedDir,
                              const std::vector<std::string>& allowedRoots,
                              const std::string& stagingRoot,
                              std::string& outError,
                              const OutputFn& onOutput = nullptr);

    static bool CopyFromDisk(const std::string& manifestPath,
                              const std::string& projectModulesDir,
                              std::string& outDestDir,
                              std::string& outError);

    static bool RelocateModule(const std::string& fromDir,
                                const std::string& toModulesDir,
                                std::string& outDestDir,
                                std::string& outError);
};
