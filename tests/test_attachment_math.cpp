#include "TestHelper.h"
#include "Runtime/AttachmentMath.h"
#include <cmath>

using AttachmentMath::Pose;

namespace {

bool Near(Vector3 a, Vector3 b, float eps = 1e-3f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

Pose Make(Vector3 p, Vector3 r, Vector3 s) {
    Pose t;
    t.position = p; t.rotation = r; t.scale = s;
    return t;
}

}

TEST(identity_parent_leaves_the_local_transform_unchanged) {
    Pose local = Make({ 1, 2, 3 }, { 0, 45, 0 }, { 2, 2, 2 });
    Pose world = AttachmentMath::WorldFromLocal(Pose(), local);
    CHECK(Near(world.position, local.position));
    CHECK(Near(world.rotation, local.rotation));
    CHECK(Near(world.scale, local.scale));
}

TEST(local_offset_is_scaled_and_moved_by_the_parent) {
    Pose parent = Make({ 10, 0, 0 }, { 0, 0, 0 }, { 2, 2, 2 });
    Pose world = AttachmentMath::WorldFromLocal(parent, Make({ 1, 0, 0 }, { 0, 0, 0 }, { 1, 1, 1 }));
    CHECK(Near(world.position, { 12, 0, 0 }));
    CHECK(Near(world.scale, { 2, 2, 2 }));
}

TEST(world_to_local_and_back_round_trips_with_rotation_and_scale) {
    Pose parent = Make({ 5, -2, 7 }, { 10, 90, -20 }, { 2, 3, 0.5f });
    Pose world = Make({ -3, 4, 9 }, { 15, 100, 5 }, { 1, 2, 3 });

    Pose local = AttachmentMath::LocalFromWorld(parent, world);
    Pose back = AttachmentMath::WorldFromLocal(parent, local);
    CHECK(Near(back.position, world.position));
    CHECK(Near(back.rotation, world.rotation));
    CHECK(Near(back.scale, world.scale));
}

TEST(attaching_at_the_parent_origin_gives_a_zero_offset) {
    Pose parent = Make({ 4, 5, 6 }, { 0, 30, 0 }, { 1, 1, 1 });
    Pose local = AttachmentMath::LocalFromWorld(parent, parent);
    CHECK(Near(local.position, { 0, 0, 0 }));
    CHECK(Near(local.rotation, { 0, 0, 0 }));
    CHECK(Near(local.scale, { 1, 1, 1 }));
}

TEST(a_zero_scale_parent_does_not_produce_nan_or_infinity) {
    Pose parent = Make({ 0, 0, 0 }, { 0, 0, 0 }, { 0, 1, 1 });
    Pose local = AttachmentMath::LocalFromWorld(parent, Make({ 3, 0, 0 }, { 0, 0, 0 }, { 2, 2, 2 }));
    CHECK(std::isfinite(local.position.x) && std::isfinite(local.scale.x));
    CHECK(local.position.x == 0.0f);
    CHECK(local.scale.x == 1.0f);
}

TEST(a_child_follows_the_parent_when_it_moves_and_turns) {
    Pose parent = Make({ 0, 0, 0 }, { 0, 0, 0 }, { 1, 1, 1 });
    Pose child = Make({ 2, 0, 0 }, { 0, 0, 0 }, { 1, 1, 1 });
    Pose offset = AttachmentMath::LocalFromWorld(parent, child);

    parent.position = { 10, 0, 0 };
    parent.rotation = { 0, 90, 0 };
    Pose moved = AttachmentMath::WorldFromLocal(parent, offset);
    CHECK(std::fabs(Vector3Length(Vector3Subtract(moved.position, parent.position)) - 2.0f) < 1e-3f);
    CHECK(Near(moved.rotation, { 0, 90, 0 }));
}

TEST_MAIN()
