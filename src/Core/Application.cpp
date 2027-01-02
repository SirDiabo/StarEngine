#include <functional>
#include "Runtime/Networking/NetEmulation.h"
#include "Application.h"
#include "MainThreadQueue.h"
#include "UndoManager.h"
#include "ProfilerRender.h"
#include "ProfilerCapture.h"
#include "Editor/Editor.h"
#include "Editor/PanelCache.h"
#include "Editor/LogPanel.h"
#include "Core/Project.h"
#include "Core/ProjectCreation.h"
#include "Core/Module.h"
#include "Core/AssetTypeRegistry.h"
#include "Core/StarMaterial.h"
#include "Core/BuildRunner.h"
#include "Core/EmbeddedAssets.h"
#include "Core/ExecutablePath.h"
#include "Core/SafeProcess.h"
#include "Core/Widgets/WidgetAsset.h"
#include "Core/Widgets/WidgetElement.h"
#include "Core/EditorAssetHandlerRegistry.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Editor/WidgetEditorTab.h"
#include "Editor/SoundPreviewTab.h"
#include "Runtime/StarMap.h"
#include "Runtime/World.h"
#include "Runtime/AudioCore.h"
#include "Runtime/AssetCache.h"
#include "Runtime/DebugDraw.h"
#include "Runtime/Components/CameraComponent.h"
#include "Runtime/CollisionDebug.h"
#include "Runtime/ActorClassCache.h"
#include "Editor/ActorAssetSupport.h"
#include "raylib.h"
#include <filesystem>
#include <fstream>
#include <cstdarg>
#include <cstdio>

namespace fs = std::filesystem;

static LogPanel* activeLogPanel = nullptr;

static void ForwardTraceLogToPanel(int logLevel, const char* text, va_list args) {
    if (!activeLogPanel) return;
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(nullptr, 0, text, copy);
    va_end(copy);
    if (needed < 0) return;
    std::string buffer((size_t)needed + 1, '\0');
    vsnprintf(&buffer[0], buffer.size(), text, args);
    buffer.resize((size_t)needed);

    LogLevel level = LogLevel::Info;
    if (logLevel == LOG_WARNING) level = LogLevel::Warning;
    else if (logLevel == LOG_ERROR || logLevel == LOG_FATAL) level = LogLevel::Error;

    activeLogPanel->AddLog(buffer, level);
}

static bool CreateProject(const std::string& name, const std::function<void()>& resetOpenProject) {
    fs::path projFile;
    std::string error;
    if (!ProjectCreation::CreateFolders(Project::GetProjectsDirectory(), name, projFile, error)) {
        TraceLog(LOG_ERROR, "Could not create project \"%s\": %s", name.c_str(), error.c_str());
        return false;
    }

    if (resetOpenProject) resetOpenProject();
    Project::Get().Load(projFile.string());
    Project::Get().Save();
    return true;
}

bool Application::Initialize(int argc, char* argv[]) {
    SetTraceLogLevel(LOG_ALL);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "StarEngine " STARENGINE_VERSION);
    MainThreadQueue::MarkMainThread();
    SetExitKey(0);
    SetTargetFPS(60);
    AudioCore::Get().InitDevice();

    std::string exePath = GetExecutablePath();
    if (exePath.empty() && argc > 0) exePath = argv[0];
    EmbeddedAssets::Get().Init(exePath);

    {
        Image icon = EmbeddedAssets::Get().LoadImageAsset("logo.png");
        if (icon.data) {
            SetWindowIcon(icon);
            UnloadImage(icon);
        }
    }

    editor = new Editor();
    editor->Initialize();

    AssetTypeInfo mapType;
    mapType.typeName = "StarMap";
    mapType.extension = ".starmap";
    mapType.category = "Scene";
    mapType.createAsset = [](const std::string& fullPath, const std::string& assetName) {
        StarMap map;
        map.mapName = assetName;
        return map.SaveToFile(fullPath);
    };
    AssetTypeRegistry::Get().RegisterType(mapType);

    AssetTypeInfo meshType;
    meshType.typeName = "Mesh";
    meshType.extension = ".starasset";
    meshType.category = "Mesh";
    AssetTypeRegistry::Get().RegisterType(meshType);

    AssetTypeInfo textureType;
    textureType.typeName = "Texture";
    textureType.extension = ".startex";
    textureType.category = "Mesh";
    AssetTypeRegistry::Get().RegisterType(textureType);

    AssetTypeInfo materialType;
    materialType.typeName = "Material";
    materialType.extension = ".starmat";
    materialType.category = "Mesh";
    materialType.createAsset = [](const std::string& fullPath, const std::string& assetName) {
        StarMaterial mat;
        return mat.SaveToFile(fullPath);
    };
    AssetTypeRegistry::Get().RegisterType(materialType);

    AssetTypeInfo animationType;
    animationType.typeName = "Animation";
    animationType.extension = ".staranim";
    animationType.category = "Mesh";
    AssetTypeRegistry::Get().RegisterType(animationType);

    AssetTypeInfo widgetType;
    widgetType.typeName = "Widget";
    widgetType.extension = ".starwidget";
    widgetType.category = "UI";
    auto createWidgetAsset = [](const std::string& fullPath, const std::string& assetName, const std::string& interfaceName) {
        WidgetAssetData data;
        data.assetName = assetName;
        data.parentClass = "Widget";
        if (const ProgrammingInterfaceInfo* provider = ProgrammingInterfaceRegistry::Get().Find(interfaceName)) {
            data.programmingInterface = provider->name;
            if (provider->createDefaultContent) data.behaviorContent = provider->createDefaultContent();
        }
        bool saved = WidgetAsset::SaveWidgetAsset(fullPath, data);
        delete data.rootElement;
        delete data.behaviorContent;
        return saved;
    };
    widgetType.listCreateVariants = []() {
        std::vector<AssetCreateVariant> variants;
        for (const ProgrammingInterfaceInfo* provider : ProgrammingInterfaceRegistry::Get().GetAvailableForWidgets()) {
            variants.push_back({ provider->name, provider->name });
        }
        return variants;
    };
    widgetType.createAssetVariant = createWidgetAsset;
    widgetType.createAsset = [createWidgetAsset](const std::string& fullPath, const std::string& assetName) {
        std::vector<const ProgrammingInterfaceInfo*> available = ProgrammingInterfaceRegistry::Get().GetAvailableForWidgets();
        return createWidgetAsset(fullPath, assetName, available.size() == 1 ? available[0]->name : std::string());
    };
    widgetType.renameAsset = [](const std::string& fullPath, const std::string& newAssetName) {
        WidgetAssetData data;
        if (!WidgetAsset::LoadWidgetAsset(fullPath, data)) return false;
        data.assetName = newAssetName;
        bool saved = WidgetAsset::SaveWidgetAsset(fullPath, data);
        delete data.rootElement;
        delete data.behaviorContent;
        return saved;
    };
    AssetTypeRegistry::Get().RegisterType(widgetType);

    EditorAssetHandlerInfo widgetHandler;
    widgetHandler.extension = ".starwidget";
    widgetHandler.createTab = [](const std::string& fullPath, const EditorServices& services) -> EditorTab* {
        auto* tab = new WidgetEditorTab(fullPath);
        tab->SetSharedLogPanel(services.sharedLogPanel);
        tab->SetViewportPanel(services.sharedViewportPanel);
        return tab;
    };
    EditorAssetHandlerRegistry::Get().RegisterHandler(widgetHandler);

    AssetTypeInfo soundType;
    soundType.typeName = "Sound";
    soundType.extension = ".starsound";
    soundType.category = "Audio";
    AssetTypeRegistry::Get().RegisterType(soundType);

    EditorAssetHandlerInfo soundHandler;
    soundHandler.extension = ".starsound";
    soundHandler.createTab = [](const std::string& fullPath, const EditorServices&) -> EditorTab* {
        return new SoundPreviewTab(fullPath);
    };
    EditorAssetHandlerRegistry::Get().RegisterHandler(soundHandler);

    RegisterActorAssetSupport();

    activeLogPanel = editor->GetLogPanel();
    SetTraceLogCallback(ForwardTraceLogToPanel);
    SetTraceLogLevel(LOG_INFO);

    if (argc > 1) {
        Project::Get().Load(argv[1]);
        projectPath = argv[1];
    }

    ModuleManager::Get().InitializeAll();

    SetCollisionDebugEnabled(true);
    DebugDraw::LoadSettings();

    if (argc > 6 && std::string(argv[2]) == "--play-client") {
        const std::string title = std::string("StarEngine - Client ") + argv[5];
        SetWindowTitle(title.c_str());
        SetWindowSize(960, 540);
        const int offset = 60 * std::atoi(argv[5]);
        SetWindowPosition(offset, offset);
        NetEmulation::Set(NetEmulationSettings::FromText(argv[6]));
        running = editor->StartPlayClient(argv[3], argv[4]);
        if (!running) TraceLog(LOG_ERROR, "Play client: could not join %s", argv[4]);
        return running;
    }

    editor->RestoreState();

    if (argc > 1) {
        editor->OpenDefaultMapIfSet();
    } else {
        editor->ShowProjectBrowser();
    }

    running = true;
    
    BuildRunner::Get().SetRelaunchCallback([this]() {
        this->RequestRelaunch();
    });
    
    return true;
}

void Application::Run() {
    while (!WindowShouldClose() && running) {
        Profiler::BeginFrame();
        MainThreadQueue::Pump();
        ProfilerGpu::Pump();
        ProfilerCapture::Pump();

        if (pendingRelaunch) {
            projectPath = Project::Get().GetProjectFilePath();
            editor->SaveLayout();
            editor->SaveState();
            Shutdown();
            Relaunch();
            running = false;
            break;
        }

        if (editor->WantsNewProject()) {
            std::string name = editor->GetNewProjectName();
            if (!name.empty()) {
                CreateProject(name, [this]() {
                    if (World::Get().IsPlaying()) World::Get().EndPlay();
                    editor->CloseAllAssetEditorTabs();
                    editor->ResetProjectState();
                    UndoManager::Get().Clear();
                    AssetCache::Get().Clear();
                    ActorClassCache::Get().Clear();
                });
                editor->ResetNewProjectFlag();
            }
        }

        if (editor->WantsOpenProject()) {
            std::string path = editor->GetOpenProjectPath();
            if (!path.empty()) {
                if (World::Get().IsPlaying()) World::Get().EndPlay();
                editor->CloseAllAssetEditorTabs();
                editor->ResetProjectState();
                UndoManager::Get().Clear();
                AssetCache::Get().Clear();
                ActorClassCache::Get().Clear();
                Project::Get().Load(path);
                ModuleManager::Get().ShutdownAll();
                ModuleManager::Get().InitializeAll();
                editor->RestoreState();
                editor->ResetNewProjectFlag();
                editor->OpenDefaultMapIfSet();
            }
        }

        if (editor->WantsSaveProject()) {
            Project::Get().Save();
            editor->ResetSaveProjectFlag();
        }

        if (editor->ClientFinished()) running = false;

        if (editor->WantsCancel()) {
            if (Project::Get().GetRootPath().empty()) {
                running = false;
            }
            editor->ResetCancelFlag();
        }

        BeginDrawing();
        ClearBackground({20, 20, 20, 255});
        PanelCache::BeginFrame();
        float deltaTime = GetFrameTime();
        {
            PROFILE_SCOPE("Module Updates");
            ModuleManager::Get().UpdateAll(deltaTime);
        }
        World::Get().Tick(deltaTime);
        {
            PROFILE_RENDER_SCOPE("Editor UI");
            editor->Render();
        }
        if (Profiler::IsEnabled()) {
            PROFILE_SCOPE("Flush Render Batch");
            rlDrawRenderBatchActive();
            ProfilerGpu::FrameEnd();
        }
        {
            PROFILE_WAIT_SCOPE("EndDrawing (swap, frame limiter, input)");
            EndDrawing();
        }
    }
}

void Application::Shutdown() {
    MainThreadQueue::Shutdown();
    delete editor;
    editor = nullptr;
    ModuleManager::Get().ShutdownAll();
    AudioCore::Get().CloseDevice();
    CloseWindow();
}

void Application::RequestRelaunch() {
    pendingRelaunch = true;
}

void Application::Relaunch() {
    fs::path exeDir = GetApplicationDirectory();
    std::string exeName = "StarEngine";
#ifdef _WIN32
    exeName = "StarEngine.exe";
#endif

    std::vector<std::string> argv = { (exeDir / exeName).string() };
    if (!projectPath.empty()) argv.push_back(projectPath);

    std::string log;
    SafeProcess::Run(argv, log);
}
