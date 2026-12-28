#ifndef HYPRWINVIEW_OVERVIEW_SCROLL_HPP
#define HYPRWINVIEW_OVERVIEW_SCROLL_HPP

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

namespace Winview {
    class CScrollStepper {
      public:
        using Clock = std::chrono::steady_clock;

        static constexpr double                    STEP_THRESHOLD = 15.0;
        static constexpr std::chrono::milliseconds RESET_AFTER{300};

        int step(double delta, Clock::time_point now = Clock::now()) {
            if (!std::isfinite(delta) || delta == 0.0)
                return 0;

            const bool stale = lastEvent && now - *lastEvent > RESET_AFTER;
            const bool reversed =
                (accumulated > 0.0 && delta < 0.0) || (accumulated < 0.0 && delta > 0.0);
            if (stale || reversed)
                accumulated = 0.0;

            lastEvent = now;
            accumulated += delta;

            const double rawSteps = std::trunc(accumulated / STEP_THRESHOLD);
            if (rawSteps == 0.0)
                return 0;

            accumulated -= rawSteps * STEP_THRESHOLD;
            return static_cast<int>(std::clamp(rawSteps, -1000.0, 1000.0));
        }

        void reset() {
            lastEvent.reset();
            accumulated = 0.0;
        }

      private:
        std::optional<Clock::time_point> lastEvent;
        double                           accumulated = 0.0;
    };

    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    inline int wrapIndex(int current, int delta, int count) {
        if (count <= 0)
            return -1;
        const int base = current >= 0 && current < count ? current : 0;
        return ((base + delta) % count + count) % count;
    }
}

#endif
