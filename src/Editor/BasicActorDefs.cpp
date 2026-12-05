#include "BasicActorDefs.h"
#include "Runtime/QuickActors.h"

const std::vector<BasicActorDef>& GetBasicActorDefs() {
    static const std::vector<BasicActorDef> table = [] {
        struct Look {
            const char* kindName;
            const char* label;
            Color color;
            const char* icon;
        };
        static const Look looks[] = {
            { "Actor", "Actor", {190, 190, 200, 255}, "icon_actor.png" },
            { "MeshActor", "Mesh", {90, 150, 210, 255}, "icon_actor_mesh.png" },
            { "PointLightActor", "Point Light", {240, 210, 120, 255}, "icon_actor_light_point.png" },
            { "SunLightActor", "Sun Light", {250, 190, 90, 255}, "icon_actor_light_sun.png" },
            { "SpotLightActor", "Spot Light", {230, 170, 255, 255}, "icon_actor_light_spot.png" },
            { "RectLightActor", "Rect Light", {150, 210, 255, 255}, "icon_actor_light_rect.png" },
            { "GlobalLightActor", "Global Light", {200, 200, 220, 255}, "icon_actor_light_global.png" },
            { "CameraActor", "Camera", {120, 200, 140, 255}, "icon_actor_camera.png" },
            { "AudioActor", "Audio", {220, 130, 130, 255}, "icon_actor_audio.png" },
            { "TriggerBoxActor", "Trigger", {90, 200, 255, 255}, "icon_actor_trigger.png" },
        };

        std::vector<BasicActorDef> defs;
        for (const Look& look : looks) {
            BasicActorDef def;
            def.label = look.label;
            def.accentColor = look.color;
            def.iconFile = look.icon;
            def.kindName = look.kindName;
            def.components = QuickActors::MakeComponents(look.kindName);
            defs.push_back(def);
        }
        return defs;
    }();
    return table;
}
