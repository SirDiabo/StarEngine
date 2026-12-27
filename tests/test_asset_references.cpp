#include <filesystem>
#include <fstream>
#include <sstream>

#include "Core/AssetReferences.h"
#include "TestHelper.h"

namespace fs = std::filesystem;

static void Put(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

static std::string Get(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

TEST(only_whole_references_are_replaced) {
    std::string text = "Class=Door.staractor\nA=Big Door.staractor\nB=Sub/Door.staractor\nC=spawn(\"Door.staractor\")\r\n";
    REQUIRE(AssetReferences::ReplacePath(text, "Door.staractor", "Gate.staractor", false));
    CHECK(text == "Class=Gate.staractor\nA=Big Door.staractor\nB=Sub/Door.staractor\nC=spawn(\"Gate.staractor\")\r\n");
}

TEST(a_folder_rename_moves_what_is_inside_it) {
    std::string text = "Mesh=Models/a.obj\nMesh=ModelsOld/a.obj\n";
    REQUIRE(AssetReferences::ReplacePath(text, "Models", "Meshes", true));
    CHECK(text == "Mesh=Meshes/a.obj\nMesh=ModelsOld/a.obj\n");
}

TEST(script_type_names_follow_but_variables_do_not) {
    std::string text = "L0=var hero: Hero\nL1=func f(a: int, b: Hero) -> Hero:\nL2=var Hero = 1\n";
    REQUIRE(AssetReferences::ReplaceScriptType(text, "Hero", "Knight"));
    CHECK(text == "L0=var hero: Knight\nL1=func f(a: int, b: Knight) -> Knight:\nL2=var Hero = 1\n");
}

TEST(placed_actor_names_follow_even_when_swapped) {
    std::string text = "get_level_actor(\"A\") event B.BeginOverlap( Pin.Actor=A\nPin.Component=AB\n";
    REQUIRE(AssetReferences::ReplaceActorNames(text, { { "A", "B" }, { "B", "A" } }));
    CHECK(text == "get_level_actor(\"B\") event A.BeginOverlap( Pin.Actor=B\nPin.Component=AB\n");
}

TEST(relocating_an_asset_rewrites_the_files_that_use_it) {
    const fs::path root = fs::temp_directory_path() / "star_asset_references";
    fs::remove_all(root);
    Put(root / "Hero.staractor", "[Actor]\nName=Hero\n");
    Put(root / "Maps/A.starmap", "Class=Hero.staractor\nL=L0=var h: Hero\n");
    Put(root / "notes.txt", "Class=Hero.staractor\n");
    CHECK(AssetReferences::FindUsers(root.string(), (root / "Hero.staractor").string()).size() == 1);

    fs::create_directories(root / "Game");
    fs::rename(root / "Hero.staractor", root / "Game/Knight.staractor");
    AssetReferences::Relocate(root.string(), (root / "Hero.staractor").string(), (root / "Game/Knight.staractor").string());
    CHECK(Get(root / "Maps/A.starmap") == "Class=Game/Knight.staractor\nL=L0=var h: Knight\n");
    CHECK(Get(root / "notes.txt") == "Class=Hero.staractor\n");
    fs::remove_all(root);
}

TEST_MAIN()
