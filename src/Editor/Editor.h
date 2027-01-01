#pragma once
#include "EditorTab.h"
#include "ConfirmPopup.h"
#include <vector>
#include <string>
#include <memory>

class LevelEditorTab;
class MenuBar;
class ProjectBrowser;
class LogPanel;
class AboutPanel;

class Editor {
public:
    bool StartPlayClient(const std::string& mapPath, const std::string& address);
    bool ClientFinished() const;
    void Initialize();
    ~Editor();
    void Render();

    LogPanel* GetLogPanel() const;

    void ShowProjectBrowser(bool forNew = false, bool allowCancel = false);
    bool WantsNewProject();
    bool WantsOpenProject();
    bool WantsSaveProject();
    bool WantsCancel();
    std::string GetNewProjectName() const;
    std::string GetOpenProjectPath() const;
    void ResetNewProjectFlag();
    void ResetSaveProjectFlag();
    void ResetCancelFlag();

    void CloseAllAssetEditorTabs();
    void CloseAssetTab(const std::string& fullPath);
    void ResetProjectState();

    void SaveLayout() const;
    void LoadLayout();

    void OpenDefaultMapIfSet();

    void SaveState() const;
    void RestoreState();

    std::string GetActiveMapPath() const;

private:
    void RenderEditorTabBar(float x, float y, float width);
    void OpenAssetInTab(const std::string& fullPath, const std::string& extension);
    void OpenMapInLevelTab(const std::string& fullPath);
    void OpenEditorSettingsTab();
    void OpenProjectSettingsTab();
    void OpenPackageTab();
    void HandleWindowMenuAction(const std::string& item);
    void HandleEditMenuAction(const std::string& item);
    void HandleHelpMenuAction(const std::string& item);
    void HandlePackageMenuAction(const std::string& item);

    std::string GetLayoutPath() const;

    static const float EDITOR_TAB_BAR_H;
    static const float MENU_BAR_H;

    std::vector<std::unique_ptr<EditorTab>> editorTabs;
    ConfirmPopup discardMapPopup;
    std::string pendingMapPath;
    int activeEditorTab = 0;

    LevelEditorTab* levelTab = nullptr;
    bool playClient = false;
    MenuBar*        menuBar  = nullptr;
    ProjectBrowser* projectBrowser = nullptr;
};