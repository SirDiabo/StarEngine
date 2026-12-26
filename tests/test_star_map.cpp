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
    REQUIRE(inst.components.size() == 1);
    const ComponentDecl& meshComp = inst.components[0];
    CHECK_EQ_STR(meshComp.componentType, "MeshComponent");
    CHECK_EQ_STR(meshComp.name, "MeshComponent");
    CHECK(!meshComp.id.empty());
    CHECK_EQ_STR(meshComp.Get("Mesh"), "Content/Rock.starasset");
    CHECK_EQ_STR(meshComp.Get("MeshCastsShadow"), "false");

    auto materials = meshComp.arrayFields.find("Material");
    REQUIRE(materials != meshComp.arrayFields.end());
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
    REQUIRE(inst.components.size() == 1);
    const ComponentDecl& meshComp = inst.components[0];
    CHECK_EQ_STR(meshComp.componentType, "MeshComponent");
    CHECK(meshComp.Get("Mesh").empty());
    CHECK(meshComp.fields.find("MeshCastsShadow") == meshComp.fields.end());
    CHECK(meshComp.arrayFields.empty());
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
    CHECK(player.components.empty());

    const ActorInstance& lamp = map.GetInstances()[1];
    REQUIRE(lamp.components.size() == 1);
    CHECK_EQ_STR(lamp.components[0].componentType, "LightComponent");
    CHECK_EQ_STR(lamp.components[0].name, "LightComponent");
    CHECK_EQ_STR(lamp.components[0].Get("LightType"), "Point");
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
    CHECK(saved.find("Inline0.Type=MeshComponent") != std::string::npos);
    CHECK(saved.find("HasComponent") == std::string::npos);

    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);
    const ActorInstance& inst = reloaded.GetInstances()[0];
    CHECK_EQ_STR(inst.className, "Actor");
    REQUIRE(inst.components.size() == 1);
    CHECK_EQ_STR(inst.components[0].Get("Mesh"), "Content/Rock.starasset");
    CHECK_EQ_STR(inst.components[0].Get("MeshCastsShadow"), "false");
    REQUIRE(inst.components[0].arrayFields.count("Material") == 1);
    CHECK(inst.components[0].arrayFields.at("Material").size() == 2);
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

TEST(inline_components_round_trip_with_ids_parents_and_transforms) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Rig";
    inst.className = "Actor";
    inst.actorKind = "Actor";

    ComponentDecl root;
    root.componentType = "SceneComponent";
    root.name = "Root";
    root.id = "id-root";
    ComponentDecl mesh;
    mesh.componentType = "MeshComponent";
    mesh.name = "Body";
    mesh.id = "id-body";
    mesh.parentId = "id-root";
    mesh.posX = 1.5f; mesh.posY = -2.0f; mesh.posZ = 300.25f;
    mesh.rotY = 90.0f;
    mesh.scaleX = 2.0f; mesh.scaleY = 2.0f; mesh.scaleZ = 2.0f;
    mesh.fields["Mesh"] = "Content/Rock.starasset";
    mesh.arrayFields["Material"] = { "Content/A.starmat", "Content/B.starmat" };
    inst.components = { root, mesh };
    map.AddInstance(inst);

    std::string saved = map.SerializeToString();
    CHECK(saved.find("InlineCount=2") != std::string::npos);
    CHECK(saved.find("Inline0.Pos=") == std::string::npos);
    CHECK(saved.find("Inline1.Pos=") != std::string::npos);

    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);
    const ActorInstance& loaded = reloaded.GetInstances()[0];
    REQUIRE(loaded.components.size() == 2);

    CHECK_EQ_STR(loaded.components[0].id, "id-root");
    CHECK(loaded.components[0].parentId.empty());
    CHECK(loaded.components[0].posX == 0.0f && loaded.components[0].scaleX == 1.0f);

    const ComponentDecl& body = loaded.components[1];
    CHECK_EQ_STR(body.name, "Body");
    CHECK_EQ_STR(body.id, "id-body");
    CHECK_EQ_STR(body.parentId, "id-root");
    CHECK(body.posX == 1.5f && body.posY == -2.0f && body.posZ == 300.25f);
    CHECK(body.rotY == 90.0f);
    CHECK(body.scaleX == 2.0f && body.scaleZ == 2.0f);
    CHECK_EQ_STR(body.Get("Mesh"), "Content/Rock.starasset");
    REQUIRE(body.arrayFields.count("Material") == 1);
    CHECK(body.arrayFields.at("Material").size() == 2);
}

TEST(an_empty_actor_has_no_components_and_round_trips) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Actor_1";
    inst.className = "Actor";
    inst.actorKind = "Actor";
    inst.posX = 5.0f;
    map.AddInstance(inst);

    std::string saved = map.SerializeToString();
    CHECK(saved.find("InlineCount") == std::string::npos);

    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(saved));
    REQUIRE(reloaded.GetInstances().size() == 1);
    CHECK(reloaded.GetInstances()[0].components.empty());
    CHECK_EQ_STR(reloaded.GetInstances()[0].actorKind, "Actor");
    CHECK(reloaded.GetInstances()[0].posX == 5.0f);
}

TEST(legacy_single_component_actors_get_stable_component_ids) {
    const char* text =
        "[StarMap]\nName=T\n\n[Instance0]\nName=Lamp\nClass=Actor\nGraph=\nHasComponent=true\nActorKind=SunLightActor\n"
        "ComponentType=LightComponent\nComp.LightType=Sun\n";
    StarMap first, second;
    REQUIRE(first.LoadFromString(text));
    REQUIRE(second.LoadFromString(text));
    REQUIRE(first.GetInstances()[0].components.size() == 1);
    CHECK_EQ_STR(first.GetInstances()[0].components[0].Get("LightType"), "Sun");
    CHECK(!first.GetInstances()[0].components[0].id.empty());
    CHECK_EQ_STR(first.GetInstances()[0].components[0].id, second.GetInstances()[0].components[0].id);
}

TEST(map_actor_and_mode_actor_round_trip_through_text) {
    StarMap map;
    map.mapName = "Arena";
    map.modeActor = "Game/Mode.staractor";
    map.mapActor = "[Actor]\nName=Arena\n\n[Instance9]\nName=a=b\n";
    StarMap loaded;
    REQUIRE(loaded.LoadFromString(map.SerializeToString()));
    CHECK(loaded.modeActor == map.modeActor);
    CHECK(loaded.mapActor == map.mapActor);
    CHECK(loaded.GetInstances().empty());
}

TEST_MAIN()
