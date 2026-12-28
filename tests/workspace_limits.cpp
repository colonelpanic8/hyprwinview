#include "workspace/layer.hpp"
#include "workspace/limits.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

static void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

static void testPositiveCount() {
    expect(HT::positive_count(3) == 3, "valid count changed");
    expect(HT::positive_count(1) == 1, "minimum count changed");
    expect(HT::positive_count(0) == 1, "zero count accepted");
    expect(HT::positive_count(-5) == 1, "negative count accepted");
    expect(HT::positive_count(int64_t{1} << 32) == HT::MAX_GRID_DIMENSION,
           "oversized grid dimension accepted");
}

static void testPositiveDistance() {
    expect(HT::positive_distance(300.0) == 300.0, "valid distance changed");
    expect(HT::positive_distance(0.0) == 1.0, "zero distance accepted");
    expect(HT::positive_distance(-10.0) == 1.0, "negative distance accepted");
    expect(HT::positive_distance(0.5) == 1.0, "sub-unit distance accepted");
    expect(HT::positive_distance(std::numeric_limits<double>::quiet_NaN()) == 1.0,
           "NaN distance accepted");
    expect(HT::positive_distance(std::numeric_limits<double>::infinity()) == 1.0,
           "infinite distance accepted");
}

// Mirrors HTView: hide installs an end callback, a reopen retargets the same variable before
// that callback runs, and the stale callback must not mark the reopened view inactive.
static void testStaleCloseCallback() {
    HT::CTransition transition;
    bool            active = true;

    const auto      HIDE    = transition.begin();
    auto            on_hide = [&] {
        if (transition.is_current(HIDE))
            active = false;
    };

    transition.begin();
    active = true;
    on_hide();
    expect(active, "stale close callback closed a reopened view");

    const auto HIDE_AGAIN = transition.begin();
    if (transition.is_current(HIDE_AGAIN))
        active = false;
    expect(!active, "current close callback was ignored");
}

static void testGridSlotIndex() {
    constexpr int LAYERS = 3;
    constexpr int ROWS   = 4;
    constexpr int COLS   = 5;
    long long     next   = 0;
    for (int l = 0; l < LAYERS; l++) {
        for (int y = 0; y < ROWS; y++) {
            for (int x = 0; x < COLS; x++) {
                expect(HT::grid_slot_index(l, x, y, LAYERS, ROWS, COLS) == next++,
                       "grid_slot_index did not match layer-major row-major order");
            }
        }
    }

    expect(HT::grid_slot_index(-1, 0, 0, LAYERS, ROWS, COLS) == -1, "negative layer accepted");
    expect(HT::grid_slot_index(LAYERS, 0, 0, LAYERS, ROWS, COLS) == -1, "layer overflow accepted");
    expect(HT::grid_slot_index(0, -1, 0, LAYERS, ROWS, COLS) == -1, "negative x accepted");
    expect(HT::grid_slot_index(0, COLS, 0, LAYERS, ROWS, COLS) == -1, "x overflow accepted");
    expect(HT::grid_slot_index(0, 0, -1, LAYERS, ROWS, COLS) == -1, "negative y accepted");
    expect(HT::grid_slot_index(0, 0, ROWS, LAYERS, ROWS, COLS) == -1, "y overflow accepted");
    expect(HT::grid_slot_index(0, 0, 0, 0, ROWS, COLS) == -1, "zero layers accepted");
}

static void testLayerArguments() {
    expect(HT::targetLayer("2", 0, 3, false) == 2, "absolute layer selection failed");
    expect(HT::targetLayer("+1", 1, 3, false) == 2, "relative forward selection failed");
    expect(HT::targetLayer("-1", 1, 3, false) == 0, "relative backward selection failed");
    expect(HT::targetLayer(" +1 ", 0, 3, false) == 1, "whitespace was not trimmed");
    expect(HT::targetLayer("+1", 2, 3, true) == 0, "forward wrap failed");
    expect(HT::targetLayer("-1", 0, 3, true) == 2, "backward wrap failed");
    expect(HT::targetLayer("+1", 2, 3, false) == 3, "nonwrapping boundary wrapped");
    expect(HT::targetLayer("-4", 0, 3, true) == 2, "multiple-layer wrap failed");
    expect(HT::targetLayer("+2147483647", 2, 3, true) == 0, "relative sum overflowed");
    expect(HT::targetLayer(std::to_string(std::numeric_limits<int>::min()), 0, 3, true) == 1,
           "minimum integer wrap failed");
    for (const auto* invalid :
         {"", " ", "+", "-", "+-1", "++1", "abc", "1junk", "1 2", "2147483648", "-2147483649"})
        expect(!HT::targetLayer(invalid, 0, 3, true), "invalid layer argument accepted");
    expect(!HT::targetLayer("+1", 0, 0, true), "zero layers accepted");
    expect(!HT::targetLayer("+1", 0, -1, true), "negative layers accepted");
}

int main() {
    testLayerArguments();
    testPositiveCount();
    testPositiveDistance();
    testStaleCloseCallback();
    testGridSlotIndex();
    std::cout << "workspace limits tests passed\n";
}
