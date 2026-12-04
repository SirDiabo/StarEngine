#pragma once
#include "PopupWindow.h"
#include <functional>
#include <string>
#include <vector>

class Widget;
class PropertyPanel;

class SaveActorDialog {
public:
    static SaveActorDialog& Get();

    struct Result {
        std::string name;
        std::string folder;
        std::string interfaceName;
    };

    using ConfirmCallback = std::function<bool(const Result& result, std::string& outError)>;

    void Open(const std::string& title, const std::string& defaultName, const std::string& defaultFolder,
              const std::vector<std::string>& interfaces, ConfirmCallback onConfirm,
              const std::string& assetExtension = ".staractor");
    bool IsOpen() const { return active; }
    void Render();

private:
    void Finish(bool confirmed);
    std::vector<struct PropertyRow> BuildRows();
    void EnsureChrome();

    bool active = false;
    std::string title;
    std::string extension = ".staractor";
    Result values;
    std::vector<std::string> interfaces;
    std::string error;
    ConfirmCallback onConfirm;
    PopupWindow window;
    PropertyPanel* panel = nullptr;
    Widget* chrome = nullptr;
};
