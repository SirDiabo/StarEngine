#pragma once
#include <set>
#include <vector>
#include <string>
#include <memory>
#include <functional>
#include <cstdint>

class Actor;

class World {
public:
    static World& Get();

    Actor* SpawnActor(const std::string& className, const std::string& name = "");
    Actor* SpawnActorDeferred(const std::string& className, const std::string& name = "");
    void FinishSpawningActor(Actor* actor);
    void DestroyActor(Actor* actor);

    void BeginPlay();
    void Tick(float deltaTime);
    bool IsHoldingBeginPlay() const;
    bool IsHostOnlyCopy(const Actor* actor) const;
    std::vector<Actor*> FindActorsOfClass(const std::string& className) const;
    void ReleaseBeginPlay();
    void RunAfterBeginPlayRelease(std::function<void()> action);
    void EndPlay();
    void EndLevel();
    Actor* GetEngineActor(const std::string& role) const;
    std::vector<Actor*> GetPlayers() const;
    Actor* GetPlayer(int index) const;

    bool IsPlaying() const { return playing; }

    void SaveGame(const std::string& saveFile = "");
    void LoadGame(const std::string& saveFile = "");

    const std::vector<std::unique_ptr<Actor>>& GetActors() const { return actors; }
    bool IsActorValid(Actor* actor) const;
    bool IsPendingDestroy(const Actor* actor) const;
    const std::vector<std::string>& GetDestroyedLevelActorIds() const { return destroyedLevelActorIds; }

    Actor* GetViewTarget() const { return viewTarget; }
    const Actor* GetRenderViewer() const { return renderViewer ? renderViewer : viewTarget; }
    void SetRenderViewer(const Actor* viewer) { renderViewer = viewer; }
    void SetViewTarget(Actor* actor);

    Actor* GetInputFocus() const { return inputFocus; }
    void SetInputFocus(Actor* actor);

    uint32_t AllocateNetId();
    void ResetNetIds() { nextNetId = 1; }

    const std::string& GetCurrentLevelName() const { return currentLevelName; }
    void SetCurrentLevelName(const std::string& name) { currentLevelName = name; }
    const std::string& GetCurrentLevelPath() const { return currentLevelPath; }
    void SetCurrentLevelPath(const std::string& path) { currentLevelPath = path; }

    void RequestLoadLevel(const std::string& path);
    bool ConsumePendingLevelLoad(std::string& outPath);
    bool HasPendingLevelLoad() const { return hasPendingLevelLoad; }
    const std::string& PeekPendingLevelLoad() const { return pendingLevelPath; }
    uint32_t GetLevelSerial() const { return levelSerial; }

    void RequestQuit();
    bool ConsumeQuitRequest();

    using PreTickHook = std::function<void(float deltaTime)>;
    void AddPreTickHook(const std::string& name, PreTickHook hook);
    void RemovePreTickHook(const std::string& name);

private:
    std::vector<std::unique_ptr<Actor>> actors;
    std::vector<Actor*> pendingDestroy;
    std::vector<std::string> destroyedLevelActorIds;
    bool bulkDestroying = false;
    bool playing = false;
    bool beginPlayPending = false;
    bool hostOnlyWaiting = false;
    std::set<std::string> warnedClasses;
    std::vector<std::function<void()>> releaseActions;
    Actor* viewTarget = nullptr;
    const Actor* renderViewer = nullptr;
    Actor* inputFocus = nullptr;
    uint32_t nextNetId = 1;
    uint32_t levelSerial = 0;
    std::string currentLevelName;
    std::string currentLevelPath;
    std::string pendingLevelPath;
    bool hasPendingLevelLoad = false;
    bool quitRequested = false;

    struct NamedPreTickHook {
        std::string name;
        PreTickHook hook;
    };
    std::vector<NamedPreTickHook> preTickHooks;

    void BeginOrHold(Actor* actor);
    void WarnIfNotReplicating(Actor& actor);
    void FlushDestroyQueue();
    void EndActors(bool keepPersistent);
};
