#include "workspace/layout/linear_metrics.hpp"

#include <cassert>

int main() {
    const auto fixed = HTLinearMetrics::calculate(2880, 1800, 1.5, 300, 8, 6, false);
    assert(fixed.height == 450 && fixed.gap == 12);
    assert(fixed.min_scroll < 0 && fixed.scroll(-9000) == fixed.min_scroll);
    assert(fixed.scroll(100) == 0 && fixed.scroll(-60) == -60);

    const auto fitted = HTLinearMetrics::calculate(2880, 1800, 1.5, 300, 8, 6, true);
    assert(fitted.height < fixed.height && fitted.min_scroll == 0);
    assert(std::abs(6 * fitted.tile_width + 7 * fitted.gap - 2880) < 0.01);
    assert(fitted.y(1800, 0, true) == -fitted.height && fitted.y(1800, 1, true) == 0);
    assert(fitted.y(1800, 0, false) == 1800 && fitted.y(1800, 1, false) == 1800 - fitted.height);

    const auto few = HTLinearMetrics::calculate(800, 1280, 1.25, 300, 8, 2, true);
    assert(few.height == 375 && few.scroll(-100) == 0);
    const auto many = HTLinearMetrics::calculate(800, 1280, 1.25, 300, 8, 30, true);
    assert(many.height == 48 * 1.25 + 20 && many.min_scroll < 0);

    const auto excessive = HTLinearMetrics::calculate(1280, 720, 1, 900, 500, 2, false);
    assert(excessive.height == 720 && excessive.gap == 0 && excessive.tile_width == 1280);
    assert(HTLinearMetrics::calculate(0, 720, 1, 300, 8, 3, true).tile_width == 0);
}
