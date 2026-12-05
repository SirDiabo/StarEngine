#include "QuickActors.h"
#include "ComponentIds.h"

namespace QuickActors {

namespace {

ComponentDecl MakeComponent(const std::string& kindName, const char* type) {
    ComponentDecl decl;
    decl.componentType = type;
    decl.name = type;
    decl.id = ComponentIds::LegacyFromName(kindName + ":" + type, 0);
    return decl;
}

Kind MakeKind(const char* kindName, const char* componentType, const char* lightType = nullptr, bool trigger = false) {
    Kind kind;
    kind.kindName = kindName;
    if (!componentType) return kind;
    ComponentDecl comp = MakeComponent(kind.kindName, componentType);
    if (lightType) comp.fields["LightType"] = lightType;
    if (trigger) comp.fields["IsTrigger"] = "true";
    kind.components.push_back(comp);
    return kind;
}

}

const std::vector<Kind>& All() {
    static const std::vector<Kind> kinds = {
        MakeKind("Actor", nullptr),
        MakeKind("MeshActor", "MeshComponent"),
        MakeKind("PointLightActor", "LightComponent", "Point"),
        MakeKind("SunLightActor", "LightComponent", "Sun"),
        MakeKind("SpotLightActor", "LightComponent", "Spot"),
        MakeKind("RectLightActor", "LightComponent", "Rectangle"),
        MakeKind("GlobalLightActor", "LightComponent", "Global"),
        MakeKind("CameraActor", "CameraComponent"),
        MakeKind("AudioActor", "AudioComponent"),
        MakeKind("TriggerBoxActor", "CollisionComponent", nullptr, true),
    };
    return kinds;
}

const Kind* Find(const std::string& kindName) {
    for (const Kind& kind : All()) {
        if (kind.kindName == kindName) return &kind;
    }
    return nullptr;
}

bool IsKind(const std::string& kindName) {
    return Find(kindName) != nullptr;
}

std::vector<ComponentDecl> MakeComponents(const std::string& kindName) {
    const Kind* kind = Find(kindName);
    return kind ? kind->components : std::vector<ComponentDecl>();
}

}
