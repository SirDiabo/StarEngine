#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/SourceVendoring.h"
#include <algorithm>
#include <cctype>

using test::TempDir;
using test::WriteText;
namespace fs = std::filesystem;

namespace {

bool Contains(const std::vector<fs::path>& paths, const fs::path& wanted) {
    for (const fs::path& p : paths) {
        if (p.lexically_normal() == wanted.lexically_normal()) return true;
    }
    return false;
}

std::string PathKey(std::string path) {
#ifdef _WIN32
    for (char& c : path) c = (char)std::tolower((unsigned char)c);
#endif
    return path;
}

void WriteAsset(const fs::path& file, const std::string& vendored) {
    WriteText(file, "[StarAsset]\nType=Texture\nSource=C:/x/y.png\nVendoredSource=" + vendored + "\nPosX=0\n");
}

}

TEST(group_names_are_unique_and_sanitized) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, "Kart"), "Kart");
    fs::create_directories(dir.Path("Content/_Source/Kart"));
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, "Kart"), "Kart_1");
    fs::create_directories(dir.Path("Content/_Source/Kart_1"));
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, "Kart"), "Kart_2");
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, "a/b\\c:d"), "a_b_c_d");
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, ".."), "Import");
    CHECK_EQ_STR(SourceVendoring::NewGroupName(root, ""), "Import");
}

TEST(group_is_read_from_vendored_paths) {
    CHECK_EQ_STR(SourceVendoring::GroupOf("_Source/Kart/Kart.glb"), "Kart");
    CHECK_EQ_STR(SourceVendoring::GroupOf("_Source/Kart"), "");
    CHECK_EQ_STR(SourceVendoring::GroupOf("Other/Kart/Kart.glb"), "");
    CHECK_EQ_STR(SourceVendoring::GroupOf(""), "");
}

TEST(files_of_one_import_share_a_folder) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("src/Kart.glb"), "model");
    WriteText(dir.Path("src/T_Kart.png"), "texture");

    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("src/Kart.glb"), "Kart"), "_Source/Kart/Kart.glb");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("src/T_Kart.png"), "Kart"), "_Source/Kart/T_Kart.png");
    CHECK(fs::exists(dir.Path("Content/_Source/Kart/Kart.glb")));
    CHECK(fs::exists(dir.Path("Content/_Source/Kart/T_Kart.png")));
}

TEST(vendoring_the_same_file_again_does_not_duplicate_it) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("src/Kart.glb"), "model");
    const std::string first = SourceVendoring::Vendor(root, dir.Str("src/Kart.glb"), "Kart");
    const std::string second = SourceVendoring::Vendor(root, dir.Str("src/Kart.glb"), "Kart");
    CHECK_EQ_STR(first, second);
    size_t files = 0;
    for (const auto& entry : fs::directory_iterator(dir.Path("Content/_Source/Kart"))) { (void)entry; files++; }
    CHECK(files == 1);
}

TEST(different_content_with_the_same_name_gets_its_own_file) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("a/tex.png"), "first");
    WriteText(dir.Path("b/tex.png"), "second");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("a/tex.png"), "G"), "_Source/G/tex.png");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("b/tex.png"), "G"), "_Source/G/tex_1.png");
    CHECK(test::ReadFile(dir.Path("Content/_Source/G/tex.png")) == std::vector<uint8_t>({ 'f', 'i', 'r', 's', 't' }));
    CHECK(test::ReadFile(dir.Path("Content/_Source/G/tex_1.png")) == std::vector<uint8_t>({ 's', 'e', 'c', 'o', 'n', 'd' }));
}

TEST(replace_overwrites_the_existing_file_in_place) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("a/tex.png"), "old");
    SourceVendoring::Vendor(root, dir.Str("a/tex.png"), "G");
    WriteText(dir.Path("a/tex.png"), "new content");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("a/tex.png"), "G", true), "_Source/G/tex.png");
    CHECK(test::ReadFile(dir.Path("Content/_Source/G/tex.png")) == std::vector<uint8_t>({ 'n', 'e', 'w', ' ', 'c', 'o', 'n', 't', 'e', 'n', 't' }));
}

TEST(a_file_already_inside_the_group_is_kept_as_is) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("Content/_Source/G/extracted.png"), "pixels");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("Content/_Source/G/extracted.png"), "G", true), "_Source/G/extracted.png");
    CHECK(test::ReadFile(dir.Path("Content/_Source/G/extracted.png")).size() == 6);
}

TEST(unsafe_group_names_are_rejected) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("src/a.png"), "x");
    for (const char* bad : { "", ".", "..", "../x", "a/b", "a\\b", "C:x" }) {
        CHECK_MSG(SourceVendoring::Vendor(root, dir.Str("src/a.png"), bad).empty(), bad);
    }
    CHECK(SourceVendoring::Vendor(root, dir.Str("src/missing.png"), "G").empty());
    CHECK(!fs::exists(dir.Path("x")));
}

TEST(obj_dependencies_travel_into_the_group) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    WriteText(dir.Path("src/Tree.obj"), "mtllib Tree.mtl\nv 0 0 0\n");
    WriteText(dir.Path("src/Tree.mtl"), "newmtl Bark\nmap_Kd bark.png\nnewmtl Leaf\nmap_Kd ../outside/leaf.png\n");
    WriteText(dir.Path("src/bark.png"), "bark");
    WriteText(dir.Path("outside/leaf.png"), "leaf");
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("src/Tree.obj"), "Tree"), "_Source/Tree/Tree.obj");
    CHECK(fs::exists(dir.Path("Content/_Source/Tree/Tree.mtl")));
    CHECK(fs::exists(dir.Path("Content/_Source/Tree/bark.png")));
    CHECK(!fs::exists(dir.Path("Content/_Source/Tree/leaf.png")));
    CHECK_EQ_STR(SourceVendoring::Vendor(root, dir.Str("src/bark.png"), "Tree"), "_Source/Tree/bark.png");
}

TEST(reserved_files_get_free_names_inside_the_group) {
    TempDir dir;
    const std::string root = dir.Str("Content");
    fs::path absolute;
    std::string relative;
    CHECK(SourceVendoring::ReserveFile(root, "Kart", "Kart_Body.png", absolute, relative));
    CHECK_EQ_STR(relative, "_Source/Kart/Kart_Body.png");
    WriteText(absolute, "x");
    CHECK(SourceVendoring::ReserveFile(root, "Kart", "Kart_Body.png", absolute, relative));
    CHECK_EQ_STR(relative, "_Source/Kart/Kart_Body_1.png");
    CHECK(!SourceVendoring::ReserveFile(root, "Kart", "../evil.png", absolute, relative));
    CHECK(!SourceVendoring::ReserveFile(root, "..", "a.png", absolute, relative));
}

TEST(vendored_path_is_read_from_asset_files) {
    TempDir dir;
    WriteAsset(dir.Path("a.startex"), "_Source/G/a.png");
    CHECK_EQ_STR(SourceVendoring::ReadVendoredPath(dir.Path("a.startex")), "_Source/G/a.png");
    WriteText(dir.Path("crlf.startex"), "[StarAsset]\r\nVendoredSource=_Source/G/b.png\r\n");
    CHECK_EQ_STR(SourceVendoring::ReadVendoredPath(dir.Path("crlf.startex")), "_Source/G/b.png");
    WriteAsset(dir.Path("a.starmat"), "_Source/G/a.png");
    CHECK_EQ_STR(SourceVendoring::ReadVendoredPath(dir.Path("a.starmat")), "");
    CHECK_EQ_STR(SourceVendoring::ReadVendoredPath(dir.Path("missing.startex")), "");
}

TEST(removing_the_only_user_of_a_folder_removes_the_folder) {
    TempDir dir;
    const fs::path content = dir.Path("Content");
    WriteText(content / "_Source/Solo/a.png", "x");
    WriteAsset(content / "a.startex", "_Source/Solo/a.png");
    std::vector<fs::path> plan = SourceVendoring::PlanRemoval(content, { content / "a.startex" });
    REQUIRE(plan.size() == 1);
    CHECK(Contains(plan, content / "_Source/Solo"));
}

TEST(removing_one_asset_of_a_shared_folder_keeps_the_others_sources) {
    TempDir dir;
    const fs::path content = dir.Path("Content");
    WriteText(content / "_Source/Kart/Kart.glb", "m");
    WriteText(content / "_Source/Kart/T_Kart.png", "t");
    WriteAsset(content / "Kart.starasset", "_Source/Kart/Kart.glb");
    WriteAsset(content / "Kart_Idle.staranim", "_Source/Kart/Kart.glb");
    WriteAsset(content / "sub/T_Kart.startex", "_Source/Kart/T_Kart.png");

    std::vector<fs::path> texturePlan = SourceVendoring::PlanRemoval(content, { content / "sub/T_Kart.startex" });
    REQUIRE(texturePlan.size() == 1);
    CHECK(Contains(texturePlan, content / "_Source/Kart/T_Kart.png"));

    CHECK(SourceVendoring::PlanRemoval(content, { content / "Kart.starasset" }).empty());

    std::vector<fs::path> modelPlan = SourceVendoring::PlanRemoval(content, { content / "Kart.starasset", content / "Kart_Idle.staranim" });
    REQUIRE(modelPlan.size() == 1);
    CHECK(Contains(modelPlan, content / "_Source/Kart/Kart.glb"));

    std::vector<fs::path> everything = SourceVendoring::PlanRemoval(content,
        { content / "Kart.starasset", content / "Kart_Idle.staranim", content / "sub/T_Kart.startex" });
    REQUIRE(everything.size() == 1);
    CHECK(Contains(everything, content / "_Source/Kart"));
}

TEST(removal_ignores_vendored_paths_outside_the_source_folder) {
    TempDir dir;
    const fs::path content = dir.Path("Content");
    WriteText(content / "Other/keep.png", "x");
    WriteAsset(content / "a.startex", "Other/keep.png");
    WriteAsset(content / "b.startex", "_Source/../Other/keep.png");
    WriteAsset(content / "c.startex", "_Source/../../escape.png");
    WriteAsset(content / "d.startex", "_Source/file.png");
    CHECK(SourceVendoring::PlanRemoval(content, { content / "a.startex", content / "b.startex", content / "c.startex", content / "d.startex" }).empty());
}

TEST(sources_of_removed_assets_do_not_count_as_references) {
    TempDir dir;
    const fs::path content = dir.Path("Content");
    WriteAsset(content / "a.startex", "_Source/G/a.png");
    WriteAsset(content / "b.startex", "_Source/G/b.png");
    std::set<std::string> referenced = SourceVendoring::CollectReferencedPaths(content, { content / "a.startex" });
    CHECK(referenced.size() == 1);
    CHECK(referenced.count(PathKey("_Source/G/b.png")) == 1);
    WriteAsset(content / "_Source/G/ghost.startex", "_Source/G/ghost.png");
    CHECK(SourceVendoring::CollectReferencedPaths(content, {}).size() == 2);
}

TEST_MAIN()
