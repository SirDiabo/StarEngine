#include "Core/Module.h"
#include "Core/ModuleSettings.h"
#include "Core/GameVersion.h"
#include "Core/Project.h"
#include "Core/ContentPathResolver.h"
#include "Core/SavePaths.h"
#include "Core/BakedKey.h"
#include "Core/CookedEntry.h"
#include "Core/CookedFile.h"
#include "Core/PackageCipher.h"
#include "Core/StarPak.h"
#include "Core/PackageBundle.h"
#include "Core/ExecutablePath.h"
#include "Core/InputMappingRegistry.h"
#include "Core/AudioConfig.h"
#include "Runtime/PackagedGameConfig.h"
#include "Runtime/World.h"
#include "Runtime/Actor.h"
#include "Runtime/StarMap.h"
#include "Runtime/AssetCache.h"
#include "Runtime/AudioCore.h"
#include "Runtime/Components/WidgetComponent.h"
#include "Core/Widgets/WidgetRenderer.h"
#include "Core/RenderPipeline.h"
#include "Core/GameSession.h"
#include "Runtime/EngineClasses.h"
#include "Core/SaveSlots.h"
#include "Core/ProfilerRender.h"
#include "Core/ProfilerRuntime.h"
#include "Core/RenderSettings.h"
#include "Core/ShadingTechniqueRegistry.h"
#include "Modules.modules.generated.h"
#include "raylib.h"
#include <filesystem>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#include <cstdio>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <cstdlib>
#endif

namespace fs = std::filesystem;

static std::string FindBootstrapFile(const fs::path& exeDir) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(exeDir, ec)) {
        if (entry.path().extension() == ".starproject") return entry.path().string();
    }

    fs::path candidate = exeDir / (fs::path(exeDir).stem().string() + ".starproject");
    if (fs::exists(candidate)) return candidate.string();

    return "";
}

#ifdef __EMSCRIPTEN__
static std::vector<uint8_t> g_webPakBytes;
static bool g_webPakReady = false;

extern "C" void OnWebPakLoaded(void* userData, void* data, int size) {
    g_webPakBytes.assign((uint8_t*)data, (uint8_t*)data + size);
    g_webPakReady = true;
}

static std::string FetchTextSync(const std::string& url) {
    char* raw = (char*)EM_ASM_PTR({
        try {
            var xhr = new XMLHttpRequest();
            xhr.open('GET', UTF8ToString($0), false);
            xhr.send(null);
            if (xhr.status === 200) return stringToNewUTF8(xhr.responseText);
        } catch (e) {}
        return 0;
    }, url.c_str());
    if (!raw) return "";
    std::string text(raw);
    free(raw);
    return text;
}
#endif

static bool ReadPakEntry(const StarPak::Reader& pak, const BakedKey::Material& material, const char* path, std::vector<uint8_t>& out) {
    std::string error;
    if (CookedEntry::Read(pak, material.cipher, material.key, path, out, error)) return true;
    TraceLog(LOG_ERROR, "GameMain: could not read %s from the package: %s", path, error.c_str());
    return false;
}

static bool UsePackedContent(StarPak::Reader&& pak, const BakedKey::Material& material, PackagedGameConfig* bootInto, std::vector<uint8_t>& embeddedIcon) {
    std::vector<uint8_t> bytes;
    if (bootInto != nullptr) {
        if (!ReadPakEntry(pak, material, StarPak::kBootConfigPath, bytes) || bytes.empty()) {
            TraceLog(LOG_ERROR, "GameMain: pak loaded but boot config entry was empty");
            return false;
        }
        if (!PackagedGameConfig::LoadFromText(std::string(bytes.begin(), bytes.end()), *bootInto)) {
            TraceLog(LOG_ERROR, "GameMain: failed to parse boot config from pak");
            return false;
        }
    }
    if (pak.HasEntry(StarPak::kInputMappingsPath) && ReadPakEntry(pak, material, StarPak::kInputMappingsPath, bytes)) {
        InputMappingRegistry::Get().LoadFromText(std::string(bytes.begin(), bytes.end()));
    }
    if (pak.HasEntry(StarPak::kAudioConfigPath) && ReadPakEntry(pak, material, StarPak::kAudioConfigPath, bytes)) {
        AudioConfig::LoadPakText(std::string(bytes.begin(), bytes.end()));
    }
    if (pak.HasEntry(StarPak::kIconPath)) ReadPakEntry(pak, material, StarPak::kIconPath, embeddedIcon);
    CookedFile::SetActivePak(std::move(pak), material.cipher, material.key);
    return true;
}

int main(int argc, char* argv[]) {
    std::string resolvedExe = GetExecutablePath();
    fs::path exePath = !resolvedExe.empty() ? fs::path(resolvedExe) : (argc > 0 ? fs::path(argv[0]) : fs::path());
    std::error_code ec;
    if (!exePath.empty()) exePath = fs::absolute(exePath, ec);
    fs::path exeDir = exePath.empty() ? fs::current_path() : exePath.parent_path();
    if (exeDir.empty()) exeDir = fs::current_path();
    exeDir = fs::absolute(exeDir, ec);

    std::string bootstrapPath = FindBootstrapFile(exeDir);
    if (bootstrapPath.empty()) {
        fs::path cwd = fs::current_path();
        bootstrapPath = FindBootstrapFile(cwd);
    }

    PackagedGameConfig config;
    std::vector<uint8_t> embeddedIcon;

    BakedKey::Material material;
    const bool haveKey = BakedKey::Get(material);

    StarPak::Reader pak;
    bool packaged = !exePath.empty() && haveKey && pak.LoadFromExecutable(exePath.string(), material.key);
    const char* pakSource = "pak";
#ifndef __EMSCRIPTEN__
    if (!packaged && !exePath.empty() && haveKey) {
        for (const std::string& candidate : PackageBundle::ExternalPakCandidates(exePath.string())) {
            if (!fs::exists(candidate)) continue;
            StarPak::Reader external;
            if (external.LoadFile(candidate, material.key) && external.HasEntry(StarPak::kBootConfigPath)) {
                pak = std::move(external);
                packaged = true;
                pakSource = "external pak";
                break;
            }
        }
    }
#endif
    if (packaged) {
        if (!UsePackedContent(std::move(pak), material, &config, embeddedIcon)) return 1;
        TraceLog(LOG_INFO, "GameMain: loaded %s, name=%s defaultMap=%s", pakSource, config.name.c_str(), config.defaultMap.c_str());
    } else {
#ifdef _WIN32
        AllocConsole();
        FILE* consoleOut = nullptr;
        FILE* consoleErr = nullptr;
        freopen_s(&consoleOut, "CONOUT$", "w", stdout);
        freopen_s(&consoleErr, "CONOUT$", "w", stderr);
#endif
        std::string bootstrapPath = FindBootstrapFile(exeDir);
        fs::path bootstrapDir = exeDir;
        if (bootstrapPath.empty()) {
            fs::path cwd = fs::current_path();
            bootstrapPath = FindBootstrapFile(cwd);
            if (!bootstrapPath.empty()) bootstrapDir = cwd;
        }

        bool bootstrapLoaded = false;
        bool pakLoaded = false;
#ifdef __EMSCRIPTEN__
        if (bootstrapPath.empty()) {
            fs::path candidate = bootstrapDir / "StarEngineGame.starproject";
            if (fs::exists(candidate)) bootstrapPath = candidate.string();
        }

        if (!bootstrapLoaded && !bootstrapPath.empty() && PackagedGameConfig::LoadFromFile(bootstrapPath, config)) {
            bootstrapLoaded = true;
        }

        if (!bootstrapLoaded) {
            std::string text = FetchTextSync("StarEngineGame.starproject");
            if (!text.empty() && PackagedGameConfig::LoadFromText(text, config)) {
                bootstrapLoaded = true;
            }
        }

        if (!pakLoaded) {
            emscripten_async_wget_data("content.starpak", NULL, OnWebPakLoaded, NULL);
            for (int i = 0; i < 600 && !g_webPakReady; ++i) emscripten_sleep(50);
            if (g_webPakReady) {
                StarPak::Reader sibling;
                if (haveKey && sibling.LoadBuffer(g_webPakBytes, material.key)) {
                    pakLoaded = UsePackedContent(std::move(sibling), material, nullptr, embeddedIcon);
                    if (pakLoaded) TraceLog(LOG_INFO, "GameMain: loaded sibling pak async, name=%s defaultMap=%s", config.name.c_str(), config.defaultMap.c_str());
                }
            }
        }

        if (!pakLoaded) {
            ContentPathResolver::SetContentRoot((bootstrapDir / "Content").string());
            InputMappingRegistry::Get().Load(bootstrapDir.string());
            AudioConfig::LoadLoose(bootstrapDir.string());
            TraceLog(LOG_INFO, "GameMain: loaded loose bootstrap, name=%s defaultMap=%s", config.name.c_str(), config.defaultMap.c_str());
        }
#else
        if (bootstrapPath.empty()) {
            fs::path candidate = bootstrapDir / (fs::path(bootstrapDir).stem().string() + ".starproject");
            if (fs::exists(candidate)) bootstrapPath = candidate.string();
        }

        if (!bootstrapLoaded && (bootstrapPath.empty() || !PackagedGameConfig::LoadFromFile(bootstrapPath, config))) {
            TraceLog(LOG_ERROR, "GameMain: no embedded pak and no .starproject bootstrap found next to the exe");
            return 1;
        }

        fs::path siblingPak = bootstrapDir / "content.starpak";
        if (fs::exists(siblingPak)) {
            StarPak::Reader sibling;
            if (haveKey && sibling.LoadFile(siblingPak.string(), material.key) && UsePackedContent(std::move(sibling), material, nullptr, embeddedIcon)) {
                TraceLog(LOG_INFO, "GameMain: loaded sibling pak, name=%s defaultMap=%s", config.name.c_str(), config.defaultMap.c_str());
            } else {
                ContentPathResolver::SetContentRoot((bootstrapDir / "Content").string());
                InputMappingRegistry::Get().Load(bootstrapDir.string());
                AudioConfig::LoadLoose(bootstrapDir.string());
                TraceLog(LOG_INFO, "GameMain: loaded loose bootstrap, name=%s defaultMap=%s", config.name.c_str(), config.defaultMap.c_str());
            }
        } else {
            ContentPathResolver::SetContentRoot((bootstrapDir / "Content").string());
            InputMappingRegistry::Get().Load(bootstrapDir.string());
            AudioConfig::LoadLoose(bootstrapDir.string());
            TraceLog(LOG_INFO, "GameMain: loaded loose bootstrap, name=%s defaultMap=%s", config.name.c_str(), config.defaultMap.c_str());
        }
#endif
    }

    ModuleSettings::Get().ApplyPackaged(config.projectModuleSettings);
    if (GameVersion::IsValid(config.gameVersion)) Project::Get().GetSettings().gameVersion = config.gameVersion;
    if (EngineClasses::IsProjectClassRef(config.gameActorClass)) Project::Get().GetSettings().gameActorClass = config.gameActorClass;
    RegisterAllModules();
    SavePaths::SetPackagedGameName(config.name);
    if (!ModuleManager::Get().InitializeAll()) return 1;

    RenderSettings::Get().SetRenderScale(config.renderScale);
    RenderSettings::Get().SetShadingType(config.shadingType);
    RenderSettings::Get().SetLightingQuality(LightingQualityFromName(config.lightingQuality));

    const ShadingTechnique* activeTechnique = ShadingTechniqueRegistry::Get().FindAvailable(config.shadingType);
    if (activeTechnique && activeTechnique->applyPackagedSettings) {
        activeTechnique->applyPackagedSettings(config.moduleSettings);
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, config.name.c_str());
    SetExitKey(0);
    SetTargetFPS(60);
    AudioCore::Get().InitDevice();
    ProfilerRuntime::Initialize(ProfilerRuntime::ParseArguments(argc, argv, std::getenv("STARENGINE_PROFILE")), config.name);

    RenderTexture2D renderTarget{};
    int renderTargetWidth = 0;
    int renderTargetHeight = 0;

    bool windowIconSet = false;
    if (!embeddedIcon.empty()) {
        Image icon = LoadImageFromMemory(".png", embeddedIcon.data(), (int)embeddedIcon.size());
        if (icon.data) {
            SetWindowIcon(icon);
            UnloadImage(icon);
            windowIconSet = true;
        }
    }
    fs::path iconPath = exeDir / "icon.png";
    if (!windowIconSet && fs::exists(iconPath)) {
        Image icon = LoadImage(iconPath.string().c_str());
        if (icon.data) {
            SetWindowIcon(icon);
            UnloadImage(icon);
        }
    }

    StarMap map;
    if (!config.defaultMap.empty()) {
        if (!map.LoadFromFile(config.defaultMap)) {
            TraceLog(LOG_ERROR, "GameMain: failed to load default map '%s'", config.defaultMap.c_str());
        }
    } else {
        TraceLog(LOG_WARNING, "GameMain: no default map set, starting with an empty world");
    }
    SaveSlots::OnPlayBegin();
    GameSession::BeginSession(map);
    TraceLog(LOG_INFO, "GameMain: spawned %d actors", (int)World::Get().GetActors().size());

    Camera3D camera{};
    camera.position = {0, 400, 800};
    camera.target = {0, 0, 0};
    camera.up = {0, 1, 0};
    camera.fovy = 50.0f;
    camera.projection = CAMERA_PERSPECTIVE;
    GameSession::UpdateActiveCamera(camera);

    double perfTickAccum = 0.0, perfRenderAccum = 0.0, perfPresentAccum = 0.0;
    int perfSampleCount = 0;

    while (!WindowShouldClose()) {
        ProfilerRuntime::BeginFrame();
        float deltaTime = GetFrameTime();

        double perfTickStart = GetTime();
        {
            PROFILE_SCOPE("Module Updates");
            ModuleManager::Get().UpdateAll(deltaTime);
        }
        World::Get().Tick(deltaTime);
        perfTickAccum += GetTime() - perfTickStart;

        std::string requestedLevelPath;
        if (World::Get().ConsumePendingLevelLoad(requestedLevelPath)) {
            PROFILE_SCOPE("Level Load");
            StarMap newMap;
            if (newMap.LoadFromFile(requestedLevelPath)) {
                map = newMap;
                GameSession::ChangeLevel(map);
            } else {
                TraceLog(LOG_ERROR, "GameMain: failed to load level '%s'", requestedLevelPath.c_str());
            }
        }

        if (World::Get().ConsumeQuitRequest()) break;

        GameSession::UpdateActiveCamera(camera);

        if ((IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) && IsKeyPressed(KEY_ENTER)) {
            ToggleBorderlessWindowed();
        }

        int screenWidth = GetScreenWidth();
        int screenHeight = GetScreenHeight();
        int scaledWidth = (int)(screenWidth * RenderSettings::Get().GetRenderScale());
        int scaledHeight = (int)(screenHeight * RenderSettings::Get().GetRenderScale());
        if (scaledWidth < 1) scaledWidth = 1;
        if (scaledHeight < 1) scaledHeight = 1;

        if (scaledWidth != renderTargetWidth || scaledHeight != renderTargetHeight) {
            if (renderTarget.id != 0) UnloadRenderTexture(renderTarget);
            renderTarget = LoadRenderTexture(scaledWidth, scaledHeight);
            SetTextureFilter(renderTarget.texture, TEXTURE_FILTER_POINT);
            renderTargetWidth = scaledWidth;
            renderTargetHeight = scaledHeight;
        }

        Vector2 rawMouse = GetMousePosition();
        float renderScale = RenderSettings::Get().GetRenderScale();
        Vector2 lowResMouse = {rawMouse.x * renderScale, rawMouse.y * renderScale};
        {
            PROFILE_SCOPE("Widget Tick (Screen Space)");
            WidgetRenderer::TickScreenSpaceWidgets(deltaTime, {0, 0, (float)scaledWidth, (float)scaledHeight}, lowResMouse, false, renderScale);
            WidgetRenderer::TickScreenSpaceWidgets(deltaTime, {0, 0, (float)screenWidth, (float)screenHeight}, rawMouse, true);
        }

        double perfRenderStart = GetTime();
        RenderPipeline::Render(camera, renderTarget, {20, 20, 20, 255});
        perfRenderAccum += GetTime() - perfRenderStart;

        double perfPresentStart = GetTime();
        BeginDrawing();
        ClearBackground(BLACK);
        {
            PROFILE_RENDER_SCOPE("Present Composite");
            Rectangle source = {0, 0, (float)renderTarget.texture.width, -(float)renderTarget.texture.height};
            Rectangle dest = {0, 0, (float)screenWidth, (float)screenHeight};
            DrawTexturePro(renderTarget.texture, source, dest, {0, 0}, 0.0f, WHITE);
            WidgetRenderer::DrawScreenSpaceWidgets({0, 0, (float)screenWidth, (float)screenHeight}, true);
        }
        ProfilerRuntime::DrawOverlay();
        ProfilerRuntime::PreEndDrawing();
        {
            PROFILE_WAIT_SCOPE("EndDrawing (swap, frame limiter, input)");
            EndDrawing();
        }
        perfPresentAccum += GetTime() - perfPresentStart;

        if (++perfSampleCount >= 120) {
            TraceLog(LOG_INFO, "PERF tick=%.3fms render=%.3fms present=%.3fms (avg over %d frames)",
                (perfTickAccum / perfSampleCount) * 1000.0,
                (perfRenderAccum / perfSampleCount) * 1000.0,
                (perfPresentAccum / perfSampleCount) * 1000.0,
                perfSampleCount);
            perfTickAccum = perfRenderAccum = perfPresentAccum = 0.0;
            perfSampleCount = 0;
        }
    }

    ProfilerRuntime::Shutdown();
    if (renderTarget.id != 0) UnloadRenderTexture(renderTarget);
    GameSession::EndSession();
    AssetCache::Get().Clear();
    AudioCore::Get().CloseDevice();
    ModuleManager::Get().ShutdownAll();
    CloseWindow();
    return 0;
}
