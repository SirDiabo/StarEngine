#include "TestHelper.h"
#include "Core/MeshVisibility.h"

using MeshVisibility::Mode;

TEST(everyone_is_visible_to_owner_and_others) {
    CHECK(MeshVisibility::IsVisibleTo(Mode::Everyone, true));
    CHECK(MeshVisibility::IsVisibleTo(Mode::Everyone, false));
}

TEST(owner_no_see_hides_only_from_the_owner) {
    CHECK(!MeshVisibility::IsVisibleTo(Mode::OwnerNoSee, true));
    CHECK(MeshVisibility::IsVisibleTo(Mode::OwnerNoSee, false));
}

TEST(only_owner_see_shows_only_to_the_owner) {
    CHECK(MeshVisibility::IsVisibleTo(Mode::OnlyOwnerSee, true));
    CHECK(!MeshVisibility::IsVisibleTo(Mode::OnlyOwnerSee, false));
}

TEST(shadow_everyone_follows_casts_shadow) {
    CHECK(MeshVisibility::CastsShadowFor(Mode::Everyone, true, false, true));
    CHECK(MeshVisibility::CastsShadowFor(Mode::Everyone, true, false, false));
    CHECK(!MeshVisibility::CastsShadowFor(Mode::Everyone, false, false, true));
    CHECK(!MeshVisibility::CastsShadowFor(Mode::Everyone, false, true, false));
}

TEST(shadow_owner_no_see_needs_hidden_shadow_for_the_owner) {
    CHECK(!MeshVisibility::CastsShadowFor(Mode::OwnerNoSee, true, false, true));
    CHECK(MeshVisibility::CastsShadowFor(Mode::OwnerNoSee, true, true, true));
    CHECK(MeshVisibility::CastsShadowFor(Mode::OwnerNoSee, true, false, false));
    CHECK(MeshVisibility::CastsShadowFor(Mode::OwnerNoSee, true, true, false));
    CHECK(!MeshVisibility::CastsShadowFor(Mode::OwnerNoSee, false, true, true));
}

TEST(shadow_only_owner_see_never_casts) {
    CHECK(!MeshVisibility::CastsShadowFor(Mode::OnlyOwnerSee, true, false, true));
    CHECK(!MeshVisibility::CastsShadowFor(Mode::OnlyOwnerSee, true, true, false));
    CHECK(!MeshVisibility::CastsShadowFor(Mode::OnlyOwnerSee, true, true, true));
}

TEST(mode_names_round_trip) {
    CHECK(MeshVisibility::ParseMode(MeshVisibility::ModeName(Mode::Everyone)) == Mode::Everyone);
    CHECK(MeshVisibility::ParseMode(MeshVisibility::ModeName(Mode::OwnerNoSee)) == Mode::OwnerNoSee);
    CHECK(MeshVisibility::ParseMode(MeshVisibility::ModeName(Mode::OnlyOwnerSee)) == Mode::OnlyOwnerSee);
    CHECK(MeshVisibility::ParseMode("") == Mode::Everyone);
    CHECK(MeshVisibility::ParseMode("garbage") == Mode::Everyone);
}

TEST_MAIN()
