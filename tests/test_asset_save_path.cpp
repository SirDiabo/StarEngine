#include "TestHelper.h"
#include "Core/AssetSavePath.h"

TEST(valid_names_and_folders_pass) {
    CHECK(AssetSavePath::Validate("Enemy", "").empty());
    CHECK(AssetSavePath::Validate("Enemy", "Actors/Enemies").empty());
    CHECK(AssetSavePath::Validate("My Actor", "Actors").empty());
}

TEST(empty_and_unsafe_names_are_rejected) {
    CHECK(!AssetSavePath::Validate("", "Actors").empty());
    CHECK(!AssetSavePath::Validate("a/b", "").empty());
    CHECK(!AssetSavePath::Validate("a\\b", "").empty());
    CHECK(!AssetSavePath::Validate("..", "").empty());
    CHECK(!AssetSavePath::Validate("C:evil", "").empty());
}

TEST(folders_cannot_escape_the_content_folder) {
    CHECK(!AssetSavePath::Validate("Enemy", "../Outside").empty());
    CHECK(!AssetSavePath::Validate("Enemy", "Actors/../../x").empty());
    CHECK(!AssetSavePath::Validate("Enemy", "Actors/./x").empty());
#if defined(_WIN32)
    CHECK(!AssetSavePath::Validate("Enemy", "C:/Windows").empty());
#endif
}

TEST(folder_normalization_trims_and_unifies_separators) {
    CHECK_EQ_STR(AssetSavePath::NormalizeFolder("/Actors\\Enemies/"), "Actors/Enemies");
    CHECK_EQ_STR(AssetSavePath::NormalizeFolder("  Actors  "), "Actors");
    CHECK_EQ_STR(AssetSavePath::NormalizeFolder(""), "");
    CHECK_EQ_STR(AssetSavePath::NormalizeFolder("///"), "");
}

TEST(a_leading_slash_is_treated_as_content_relative) {
    CHECK(AssetSavePath::Validate("Enemy", "/Actors").empty());
    CHECK_EQ_STR(AssetSavePath::RelativeTarget("Enemy", "/Actors/", ".staractor"), "Actors/Enemy.staractor");
}

TEST(relative_target_joins_folder_name_and_extension) {
    CHECK_EQ_STR(AssetSavePath::RelativeTarget("Enemy", "", ".staractor"), "Enemy.staractor");
    CHECK_EQ_STR(AssetSavePath::RelativeTarget("Enemy", "Actors\\Enemies", ".staractor"), "Actors/Enemies/Enemy.staractor");
}

TEST_MAIN()
