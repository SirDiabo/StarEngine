#pragma once
#include <memory>
#include "raylib.h"
#include "PlayOptions.h"

class PropertyPanel;

class PlayOptionsMenu {
public:
    PlayOptionsMenu();
    ~PlayOptionsMenu();

    void Open(Vector2 anchor);
    void Close();
    bool IsOpen() const;
    void Update();
    const PlayOptions& Options();

private:
    void Reload();
    void Rebuild();

    PlayOptions options;
    std::unique_ptr<PropertyPanel> panel;
    std::string loadedPath;
    bool dirty = false;
};
