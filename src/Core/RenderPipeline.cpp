#include "RenderPipeline.h"
#include "ColorPass.h"
#include "PostProcessPass.h"
#include "ShadingTechniqueRegistry.h"
#include "RenderSettings.h"
#include "ShadingModel.h"
#include "Widgets/WidgetRenderer.h"
#include "Runtime/DebugDraw.h"
#include "GameSession.h"
#include "Runtime/Players.h"
#include "Runtime/World.h"
#include <algorithm>
#include <vector>
#include "ProfilerRender.h"

namespace RenderPipeline {

void RunShadingPrePass(Camera3D camera, Vector2 targetSize) {
    const ShadingTechnique* activeTechnique = ShadingTechniqueRegistry::Get().FindAvailable(RenderSettings::Get().GetShadingType());
    ShadingModel::ResetShadowSource();
    if (activeTechnique && activeTechnique->renderPrePass) {
        PROFILE_RENDER_SCOPE("Shading Pre-Pass");
        activeTechnique->renderPrePass(camera, targetSize);
    }
}

namespace {

struct SplitCell {
    RenderTexture2D texture = {};
    Camera3D camera = {};
    bool hasCamera = false;
};

SplitCell cells[Players::MaxLocal];

void RenderView(const Camera3D& camera, RenderTexture2D target, Color clearColor) {
    const ShadingTechnique* activeTechnique = ShadingTechniqueRegistry::Get().FindAvailable(RenderSettings::Get().GetShadingType());

    DebugDraw::viewportHeight = (float)target.texture.height;

    RunShadingPrePass(camera, {(float)target.texture.width, (float)target.texture.height});

    BeginTextureMode(target);
    ClearBackground(clearColor);

    BeginMode3D(camera);
    {
        PROFILE_RENDER_SCOPE("Color Pass");
        ColorPass::Run(camera);
    }
    if (activeTechnique && activeTechnique->renderInWorld) {
        PROFILE_RENDER_SCOPE("Shading In-World");
        activeTechnique->renderInWorld(camera, target);
    }
    EndMode3D();

    if (activeTechnique && activeTechnique->renderOverlay) {
        PROFILE_RENDER_SCOPE("Shading Overlay");
        activeTechnique->renderOverlay(target);
    }
    if (PostProcessPass::Enabled()) {
        PROFILE_RENDER_SCOPE("Post Process");
        PostProcessPass::Run(target);
    }

    EndTextureMode();
}

void RenderSplit(const Camera3D& camera, RenderTexture2D target, Color clearColor, const std::vector<Players::View>& views) {
    for (size_t i = 0; i < views.size() && i < Players::MaxLocal; i++) {
        SplitCell& cell = cells[i];
        const int width = std::max(1, (int)(target.texture.width * views[i].width));
        const int height = std::max(1, (int)(target.texture.height * views[i].height));
        if (cell.texture.texture.width != width || cell.texture.texture.height != height) {
            if (cell.texture.id != 0) UnloadRenderTexture(cell.texture);
            cell.texture = LoadRenderTexture(width, height);
            SetTextureFilter(cell.texture.texture, TEXTURE_FILTER_POINT);
        }
        if (!views[i].viewTarget) {
            BeginTextureMode(cell.texture);
            ClearBackground(BLACK);
            EndTextureMode();
            continue;
        }
        if (i == 0) {
            cell.camera = camera;
        } else {
            if (!cell.hasCamera) cell.camera = camera;
            GameSession::ApplyCamera(*views[i].viewTarget, cell.camera);
        }
        cell.hasCamera = true;
        World::Get().SetRenderViewer(views[i].viewTarget);
        RenderView(cell.camera, cell.texture, clearColor);
        World::Get().SetRenderViewer(nullptr);
    }

    BeginTextureMode(target);
    ClearBackground(BLACK);
    for (size_t i = 0; i < views.size() && i < Players::MaxLocal; i++) {
        const Texture2D& texture = cells[i].texture.texture;
        const Rectangle source = { 0.0f, 0.0f, (float)texture.width, -(float)texture.height };
        const Rectangle dest = { views[i].x * target.texture.width, views[i].y * target.texture.height, (float)texture.width, (float)texture.height };
        DrawTexturePro(texture, source, dest, { 0.0f, 0.0f }, 0.0f, WHITE);
    }
    EndTextureMode();
}

}

void Render(Camera3D camera, RenderTexture2D target, Color clearColor) {
    PROFILE_RENDER_SCOPE("Render Pipeline");

    {
        PROFILE_RENDER_SCOPE("Prepare World-Space Widgets");
        WidgetRenderer::PrepareWorldSpaceWidgets();
    }

    std::vector<Players::View> views;
    if (World::Get().IsPlaying()) views = Players::Views();
    if (views.size() > 1) RenderSplit(camera, target, clearColor, views);
    else RenderView(camera, target, clearColor);

    BeginTextureMode(target);
    {
        PROFILE_RENDER_SCOPE("Screen-Space Widgets");
        WidgetRenderer::DrawScreenSpaceWidgets({0, 0, (float)target.texture.width, (float)target.texture.height}, false, RenderSettings::Get().GetRenderScale());
    }

    EndTextureMode();
}

}
