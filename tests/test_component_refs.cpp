#include "TestHelper.h"
#include "Modules/Stargraph/ComponentRefs.h"

namespace {

std::vector<ComponentDecl> MakeComponents() {
    ComponentDecl input;
    input.name = "Input";
    input.id = "id-input";
    ComponentDecl cam;
    cam.name = "Camera";
    cam.id = "id-cam";
    return { input, cam };
}

}

TEST(find_matches_by_id_first_then_by_name) {
    std::vector<ComponentDecl> comps = MakeComponents();
    REQUIRE(ComponentRefs::Find(comps, "id-cam") != nullptr);
    CHECK_EQ_STR(ComponentRefs::Find(comps, "id-cam")->name, "Camera");
    REQUIRE(ComponentRefs::Find(comps, "Camera") != nullptr);
    CHECK_EQ_STR(ComponentRefs::Find(comps, "Camera")->id, "id-cam");
    CHECK(ComponentRefs::Find(comps, "Missing") == nullptr);
    CHECK(ComponentRefs::Find(comps, "") == nullptr);
}

TEST(a_component_named_like_another_id_does_not_win_over_the_id) {
    std::vector<ComponentDecl> comps = MakeComponents();
    comps[0].name = "id-cam";
    CHECK_EQ_STR(ComponentRefs::Find(comps, "id-cam")->id, "id-cam");
}

TEST(normalize_turns_names_into_ids_and_keeps_everything_else) {
    std::vector<ComponentDecl> comps = MakeComponents();
    CHECK_EQ_STR(ComponentRefs::Normalize(comps, "Camera"), "id-cam");
    CHECK_EQ_STR(ComponentRefs::Normalize(comps, "id-cam"), "id-cam");
    CHECK_EQ_STR(ComponentRefs::Normalize(comps, "Component:42"), "Component:42");
    CHECK_EQ_STR(ComponentRefs::Normalize(comps, ""), "");
}

TEST(normalize_leaves_a_name_alone_when_the_component_has_no_id) {
    std::vector<ComponentDecl> comps = MakeComponents();
    comps[1].id.clear();
    CHECK_EQ_STR(ComponentRefs::Normalize(comps, "Camera"), "Camera");
}

TEST(label_shows_the_current_name_even_after_a_rename) {
    std::vector<ComponentDecl> comps = MakeComponents();
    comps[1].name = "Eyes";
    CHECK_EQ_STR(ComponentRefs::Label(comps, "id-cam"), "Eyes");
    CHECK_EQ_STR(ComponentRefs::Label(comps, "Eyes"), "Eyes");
    CHECK_EQ_STR(ComponentRefs::Label(comps, "Gone"), "Gone");
}

TEST_MAIN()
