#pragma once
#include "UITheme.h"
#include "Core/Panel.h"
#include "Core/Module.h"
#include "Core/ModuleImporter.h"
#include "Core/AsyncTask.h"
#include "ChoicePopup.h"
#include "ConfirmPopup.h"
#include "TrustProjectPopup.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <unordered_map>

class Widget;
class TextElement;

class LogPanel;

class ModuleBrowserPanel : public Panel {
public:
    void Initialize() override;
    void Render() override;
    float CacheRefreshInterval() const override { return (rebuildRunning || netBusy) ? -1.0f : 0.1f; }

    void SetLogPanel(LogPanel* panel) { logPanel = panel; }

private:
    enum class InputMode { None, RepositoryEntry, CatalogList };

    void RenderImportBar();
    void RenderRepositoryEntry(Rectangle area);
    void RenderCatalogList(Rectangle area);

    void ImportFromDisk();
    void BeginRepositoryEntry();
    void ConfirmRepositoryEntry(const std::string& ownerRepo, const std::string& tag = "");
    void BeginCatalogBrowse();
    void HandleImportedModule(const std::string& destDir);
    void FinishImport(bool success, const std::string& message);
    void StartRebuildAsync();
    void RunWhenTrusted(std::function<void()> action);
    void ApplyPendingToggles();
    void AskUninstall(const std::string& moduleName, const std::string& moduleDir);
    void Uninstall();

    struct NetResult {
        std::vector<CatalogEntry> entries;
        std::string destDir;
    };
    enum class NetKind { None, Catalog, Thumbnails, Clone, Update };

    void StartCatalogFetch(bool force);
    void StartThumbnailFetch(bool force);
    void RefreshCatalogThumbPaths();
    void StartClone(const std::string& ownerRepo, const std::string& tag);
    void StartUpdate(const CatalogEntry& entry, const std::string& installedDir);
    void PollNetwork();
    void ApplyCatalog(const std::vector<CatalogEntry>& entries);

    LogPanel* logPanel = nullptr;
    std::string statusMessage;

    ChoicePopup importMenu;
    InputMode inputMode = InputMode::None;

    std::vector<CatalogEntry> catalogEntries;
    std::string catalogError;
    bool catalogLoading = false;

    ChoicePopup engineOrProjectPopup;
    TrustProjectPopup trustPopup;
    std::function<void()> actionAfterTrust;
    std::string pendingRelocateDir;

    ConfirmPopup uninstallPopup;
    std::string uninstallName;
    std::string uninstallDir;
    bool rebuildMarked = false;

    std::unordered_map<std::string, bool> pendingToggles;

    AsyncTask netTask;
    NetKind netKind = NetKind::None;
    std::shared_ptr<NetResult> netResult;
    bool netBusy = false;
    bool updateCheckStarted = false;
    std::unordered_map<std::string, CatalogEntry> latestByName;
    std::unordered_map<std::string, std::string> catalogThumbPaths;
    bool forceThumbnailRefresh = false;
    int catalogFirstRow = 0;

    AsyncTask rebuildTask;
    bool rebuildRunning = false;

    Widget* listChrome = nullptr;
    UITheme::Stamp themeStamp;
    size_t builtListCount = (size_t)-1;
    unsigned builtRevision = 0;

    Widget* controlsChrome = nullptr;

    Widget* repoChrome = nullptr;
    TextElement* repoTextField = nullptr;

    void EnsureListChrome();
    void EnsureControlsChrome();
    void EnsureRepoChrome();
};
