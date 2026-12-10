#include "TestHelper.h"
#include "Core/Widgets/OverlayPlacement.h"

namespace {

bool Same(Rectangle a, Rectangle b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

const Rectangle kScreen = { 0.0f, 0.0f, 800.0f, 600.0f };

}

TEST(rect_inside_bounds_is_unchanged) {
    Rectangle r = { 100.0f, 100.0f, 200.0f, 150.0f };
    CHECK(Same(OverlayPlacement::FitToBounds(r, kScreen), r));
}

TEST(rect_past_the_bottom_moves_up_and_keeps_its_size) {
    Rectangle r = { 100.0f, 500.0f, 200.0f, 300.0f };
    Rectangle expected = { 100.0f, 300.0f, 200.0f, 300.0f };
    CHECK(Same(OverlayPlacement::FitToBounds(r, kScreen), expected));
}

TEST(rect_past_the_right_edge_moves_left) {
    Rectangle r = { 700.0f, 10.0f, 200.0f, 50.0f };
    Rectangle expected = { 600.0f, 10.0f, 200.0f, 50.0f };
    CHECK(Same(OverlayPlacement::FitToBounds(r, kScreen), expected));
}

TEST(rect_taller_than_bounds_is_capped_to_the_bounds_height) {
    Rectangle r = { 100.0f, 400.0f, 200.0f, 2000.0f };
    Rectangle fitted = OverlayPlacement::FitToBounds(r, kScreen);
    CHECK(fitted.y == 0.0f);
    CHECK(fitted.height == 600.0f);
    CHECK(fitted.y + fitted.height <= kScreen.y + kScreen.height);
}

TEST(rect_wider_than_bounds_is_capped_to_the_bounds_width) {
    Rectangle r = { 50.0f, 0.0f, 5000.0f, 20.0f };
    Rectangle fitted = OverlayPlacement::FitToBounds(r, kScreen);
    CHECK(fitted.x == 0.0f);
    CHECK(fitted.width == 800.0f);
}

TEST(offset_bounds_are_respected) {
    Rectangle bounds = { 50.0f, 40.0f, 300.0f, 200.0f };
    Rectangle r = { 0.0f, 0.0f, 100.0f, 500.0f };
    Rectangle expected = { 50.0f, 40.0f, 100.0f, 200.0f };
    CHECK(Same(OverlayPlacement::FitToBounds(r, bounds), expected));
}

TEST(fitting_twice_gives_the_same_rect) {
    Rectangle r = { 700.0f, 550.0f, 300.0f, 900.0f };
    Rectangle once = OverlayPlacement::FitToBounds(r, kScreen);
    CHECK(Same(OverlayPlacement::FitToBounds(once, kScreen), once));
}

TEST_MAIN()
