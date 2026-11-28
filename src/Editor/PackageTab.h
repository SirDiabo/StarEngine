#pragma once
#include "UITheme.h"
#include "EditorTab.h"
#include "ChoicePopup.h"
#include "ConfirmPopup.h"
#include "TrustProjectPopup.h"
#include "Core/PackagePlatform.h"
#include "Core/PackageCipher.h"
#include "Core/PackageCompression.h"
#include "Core/PackageRunner.h"
#include "Core/Project.h"
#include "Core/AsyncTask.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class MenuBar;
class Widget;
class TextElement;

class PackageTab : public EditorTab {
public:
    ~PackageTab() override;
    void Initialize() override;
    void Render(float x, float y, float width, float height) override;
    void BuildMenus(MenuBar* menuBar) override;

    void SetUnsavedLevelCheck(std::function<bool()> checkFn) { hasUnsavedLevelChanges = checkFn; }
    void SetSaveLevelCallback(std::function<void()> saveFn) { saveLevelCallback = saveFn; }

private:
    void BeginPackage();
    void RunPackage();
    void ChooseDefaultPlatform();

    std::vector<PackagePlatformInfo> platforms;
    std::shared_ptr<PackagePlatformProbe> platformProbe;
    int selectedPlatformIndex = 0;
    GameRenderer renderer = GameRenderer::Hardware;
    std::string cipher = CookCiphers::ChaCha12;
    std::vector<std::string> cipherChoiceIds;
    std::string compression = PackCompressions::Deflate;
    std::vector<std::string> compressionChoiceIds;
    PackageFormat format = PackageFormat::SingleFile;
    std::string outputDir;
    Widget* outputChrome = nullptr;
    UITheme::Stamp themeStamp;
    TextElement* outputField = nullptr;

    ChoicePopup platformPopup;
    ChoicePopup rendererPopup;
    
    ChoicePopup formatPopup;
    ChoicePopup compressionPopup;
    ChoicePopup cipherPopup;
    ConfirmPopup unsavedLevelPopup;
    TrustProjectPopup trustPopup;

    std::function<bool()> hasUnsavedLevelChanges;
    std::function<void()> saveLevelCallback;

    bool hasResult = false;
    bool lastSuccess = false;
    std::string resultMessage;
    std::string resultLog;
    float logScrollOffset = 0.0f;

    AsyncTask packageTask;
    bool packageRunning = false;
};
