#include "TestHelper.h"
#include "Runtime/ActorOverrides.h"
#include "Runtime/StarMap.h"
#include "Runtime/ComponentRegistry.h"

namespace {

ComponentRegistrar registrar_CameraComponent({
    "CameraComponent",
    []() -> Component* { return nullptr; },
    {
        ComponentField::Flt("CameraFov", "FOV", 60.0f, [](Component&, const ComponentDecl&) {}),
    },
    {},
    {},
    {}
});

ComponentDecl MakeCamera() {
    ComponentDecl decl;
    decl.name = "Camera";
    decl.componentType = "CameraComponent";
    decl.fields["CameraFov"] = "60";
    decl.arrayFields["Material"] = { "A", "B" };
    return decl;
}

}

TEST(resolve_without_overrides_returns_the_class_values) {
    ActorInstance inst;
    ComponentDecl resolved = ActorOverrides::Resolve(MakeCamera(), inst);
    CHECK_EQ_STR(resolved.Get("CameraFov"), "60");
    CHECK(resolved.arrayFields.at("Material").size() == 2);
}

TEST(set_field_overrides_only_the_named_component) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "90", "60");
    CHECK(ActorOverrides::HasField(inst, "Camera", "CameraFov"));
    CHECK(!ActorOverrides::HasField(inst, "Other", "CameraFov"));

    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), inst).Get("CameraFov"), "90");

    ComponentDecl other = MakeCamera();
    other.name = "Other";
    CHECK_EQ_STR(ActorOverrides::Resolve(other, inst).Get("CameraFov"), "60");
}

TEST(setting_the_base_value_removes_the_override) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "90", "60");
    REQUIRE(inst.overrides.size() == 1);
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "60", "60");
    CHECK(!ActorOverrides::HasField(inst, "Camera", "CameraFov"));
    CHECK(inst.overrides.empty());
}

TEST(clear_field_keeps_other_overrides_and_prunes_empty_entries) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, "Camera", "CameraNear", "0.5", "0.1");
    ActorOverrides::ClearField(inst, "Camera", "CameraFov");
    REQUIRE(inst.overrides.size() == 1);
    CHECK(!ActorOverrides::HasField(inst, "Camera", "CameraFov"));
    CHECK(ActorOverrides::HasField(inst, "Camera", "CameraNear"));
    ActorOverrides::ClearField(inst, "Camera", "CameraNear");
    CHECK(inst.overrides.empty());
}

TEST(array_overrides_replace_the_whole_array) {
    ActorInstance inst;
    std::vector<std::string> base = { "A", "B" };
    ActorOverrides::SetArray(inst, "Camera", "Material", { "A", "C" }, base);
    CHECK(ActorOverrides::HasArray(inst, "Camera", "Material"));
    std::vector<std::string> resolved = ActorOverrides::Resolve(MakeCamera(), inst).arrayFields.at("Material");
    REQUIRE(resolved.size() == 2);
    CHECK_EQ_STR(resolved[1], "C");

    ActorOverrides::SetArray(inst, "Camera", "Material", base, base);
    CHECK(inst.overrides.empty());
}

TEST(clear_component_drops_all_its_overrides) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, "Light", "LightIntensity", "5", "1");
    ActorOverrides::ClearComponent(inst, "Camera");
    REQUIRE(inst.overrides.size() == 1);
    CHECK_EQ_STR(inst.overrides[0].componentName, "Light");
}

TEST(star_map_round_trips_overrides) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Player_1";
    inst.className = "Actor";
    inst.classAssetPath = "Content/Player.staractor";
    ActorOverrides::SetField(inst, "Camera", "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, "Camera", "CameraName", "has = equals", "x");
    ActorOverrides::SetArray(inst, "Body", "Material", { "Content/Red.starmat", "" }, { "Content/Grey.starmat", "" });
    ActorOverrides::SetField(inst, "Light", "LightIntensity", "4", "1");
    map.AddInstance(inst);

    std::string saved = map.SerializeToString();
    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);

    const ActorInstance& loaded = reloaded.GetInstances()[0];
    REQUIRE(loaded.overrides.size() == 3);
    CHECK(ActorOverrides::HasField(loaded, "Camera", "CameraFov"));
    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), loaded).Get("CameraFov"), "90");
    CHECK_EQ_STR(loaded.overrides[0].fields.at("CameraName"), "has = equals");
    CHECK(ActorOverrides::HasArray(loaded, "Body", "Material"));
    const std::vector<std::string>& materials = loaded.overrides[1].arrayFields.at("Material");
    REQUIRE(materials.size() == 2);
    CHECK_EQ_STR(materials[0], "Content/Red.starmat");
    CHECK(materials[1].empty());
    CHECK_EQ_STR(loaded.overrides[2].fields.at("LightIntensity"), "4");
}

TEST(star_map_without_overrides_writes_no_override_lines) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Plain";
    inst.classAssetPath = "Content/Thing.staractor";
    map.AddInstance(inst);
    CHECK(map.SerializeToString().find("Override") == std::string::npos);
}

TEST_MAIN()
