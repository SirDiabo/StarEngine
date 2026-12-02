#include "TestHelper.h"
#include "Core/SaveKeys.h"
#include <unordered_map>

using Entries = std::unordered_map<std::string, std::string>;

TEST(actor_and_component_keys_use_ids_when_present) {
    CHECK_EQ_STR(SaveKeys::ActorKey("abc", "Player_1"), "#abc");
    CHECK_EQ_STR(SaveKeys::ActorKey("", "Player_1"), "Player_1");
    CHECK_EQ_STR(SaveKeys::ComponentKey("cam", "Camera"), "#cam");
    CHECK_EQ_STR(SaveKeys::ComponentKey("", "Camera"), "Camera");
}

TEST(field_and_variable_keys_are_composed_from_the_parts) {
    CHECK_EQ_STR(SaveKeys::Field("#a", "#c", "Fov"), "#a.#c.Fov");
    CHECK_EQ_STR(SaveKeys::Variable("#a", "Health", false), "#a.Health");
    CHECK_EQ_STR(SaveKeys::Variable("#a", "Items", true), "#a.Items[]");
}

TEST(renaming_an_actor_or_component_does_not_change_the_key) {
    CHECK_EQ_STR(SaveKeys::Field(SaveKeys::ActorKey("a1", "Player_1"), SaveKeys::ComponentKey("c1", "Camera"), "Fov"),
                 SaveKeys::Field(SaveKeys::ActorKey("a1", "Hero"), SaveKeys::ComponentKey("c1", "Eyes"), "Fov"));
}

TEST(different_ids_with_the_same_names_have_different_keys) {
    CHECK(SaveKeys::Field(SaveKeys::ActorKey("a1", "Enemy"), "x", "f") != SaveKeys::Field(SaveKeys::ActorKey("a2", "Enemy"), "x", "f"));
}

TEST(lookup_prefers_the_new_key_and_falls_back_to_the_legacy_one) {
    Entries entries = { { "Player_1.Camera.Fov", "old" } };
    const std::string* value = SaveKeys::Lookup(entries, "#a.#c.Fov", "Player_1.Camera.Fov");
    REQUIRE(value != nullptr);
    CHECK_EQ_STR(*value, "old");

    entries["#a.#c.Fov"] = "new";
    value = SaveKeys::Lookup(entries, "#a.#c.Fov", "Player_1.Camera.Fov");
    REQUIRE(value != nullptr);
    CHECK_EQ_STR(*value, "new");
}

TEST(lookup_misses_when_neither_key_exists) {
    Entries entries = { { "Other.Camera.Fov", "x" } };
    CHECK(SaveKeys::Lookup(entries, "#a.#c.Fov", "Player_1.Camera.Fov") == nullptr);
}

TEST(lookup_with_identical_keys_checks_once) {
    Entries entries = { { "Player_1.Camera.Fov", "v" } };
    const std::string* value = SaveKeys::Lookup(entries, "Player_1.Camera.Fov", "Player_1.Camera.Fov");
    REQUIRE(value != nullptr);
    CHECK_EQ_STR(*value, "v");
}

TEST_MAIN()
