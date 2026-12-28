#include "Core/RotationMath.h"
#include "WidgetRenderer.h"
#include "Widget.h"
#include "WidgetInput.h"
#include "Runtime/Players.h"
#include <vector>
#include "Runtime/World.h"
#include "Runtime/Actor.h"
#include "Runtime/Components/WidgetComponent.h"
#include "Runtime/ProfilerLabels.h"
#include "Core/ProfilerRender.h"
#include "raymath.h"

namespace WidgetRenderer {

namespace {

struct Placement {
    Actor* actor = nullptr;
    WidgetComponent* component = nullptr;
    Widget* widget = nullptr;
    Actor* player = nullptr;
    Rectangle rect = {};
    bool first = true;
};

enum class Layer { Actor, Hud, Screen };

Rectangle CellRect(const Players::View& view, Rectangle target) {
    return { target.x + view.x * target.width, target.y + view.y * target.height, view.width * target.width, view.height * target.height };
}

std::vector<Placement> PlaceScreenWidgets(Rectangle targetRect, bool nativeResolutionOnly) {
    const bool playing = World::Get().IsPlaying();
    const std::vector<Players::View> views = playing ? Players::Views() : std::vector<Players::View>();
    std::vector<Placement> layers[3];

    for (const auto& actor : World::Get().GetActors()) {
        for (Component* component : actor->GetComponents()) {
            WidgetComponent* widgetComponent = dynamic_cast<WidgetComponent*>(component);
            if (!widgetComponent) continue;
            if (widgetComponent->renderSpace != WidgetRenderSpace::Screen) continue;
            if (widgetComponent->forceNativeResolution != nativeResolutionOnly) continue;
            Widget* widget = widgetComponent->GetWidget();
            if (!widget) continue;

            Placement placement;
            placement.actor = actor.get();
            placement.component = widgetComponent;
            placement.widget = widget;
            placement.rect = targetRect;

            const bool isPlayer = actor->GetPlayerInfo() != nullptr;
            if (!playing || (!isPlayer && !actor->GetEngineRole().empty())) {
                layers[(int)Layer::Screen].push_back(placement);
                continue;
            }
            for (const Players::View& view : views) {
                if (isPlayer ? view.player != actor.get() : view.viewTarget != actor.get()) continue;
                placement.player = view.player;
                placement.rect = CellRect(view, targetRect);
                layers[(int)(isPlayer ? Layer::Hud : Layer::Actor)].push_back(placement);
                placement.first = false;
            }
        }
    }

    std::vector<Placement> placements;
    for (const std::vector<Placement>& layer : layers) placements.insert(placements.end(), layer.begin(), layer.end());
    return placements;
}

}

void DrawScreenSpaceWidgets(Rectangle targetRect, bool nativeResolutionOnly, float bufferScale) {
    for (const Placement& p : PlaceScreenWidgets(targetRect, nativeResolutionOnly)) {
        PROFILE_SCOPE_DYN("Draw: " + ProfilerLabels::ForActor(*p.actor) + " / " + ProfilerLabels::ForComponent(*p.component));
        p.widget->Draw(p.rect, bufferScale);
    }
}

void TickScreenSpaceWidgets(float deltaTime, Rectangle targetRect, Vector2 localMousePos, bool nativeResolutionOnly, float bufferScale) {
    for (const Placement& p : PlaceScreenWidgets(targetRect, nativeResolutionOnly)) {
        if (!p.first) continue;
        PROFILE_SCOPE_DYN("Tick: " + ProfilerLabels::ForActor(*p.actor) + " / " + ProfilerLabels::ForComponent(*p.component));
        p.widget->Tick(deltaTime, p.rect, bufferScale);
        const Vector2 mouse = Players::UsesMouse(p.player) ? localMousePos : Vector2{ -100000.0f, -100000.0f };
        WidgetInput::ProcessInput(p.widget, Players::WidgetDevice(p.player, p.component->inputDevice), deltaTime, mouse, bufferScale);
    }
}

static constexpr float kWorldPlaneBaseRotationDeg = 90.0f;

static Model& GetWidgetPlaneModel() {
    static Model planeModel = LoadModelFromMesh(GenMeshPlane(1.0f, 1.0f, 1, 1));
    return planeModel;
}

static const int kWorldTextureSize = 512;

void PrepareWorldSpaceWidgets() {
    for (const auto& actor : World::Get().GetActors()) {
        for (Component* component : actor->GetComponents()) {
            WidgetComponent* widgetComponent = dynamic_cast<WidgetComponent*>(component);
            if (!widgetComponent) continue;
            if (widgetComponent->renderSpace != WidgetRenderSpace::World &&
                widgetComponent->renderSpace != WidgetRenderSpace::Billboard) continue;

            Widget* widget = widgetComponent->GetWidget();
            if (!widget) continue;

            RenderTexture2D& rt = widgetComponent->GetOrCreateWorldTexture(kWorldTextureSize, kWorldTextureSize);

            PROFILE_RENDER_SCOPE_DYN("Render To Texture: " + ProfilerLabels::ForActor(*actor) + " / " + ProfilerLabels::ForComponent(*widgetComponent));
            BeginTextureMode(rt);
            ClearBackground(BLANK);
            widget->Tick(GetFrameTime(), {0, 0, (float)kWorldTextureSize, (float)kWorldTextureSize}, 1.0f);
            widget->Draw({0, 0, (float)kWorldTextureSize, (float)kWorldTextureSize}, 1.0f);
            EndTextureMode();
        }
    }
}

void DrawWorldSpaceWidgets(Camera3D camera) {
    for (const auto& actor : World::Get().GetActors()) {
        for (Component* component : actor->GetComponents()) {
            WidgetComponent* widgetComponent = dynamic_cast<WidgetComponent*>(component);
            if (!widgetComponent) continue;
            if (widgetComponent->renderSpace != WidgetRenderSpace::World &&
                widgetComponent->renderSpace != WidgetRenderSpace::Billboard) continue;

            Widget* widget = widgetComponent->GetWidget();
            if (!widget) continue;

            RenderTexture2D& rt = widgetComponent->GetOrCreateWorldTexture(kWorldTextureSize, kWorldTextureSize);

            Vector3 pos, rot, scl;
            actor->GetComponentWorldTransform(component, pos, rot, scl);

            Rectangle source = { 0, 0, (float)kWorldTextureSize, -(float)kWorldTextureSize };
            Vector2 size = { scl.x, scl.y };

            if (widgetComponent->renderSpace == WidgetRenderSpace::Billboard) {
                DrawBillboardRec(camera, rt.texture, source, pos, size, WHITE);
            } else {
                Model& plane = GetWidgetPlaneModel();
                plane.materials[0].maps[MATERIAL_MAP_ALBEDO].texture = rt.texture;

                Matrix baseRotation = MatrixRotateX(DEG2RAD * kWorldPlaneBaseRotationDeg);
                Matrix scaleMatrix = MatrixScale(scl.x, scl.y, 1.0f);
                Matrix rotationMatrix = ComposeRotationDegrees(rot);

                Matrix savedTransform = plane.transform;
                plane.transform = MatrixMultiply(MatrixMultiply(scaleMatrix, baseRotation), rotationMatrix);
                DrawModel(plane, pos, 1.0f, WHITE);
                plane.transform = savedTransform;
            }
        }
    }
}

}
