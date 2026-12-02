#include "TestHelper.h"
#include "Runtime/StarMap.h"
#include "Runtime/ComponentRegistry.h"

namespace {

ComponentRegistrar registrar_MeshComponent({
    "MeshComponent",
    []() -> Component* { return nullptr; },
    {
        ComponentField::Asset("Mesh", "Mesh", ".starasset", [](Component&, const ComponentDecl&) {}),
        ComponentField::Bln("MeshCastsShadow", "Casts Shadow", true, [](Component&, const ComponentDecl&) {}),
    },
    {},
    {},
    { "Material" }
});

const char* kLegacyMeshActor =
    "[StarMap]\nVersion=1\nName=Test\n\n[Instances]\nCount=1\n\n"
    "[Instance0]\nName=Rock_1\nClass=StaticMeshActor\nGraph=\nMesh=Content/Rock.starasset\nCastsShadow=false\n"
    "MaterialCount=2\nMaterial0=Content/A.starmat\nMaterial1=Content/B.starmat\nHasComponent=false\nActorKind=MeshActor\n"
    "PosX=1\nPosY=2\nPosZ=3\nRotX=0\nRotY=90\nRotZ=0\nScaleX=2\nScaleY=2\nScaleZ=2\n\n";

}

TEST(legacy_static_mesh_actor_becomes_mesh_component_actor) {
    StarMap map;
    REQUIRE(map.LoadFromString(kLegacyMeshActor));
    REQUIRE(map.GetInstances().size() == 1);

    const ActorInstance& inst = map.GetInstances()[0];
    CHECK_EQ_STR(inst.name, "Rock_1");
    CHECK_EQ_STR(inst.className, "Actor");
    CHECK_EQ_STR(inst.actorKind, "MeshActor");
    CHECK(inst.classAssetPath.empty());
    REQUIRE(inst.hasComponent);
    CHECK_EQ_STR(inst.component.componentType, "MeshComponent");
    CHECK_EQ_STR(inst.component.Get("Mesh"), "Content/Rock.starasset");
    CHECK_EQ_STR(inst.component.Get("MeshCastsShadow"), "false");

    auto materials = inst.component.arrayFields.find("Material");
    REQUIRE(materials != inst.component.arrayFields.end());
    REQUIRE(materials->second.size() == 2);
    CHECK_EQ_STR(materials->second[0], "Content/A.starmat");
    CHECK_EQ_STR(materials->second[1], "Content/B.starmat");

    CHECK(inst.posX == 1.0f && inst.posY == 2.0f && inst.posZ == 3.0f);
    CHECK(inst.rotY == 90.0f);
    CHECK(inst.scaleX == 2.0f);
}

TEST(legacy_mesh_actor_without_mesh_still_migrates) {
    StarMap map;
    REQUIRE(map.LoadFromString(
        "[StarMap]\nName=T\n\n[Instance0]\nName=Empty\nClass=StaticMeshActor\nMesh=\nCastsShadow=true\nMaterialCount=0\nActorKind=MeshActor\n"));
    REQUIRE(map.GetInstances().size() == 1);
    const ActorInstance& inst = map.GetInstances()[0];
    CHECK_EQ_STR(inst.className, "Actor");
    REQUIRE(inst.hasComponent);
    CHECK_EQ_STR(inst.component.componentType, "MeshComponent");
    CHECK(inst.component.Get("Mesh").empty());
    CHECK(inst.component.fields.find("MeshCastsShadow") == inst.component.fields.end());
    CHECK(inst.component.arrayFields.empty());
}

TEST(class_and_other_inline_actors_are_not_migrated) {
    StarMap map;
    REQUIRE(map.LoadFromString(
        "[StarMap]\nName=T\n\n"
        "[Instance0]\nName=Player\nClass=Actor\nGraph=Content/Player.staractor\nMesh=\nHasComponent=false\n\n"
        "[Instance1]\nName=Lamp\nClass=Actor\nGraph=\nMesh=\nHasComponent=true\nActorKind=PointLightActor\nComponentType=LightComponent\nComp.LightType=Point\n"));
    REQUIRE(map.GetInstances().size() == 2);

    const ActorInstance& player = map.GetInstances()[0];
    CHECK_EQ_STR(player.className, "Actor");
    CHECK_EQ_STR(player.classAssetPath, "Content/Player.staractor");
    CHECK(!player.hasComponent);

    const ActorInstance& lamp = map.GetInstances()[1];
    REQUIRE(lamp.hasComponent);
    CHECK_EQ_STR(lamp.component.componentType, "LightComponent");
    CHECK_EQ_STR(lamp.component.Get("LightType"), "Point");
    CHECK_EQ_STR(lamp.actorKind, "PointLightActor");
}

TEST(migrated_map_saves_in_the_new_format_and_round_trips) {
    StarMap legacy;
    REQUIRE(legacy.LoadFromString(kLegacyMeshActor));
    std::string saved = legacy.SerializeToString();

    CHECK(saved.find("StaticMeshActor") == std::string::npos);
    CHECK(saved.find("MaterialCount") == std::string::npos);
    CHECK(saved.find("\nCastsShadow=") == std::string::npos);
    CHECK(saved.find("\nMesh=") == std::string::npos);
    CHECK(saved.find("ComponentType=MeshComponent") != std::string::npos);

    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);
    const ActorInstance& inst = reloaded.GetInstances()[0];
    CHECK_EQ_STR(inst.className, "Actor");
    REQUIRE(inst.hasComponent);
    CHECK_EQ_STR(inst.component.Get("Mesh"), "Content/Rock.starasset");
    CHECK_EQ_STR(inst.component.Get("MeshCastsShadow"), "false");
    REQUIRE(inst.component.arrayFields.count("Material") == 1);
    CHECK(inst.component.arrayFields.at("Material").size() == 2);
    CHECK(inst.rotY == 90.0f);
}

TEST(legacy_maps_get_stable_unique_instance_ids) {
    const char* text =
        "[StarMap]\nName=T\n\n"
        "[Instance0]\nName=Rock\nClass=Actor\n\n"
        "[Instance1]\nName=Rock\nClass=Actor\n\n"
        "[Instance2]\nName=Tree\nClass=Actor\n";
    StarMap first, second;
    REQUIRE(first.LoadFromString(text));
    REQUIRE(second.LoadFromString(text));
    REQUIRE(first.GetInstances().size() == 3);

    CHECK(!first.GetInstances()[0].id.empty());
    CHECK(first.GetInstances()[0].id != first.GetInstances()[1].id);
    CHECK(first.GetInstances()[0].id != first.GetInstances()[2].id);
    for (size_t i = 0; i < 3; i++) CHECK_EQ_STR(first.GetInstances()[i].id, second.GetInstances()[i].id);
}

TEST(instance_ids_are_saved_and_survive_a_rename) {
    StarMap map;
    REQUIRE(map.LoadFromString("[StarMap]\nName=T\n\n[Instance0]\nName=Rock\nClass=Actor\nId=fixed-id\n"));
    REQUIRE(map.GetInstances().size() == 1);
    CHECK_EQ_STR(map.GetInstances()[0].id, "fixed-id");

    std::string saved = map.SerializeToString();
    CHECK(saved.find("Id=fixed-id") != std::string::npos);
    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    CHECK_EQ_STR(reloaded.GetInstances()[0].id, "fixed-id");
}

TEST(duplicate_ids_in_a_file_are_made_unique) {
    StarMap map;
    REQUIRE(map.LoadFromString(
        "[StarMap]\nName=T\n\n[Instance0]\nName=A\nClass=Actor\nId=same\n\n[Instance1]\nName=B\nClass=Actor\nId=same\n"));
    REQUIRE(map.GetInstances().size() == 2);
    CHECK(map.GetInstances()[0].id != map.GetInstances()[1].id);
    CHECK_EQ_STR(map.GetInstances()[0].id, "same");
}

TEST(added_instances_get_fresh_unique_ids) {
    StarMap map;
    ActorInstance a;
    a.name = "Rock";
    ActorInstance b;
    b.name = "Rock";
    map.AddInstance(a);
    map.AddInstance(b);
    REQUIRE(map.GetInstances().size() == 2);
    CHECK(!map.GetInstances()[0].id.empty());
    CHECK(map.GetInstances()[0].id != map.GetInstances()[1].id);

    ActorInstance copy = map.GetInstances()[0];
    map.AddInstance(copy);
    CHECK(map.GetInstances()[2].id != map.GetInstances()[0].id);
}

TEST_MAIN()
