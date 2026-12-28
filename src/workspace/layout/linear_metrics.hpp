#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

struct HTLinearMetrics {
    double                 height     = 0;
    double                 gap        = 0;
    double                 tile_width = 0;
    double                 min_scroll = 0;

    static HTLinearMetrics calculate(double width, double height, double scale,
                                     double configured_height, double configured_gap, size_t count,
                                     bool auto_fit) {
        if (width < 1 || height < 1 || scale <= 0)
            return {};

        const auto requested = configured_height * scale;
        double     strip = std::isfinite(requested) ? std::clamp(requested, 1., height) : height;
        double     gap   = configured_gap * scale;
        if (!std::isfinite(gap) || gap < 0 || gap * 2 >= strip)
            gap = 0;

        if (auto_fit && count > 0) {
            const double available = width - (count + 1) * gap;
            // Beyond the minimum readable thumbnail size the strip scrolls again.
            const double minimum = std::min(strip, 48 * scale + gap * 2);
            strip = std::clamp(available / count * height / width + gap * 2, minimum, strip);
        }
        const double tile_width = (strip - gap * 2) * width / height;
        const double overflow   = count * (tile_width + gap) + gap - width;
        return {strip, gap, tile_width, overflow > 0.5 ? -overflow : 0.};
    }

    double scroll(double offset) const {
        return std::clamp(offset, min_scroll, 0.);
    }

    double y(double output_height, double progress, bool top) const {
        return top ? (progress - 1) * height : output_height - progress * height;
    }
};
