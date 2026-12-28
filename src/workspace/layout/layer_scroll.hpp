#pragma once

#include <chrono>
#include <cmath>
#include <optional>

class HTLayerScroll {
    using Clock = std::chrono::steady_clock;
    std::optional<Clock::time_point> last_event;
    std::optional<Clock::time_point> last_change;
    double                           accumulated = 0;

  public:
    int step(double delta, Clock::time_point now = Clock::now()) {
        using namespace std::chrono_literals;
        if (!std::isfinite(delta))
            return 0;
        if (last_event && now - *last_event > 300ms)
            accumulated = 0;
        last_event = now;
        accumulated += delta;

        // Touchpads deliver fractions of a wheel notch.
        if (std::abs(accumulated) < 15.)
            return 0;
        const bool forward = accumulated > 0;
        accumulated        = 0;
        if (last_change && now - *last_change < 250ms)
            return 0;
        last_change = now;
        return forward ? 1 : -1;
    }
};
