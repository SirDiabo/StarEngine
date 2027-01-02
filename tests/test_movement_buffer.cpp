#include "TestHelper.h"
#include "Runtime/Networking/MovementBuffer.h"
#include <cmath>

namespace {

constexpr double kInterval = 0.1;

ActorTransform At(uint32_t milliseconds, float x, float speed = 100.0f) {
    ActorTransform t;
    t.netId = 1;
    t.time = milliseconds;
    t.position = { x, 0.0f, 0.0f };
    t.velocity = { speed, 0.0f, 0.0f };
    return t;
}

bool Near(float a, float b) {
    return std::fabs(a - b) < 0.05f;
}

float X(MovementBuffer& buffer, double time, float snap = 500.0f, double limit = 0.25) {
    ActorTransform out;
    return buffer.Sample(time, snap, limit, out) ? out.position[0] : -12345.0f;
}

}

TEST(positions_are_interpolated_between_updates) {
    MovementBuffer buffer;
    ActorTransform out;
    CHECK(!buffer.Sample(0.0, 500.0f, 0.25, out));
    buffer.Push(At(1000, 0.0f), 5.0, kInterval);
    buffer.Push(At(1100, 10.0f), 5.1, kInterval);
    CHECK(Near(X(buffer, 1.05), 5.0f));
    CHECK(Near(X(buffer, 0.5), 0.0f));
    CHECK(Near((float)buffer.SourceTime(5.1), 1.1f));
}

TEST(a_lost_update_is_bridged) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f), 1.0, kInterval);
    buffer.Push(At(1200, 20.0f), 1.2, kInterval);
    CHECK(Near(X(buffer, 1.1), 10.0f));
}

TEST(late_and_repeated_updates_are_ignored) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f), 1.0, kInterval);
    buffer.Push(At(1200, 20.0f), 1.2, kInterval);
    buffer.Push(At(1100, 999.0f), 1.25, kInterval);
    buffer.Push(At(1200, 999.0f), 1.26, kInterval);
    CHECK(Near(X(buffer, 1.1), 10.0f));
    CHECK(Near(X(buffer, 1.2), 20.0f));
}

TEST(guessing_ahead_stops_at_the_limit) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f), 1.0, kInterval);
    CHECK(Near(X(buffer, 1.1), 10.0f));
    CHECK(Near(X(buffer, 9.0), 25.0f));
    CHECK(Near(X(buffer, 9.0, 500.0f, 0.5), 50.0f));
}

TEST(a_grounded_actor_is_not_guessed_into_the_floor) {
    MovementBuffer buffer;
    ActorTransform sample = At(1000, 0.0f);
    sample.velocity = { 100.0f, -50.0f, 0.0f };
    sample.grounded = true;
    buffer.Push(sample, 1.0, kInterval);
    ActorTransform out;
    REQUIRE(buffer.Sample(1.1, 500.0f, 0.25, out));
    CHECK(Near(out.position[0], 10.0f));
    CHECK(Near(out.position[1], 0.0f));
}

TEST(a_teleport_is_not_slid_across) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f), 1.0, kInterval);
    buffer.Push(At(1100, 2000.0f), 1.1, kInterval);
    CHECK(Near(X(buffer, 1.05), 0.0f));
    CHECK(Near(X(buffer, 1.1), 2000.0f));
}

TEST(a_resting_actor_does_not_creep_when_it_starts_again) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f, 0.0f), 1.0, kInterval);
    buffer.Push(At(1500, 10.0f), 1.5, kInterval);
    CHECK(Near(X(buffer, 1.3), 0.0f));
    CHECK(Near(X(buffer, 1.45), 5.0f));
}

TEST(rotation_takes_the_short_way) {
    MovementBuffer buffer;
    ActorTransform a = At(1000, 0.0f);
    ActorTransform b = At(1100, 0.0f);
    a.rotation = { 0.0f, 350.0f, 0.0f };
    b.rotation = { 0.0f, 10.0f, 0.0f };
    buffer.Push(a, 1.0, kInterval);
    buffer.Push(b, 1.1, kInterval);
    ActorTransform out;
    REQUIRE(buffer.Sample(1.05, 500.0f, 0.25, out));
    CHECK(Near(std::remainder(out.rotation[1], 360.0f), 0.0f));
}

TEST(jitter_raises_the_automatic_delay_up_to_a_cap) {
    MovementBuffer buffer;
    buffer.Push(At(1000, 0.0f), 1.0, kInterval);
    buffer.Push(At(1100, 1.0f), 1.1, kInterval);
    CHECK(std::fabs(buffer.AutomaticDelay(kInterval) - 0.2) < 0.005);
    buffer.Push(At(1200, 2.0f), 1.28, kInterval);
    CHECK(buffer.AutomaticDelay(kInterval) > 0.25);
    buffer.Push(At(1300, 3.0f), 3.0, kInterval);
    CHECK(buffer.AutomaticDelay(kInterval) <= 0.4 + 1e-9);
}

TEST(a_restarted_sender_clock_starts_over) {
    MovementBuffer buffer;
    buffer.Push(At(90000, 50.0f), 1.0, kInterval);
    buffer.Push(At(100, 7.0f), 1.1, kInterval);
    CHECK(Near(X(buffer, 0.1), 7.0f));
}

TEST_MAIN()
