#include "TestHelper.h"
#include "Runtime/ActorOverrides.h"
#include "Runtime/StarMap.h"
#include "Runtime/ComponentRegistry.h"
#include <cmath>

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
    decl.id = "cam-id";
    decl.componentType = "CameraComponent";
    decl.fields["CameraFov"] = "60";
    decl.arrayFields["Material"] = { "A", "B" };
    return decl;
}

}

ComponentDecl MakeOther() {
    ComponentDecl decl = MakeCamera();
    decl.name = "Other";
    decl.id = "other-id";
    return decl;
}

ComponentDecl MakeLight() {
    ComponentDecl decl;
    decl.name = "Light";
    decl.id = "light-id";
    decl.componentType = "LightComponent";
    return decl;
}

ComponentDecl MakeBody() {
    ComponentDecl decl;
    decl.name = "Body";
    decl.id = "body-id";
    decl.componentType = "MeshComponent";
    return decl;
}

TEST(resolve_without_overrides_returns_the_class_values) {
    ActorInstance inst;
    ComponentDecl resolved = ActorOverrides::Resolve(MakeCamera(), inst);
    CHECK_EQ_STR(resolved.Get("CameraFov"), "60");
    CHECK(resolved.arrayFields.at("Material").size() == 2);
}

TEST(set_field_overrides_only_the_matching_component) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");
    CHECK(ActorOverrides::HasField(inst, MakeCamera(), "CameraFov"));
    CHECK(!ActorOverrides::HasField(inst, MakeOther(), "CameraFov"));

    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), inst).Get("CameraFov"), "90");
    CHECK_EQ_STR(ActorOverrides::Resolve(MakeOther(), inst).Get("CameraFov"), "60");
}

TEST(overrides_survive_a_component_rename) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");

    ComponentDecl renamed = MakeCamera();
    renamed.name = "Eyes";
    CHECK(ActorOverrides::HasField(inst, renamed, "CameraFov"));
    CHECK_EQ_STR(ActorOverrides::Resolve(renamed, inst).Get("CameraFov"), "90");
}

TEST(a_component_with_a_reused_name_does_not_inherit_overrides) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");

    ComponentDecl impostor = MakeCamera();
    impostor.id = "different-id";
    CHECK(!ActorOverrides::HasField(inst, impostor, "CameraFov"));
    CHECK_EQ_STR(ActorOverrides::Resolve(impostor, inst).Get("CameraFov"), "60");
}

TEST(legacy_overrides_without_an_id_match_by_name_and_get_upgraded) {
    ActorInstance inst;
    ComponentOverride legacy;
    legacy.componentName = "Camera";
    legacy.fields["CameraFov"] = "75";
    inst.overrides.push_back(legacy);

    CHECK(ActorOverrides::HasField(inst, MakeCamera(), "CameraFov"));
    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), inst).Get("CameraFov"), "75");
    CHECK(!ActorOverrides::HasField(inst, MakeOther(), "CameraFov"));

    ActorOverrides::SetField(inst, MakeCamera(), "CameraNear", "0.5", "0.1");
    REQUIRE(inst.overrides.size() == 1);
    CHECK_EQ_STR(inst.overrides[0].componentId, "cam-id");

    ComponentDecl renamed = MakeCamera();
    renamed.name = "Eyes";
    CHECK(ActorOverrides::HasField(inst, renamed, "CameraFov"));
}

TEST(setting_the_base_value_removes_the_override) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");
    REQUIRE(inst.overrides.size() == 1);
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "60", "60");
    CHECK(!ActorOverrides::HasField(inst, MakeCamera(), "CameraFov"));
    CHECK(inst.overrides.empty());
}

TEST(clear_field_keeps_other_overrides_and_prunes_empty_entries) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, MakeCamera(), "CameraNear", "0.5", "0.1");
    ActorOverrides::ClearField(inst, MakeCamera(), "CameraFov");
    REQUIRE(inst.overrides.size() == 1);
    CHECK(!ActorOverrides::HasField(inst, MakeCamera(), "CameraFov"));
    CHECK(ActorOverrides::HasField(inst, MakeCamera(), "CameraNear"));
    ActorOverrides::ClearField(inst, MakeCamera(), "CameraNear");
    CHECK(inst.overrides.empty());
}

TEST(array_overrides_replace_the_whole_array) {
    ActorInstance inst;
    std::vector<std::string> base = { "A", "B" };
    ActorOverrides::SetArray(inst, MakeCamera(), "Material", { "A", "C" }, base);
    CHECK(ActorOverrides::HasArray(inst, MakeCamera(), "Material"));
    std::vector<std::string> resolved = ActorOverrides::Resolve(MakeCamera(), inst).arrayFields.at("Material");
    REQUIRE(resolved.size() == 2);
    CHECK_EQ_STR(resolved[1], "C");

    ActorOverrides::SetArray(inst, MakeCamera(), "Material", base, base);
    CHECK(inst.overrides.empty());
}

TEST(clear_component_drops_all_its_overrides) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, MakeLight(), "LightIntensity", "5", "1");
    CHECK(ActorOverrides::HasAny(inst, MakeCamera()));
    ActorOverrides::ClearComponent(inst, MakeCamera());
    CHECK(!ActorOverrides::HasAny(inst, MakeCamera()));
    REQUIRE(inst.overrides.size() == 1);
    CHECK_EQ_STR(inst.overrides[0].componentId, "light-id");
}

TEST(transform_overrides_resolve_into_the_component_transform) {
    ComponentDecl camera = MakeCamera();
    camera.posX = 1; camera.posY = 2; camera.posZ = 3;

    ActorInstance inst;
    ActorOverrides::SetTransform(inst, camera, ActorOverrides::kPositionKey, 10, 20, 30);
    ActorOverrides::SetTransform(inst, camera, ActorOverrides::kRotationKey, 0, 90, 0);
    ActorOverrides::SetTransform(inst, camera, ActorOverrides::kScaleKey, 2, 2, 2);
    CHECK(ActorOverrides::HasTransform(inst, camera, ActorOverrides::kPositionKey));

    ComponentDecl resolved = ActorOverrides::Resolve(camera, inst);
    CHECK(resolved.posX == 10.0f && resolved.posY == 20.0f && resolved.posZ == 30.0f);
    CHECK(resolved.rotY == 90.0f && resolved.rotX == 0.0f);
    CHECK(resolved.scaleX == 2.0f && resolved.scaleZ == 2.0f);
    CHECK(resolved.Get("@Position").empty());
}

TEST(transform_override_equal_to_the_base_is_removed) {
    ComponentDecl camera = MakeCamera();
    camera.posX = 1; camera.posY = 2; camera.posZ = 3;

    ActorInstance inst;
    ActorOverrides::SetTransform(inst, camera, ActorOverrides::kPositionKey, 9, 9, 9);
    REQUIRE(inst.overrides.size() == 1);
    ActorOverrides::SetTransform(inst, camera, ActorOverrides::kPositionKey, 1, 2, 3);
    CHECK(!ActorOverrides::HasTransform(inst, camera, ActorOverrides::kPositionKey));
    CHECK(inst.overrides.empty());
}

TEST(transform_override_keeps_fractions_and_negatives) {
    ActorInstance inst;
    ActorOverrides::SetTransform(inst, MakeCamera(), ActorOverrides::kPositionKey, -1.25f, 0.5f, 1234.5678f);
    ComponentDecl resolved = ActorOverrides::Resolve(MakeCamera(), inst);
    CHECK(resolved.posX == -1.25f);
    CHECK(resolved.posY == 0.5f);
    CHECK(std::fabs(resolved.posZ - 1234.5678f) < 0.001f);
}

TEST(resolve_all_applies_overrides_per_component_in_order) {
    ActorInstance inst;
    ActorOverrides::SetField(inst, MakeOther(), "CameraFov", "100", "60");
    std::vector<ComponentDecl> comps = { MakeCamera(), MakeOther() };
    std::vector<ComponentDecl> resolved = ActorOverrides::ResolveAll(comps, inst);
    REQUIRE(resolved.size() == 2);
    CHECK_EQ_STR(resolved[0].Get("CameraFov"), "60");
    CHECK_EQ_STR(resolved[1].Get("CameraFov"), "100");
}

TEST(star_map_round_trips_overrides_with_ids) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Player_1";
    inst.className = "Actor";
    inst.classAssetPath = "Content/Player.staractor";
    ActorOverrides::SetField(inst, MakeCamera(), "CameraFov", "90", "60");
    ActorOverrides::SetField(inst, MakeCamera(), "CameraName", "has = equals", "x");
    ActorOverrides::SetArray(inst, MakeBody(), "Material", { "Content/Red.starmat", "" }, { "Content/Grey.starmat", "" });
    ActorOverrides::SetField(inst, MakeLight(), "LightIntensity", "4", "1");
    ActorOverrides::SetTransform(inst, MakeBody(), ActorOverrides::kPositionKey, 0, 5, 0);
    map.AddInstance(inst);

    std::string saved = map.SerializeToString();
    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);

    const ActorInstance& loaded = reloaded.GetInstances()[0];
    REQUIRE(loaded.overrides.size() == 3);
    CHECK_EQ_STR(loaded.overrides[0].componentId, "cam-id");
    CHECK_EQ_STR(loaded.overrides[0].componentName, "Camera");
    CHECK(ActorOverrides::HasField(loaded, MakeCamera(), "CameraFov"));
    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), loaded).Get("CameraFov"), "90");
    CHECK_EQ_STR(loaded.overrides[0].fields.at("CameraName"), "has = equals");
    CHECK(ActorOverrides::HasArray(loaded, MakeBody(), "Material"));
    const std::vector<std::string>& materials = loaded.overrides[1].arrayFields.at("Material");
    REQUIRE(materials.size() == 2);
    CHECK_EQ_STR(materials[0], "Content/Red.starmat");
    CHECK(materials[1].empty());
    CHECK(ActorOverrides::HasTransform(loaded, MakeBody(), ActorOverrides::kPositionKey));
    CHECK(ActorOverrides::Resolve(MakeBody(), loaded).posY == 5.0f);
    CHECK_EQ_STR(loaded.overrides[2].fields.at("LightIntensity"), "4");
}

TEST(star_map_loads_old_overrides_that_only_have_a_component_name) {
    StarMap map;
    REQUIRE(map.LoadFromString(
        "[StarMap]\nName=T\n\n"
        "[Instance0]\nName=Player\nClass=Actor\nGraph=Content/Player.staractor\n"
        "OverrideCount=1\nOverride0.Component=Camera\nOverride0.FieldCount=1\n"
        "Override0.Field0.Key=CameraFov\nOverride0.Field0.Value=82\nOverride0.ArrayCount=0\n"));
    REQUIRE(map.GetInstances().size() == 1);
    const ActorInstance& inst = map.GetInstances()[0];
    REQUIRE(inst.overrides.size() == 1);
    CHECK(inst.overrides[0].componentId.empty());
    CHECK_EQ_STR(ActorOverrides::Resolve(MakeCamera(), inst).Get("CameraFov"), "82");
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
