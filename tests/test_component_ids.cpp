#include "TestHelper.h"
#include "Runtime/ComponentIds.h"
#include "Runtime/ComponentTree.h"
#include "Runtime/ActorAsset.h"
#include "Core/SectionFileIO.h"
#include <set>
#include <sstream>

namespace {

ComponentDecl Make(const std::string& name, const std::string& id = "", const std::string& parentId = "") {
    ComponentDecl decl;
    decl.name = name;
    decl.id = id;
    decl.parentId = parentId;
    return decl;
}

std::vector<ComponentDecl> ReadBack(const std::string& text) {
    std::istringstream in(text);
    std::vector<ComponentDecl> comps;
    ActorAsset::ReadComponents(SectionFileIO::ParseSections(in), comps);
    return comps;
}

}

TEST(generated_ids_are_unique_and_non_empty) {
    std::set<std::string> seen;
    for (int i = 0; i < 2000; i++) {
        std::string id = ComponentIds::Generate();
        CHECK(!id.empty());
        CHECK(seen.insert(id).second);
    }
}

TEST(legacy_ids_are_stable_and_depend_on_name_and_occurrence) {
    CHECK_EQ_STR(ComponentIds::LegacyFromName("Camera", 0), ComponentIds::LegacyFromName("Camera", 0));
    CHECK(ComponentIds::LegacyFromName("Camera", 0) != ComponentIds::LegacyFromName("Camera", 1));
    CHECK(ComponentIds::LegacyFromName("Camera", 0) != ComponentIds::LegacyFromName("Light", 0));
    CHECK(ComponentIds::LegacyFromName("Camera", 0) != ComponentIds::Generate());
}

TEST(ensure_ids_fills_missing_keeps_existing_and_fixes_duplicates) {
    std::vector<ComponentDecl> comps = { Make("Mesh"), Make("Mesh"), Make("Camera", "keep-me"), Make("Light", "keep-me") };
    ComponentIds::EnsureIds(comps);

    CHECK(!comps[0].id.empty());
    CHECK(!comps[1].id.empty());
    CHECK(comps[0].id != comps[1].id);
    CHECK_EQ_STR(comps[2].id, "keep-me");
    CHECK(comps[3].id != "keep-me");
    CHECK(!comps[3].id.empty());

    std::vector<ComponentDecl> again = { Make("Mesh"), Make("Mesh") };
    ComponentIds::EnsureIds(again);
    CHECK_EQ_STR(again[0].id, comps[0].id);
    CHECK_EQ_STR(again[1].id, comps[1].id);
}

TEST(find_by_id_ignores_names_and_empty_ids) {
    std::vector<ComponentDecl> comps = { Make("A", "id-a"), Make("B", "id-b") };
    CHECK(ComponentIds::FindById(comps, "id-b") == &comps[1]);
    CHECK(ComponentIds::FindById(comps, "B") == nullptr);
    CHECK(ComponentIds::FindById(comps, "") == nullptr);
}

TEST(parent_chain_walks_from_target_to_root) {
    std::vector<ComponentDecl> comps = { Make("Root", "r"), Make("Arm", "a", "r"), Make("Hand", "h", "a") };
    std::vector<const ComponentDecl*> chain = ComponentTree::ParentChain(comps, comps[2]);
    REQUIRE(chain.size() == 3);
    CHECK_EQ_STR(chain[0]->name, "Hand");
    CHECK_EQ_STR(chain[1]->name, "Arm");
    CHECK_EQ_STR(chain[2]->name, "Root");
}

TEST(parent_chain_survives_a_rename_missing_parent_and_cycles) {
    std::vector<ComponentDecl> comps = { Make("Renamed", "r"), Make("Child", "c", "r") };
    CHECK(ComponentTree::ParentChain(comps, comps[1]).size() == 2);

    std::vector<ComponentDecl> orphan = { Make("Orphan", "o", "gone") };
    CHECK(ComponentTree::ParentChain(orphan, orphan[0]).size() == 1);

    std::vector<ComponentDecl> cycle = { Make("A", "a", "b"), Make("B", "b", "a") };
    CHECK(ComponentTree::ParentChain(cycle, cycle[0]).size() <= 65);
}

TEST(flatten_orders_parents_before_children_with_depth) {
    std::vector<ComponentDecl> comps = {
        Make("Child2", "c2", "root"), Make("Root", "root"), Make("Grand", "g", "c1"), Make("Child1", "c1", "root"), Make("Other", "other")
    };
    std::vector<ComponentTree::Entry> flat = ComponentTree::Flatten(comps);
    REQUIRE(flat.size() == 5);

    std::vector<std::string> order;
    std::vector<int> depth;
    for (const ComponentTree::Entry& e : flat) {
        order.push_back(comps[e.index].name);
        depth.push_back(e.depth);
    }
    CHECK_EQ_STR(order[0], "Root");
    CHECK(depth[0] == 0);
    CHECK_EQ_STR(order[1], "Child2");
    CHECK(depth[1] == 1);
    CHECK_EQ_STR(order[2], "Child1");
    CHECK_EQ_STR(order[3], "Grand");
    CHECK(depth[3] == 2);
    CHECK_EQ_STR(order[4], "Other");
    CHECK(depth[4] == 0);
}

TEST(flatten_lists_orphans_and_cycles_exactly_once) {
    std::vector<ComponentDecl> comps = { Make("Orphan", "o", "missing"), Make("A", "a", "b"), Make("B", "b", "a"), Make("Self", "s", "s") };
    std::vector<ComponentTree::Entry> flat = ComponentTree::Flatten(comps);
    CHECK(flat.size() == 4);
    std::set<size_t> indices;
    for (const ComponentTree::Entry& e : flat) indices.insert(e.index);
    CHECK(indices.size() == 4);
}

TEST(staractor_components_round_trip_ids_and_parents) {
    std::vector<ComponentDecl> comps = { Make("Root", "id-root"), Make("Camera", "id-cam", "id-root") };
    comps[1].componentType = "CameraComponent";
    std::ostringstream out;
    ActorAsset::WriteComponents(out, comps);

    std::vector<ComponentDecl> loaded = ReadBack(out.str());
    REQUIRE(loaded.size() == 2);
    CHECK_EQ_STR(loaded[0].id, "id-root");
    CHECK_EQ_STR(loaded[1].id, "id-cam");
    CHECK_EQ_STR(loaded[1].parentId, "id-root");
    CHECK(loaded[0].parentId.empty());
}

TEST(staractor_rename_keeps_the_id_and_the_parent_link) {
    std::vector<ComponentDecl> comps = { Make("Root", "id-root"), Make("Camera", "id-cam", "id-root") };
    comps[0].name = "Body";
    std::ostringstream out;
    ActorAsset::WriteComponents(out, comps);

    std::vector<ComponentDecl> loaded = ReadBack(out.str());
    REQUIRE(loaded.size() == 2);
    CHECK_EQ_STR(loaded[0].name, "Body");
    CHECK_EQ_STR(loaded[0].id, "id-root");
    CHECK_EQ_STR(loaded[1].parentId, "id-root");
}

TEST(old_staractor_without_ids_gets_stable_ids_and_resolves_parent_names) {
    const std::string legacy =
        "[Components]\nCount=2\n\n"
        "[ComponentBody]\nType=SceneComponent\nName=Body\nParent=\nSavableFields=\n\n"
        "[ComponentCamera]\nType=CameraComponent\nName=Camera\nParent=Body\nSavableFields=\n\n";

    std::vector<ComponentDecl> first = ReadBack(legacy);
    std::vector<ComponentDecl> second = ReadBack(legacy);
    REQUIRE(first.size() == 2);
    REQUIRE(second.size() == 2);

    CHECK(!first[0].id.empty());
    CHECK(first[0].id != first[1].id);
    CHECK_EQ_STR(first[0].id, second[0].id);
    CHECK_EQ_STR(first[1].id, second[1].id);
    CHECK_EQ_STR(first[1].parentId, first[0].id);
    CHECK(first[0].parentId.empty());
    CHECK(first[1].fields.find("Id") == first[1].fields.end());
    CHECK(first[1].fields.find("ParentId") == first[1].fields.end());
    CHECK(first[1].fields.find("Parent") == first[1].fields.end());
}

TEST(valid_parents_exclude_self_and_descendants) {
    std::vector<ComponentDecl> comps = { Make("Root", "r"), Make("Arm", "a", "r"), Make("Hand", "h", "a"), Make("Other", "o") };
    std::vector<std::string> options = ComponentTree::ValidParentIds(comps, "a");
    CHECK_EQ_STR(options[0], "");
    std::set<std::string> set(options.begin(), options.end());
    CHECK(set.count("r") == 1);
    CHECK(set.count("o") == 1);
    CHECK(set.count("a") == 0);
    CHECK(set.count("h") == 0);
}

TEST(removing_a_component_reparents_its_children_to_its_parent) {
    std::vector<ComponentDecl> comps = { Make("Root", "r"), Make("Arm", "a", "r"), Make("Hand", "h", "a") };
    CHECK(ComponentTree::Remove(comps, "a"));
    REQUIRE(comps.size() == 2);
    CHECK_EQ_STR(comps[1].id, "h");
    CHECK_EQ_STR(comps[1].parentId, "r");
    CHECK(!ComponentTree::Remove(comps, "missing"));
}

TEST(removing_a_root_component_promotes_its_children_to_roots) {
    std::vector<ComponentDecl> comps = { Make("Root", "r"), Make("Arm", "a", "r") };
    CHECK(ComponentTree::Remove(comps, "r"));
    REQUIRE(comps.size() == 1);
    CHECK(comps[0].parentId.empty());
}

TEST(unique_names_get_numeric_suffixes) {
    std::vector<ComponentDecl> comps = { Make("Light"), Make("Light_2") };
    CHECK_EQ_STR(ComponentTree::UniqueName(comps, "Camera"), "Camera");
    CHECK_EQ_STR(ComponentTree::UniqueName(comps, "Light"), "Light_3");
}

TEST_MAIN()
