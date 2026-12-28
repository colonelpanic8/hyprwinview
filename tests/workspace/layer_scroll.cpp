#include "workspace/layout/layer_scroll.hpp"

#include <cassert>

int main() {
    using namespace std::chrono_literals;
    const std::chrono::steady_clock::time_point start{};
    HTLayerScroll                               first, second;
    assert(first.step(8, start) == 0);
    assert(second.step(7, start) == 0);
    assert(first.step(7, start + 10ms) == 1);
    assert(first.step(15, start + 259ms) == 0);
    assert(first.step(15, start + 260ms) == 1);
    assert(second.step(-23, start + 20ms) == -1);
    assert(first.step(-10, start + 520ms) == 0);
    assert(first.step(-10, start + 821ms) == 0);
    assert(first.step(-5, start + 841ms) == -1);
    assert(first.step(180, start + 1200ms) == 1);
    assert(first.step(0, start + 1500ms) == 0);
}
