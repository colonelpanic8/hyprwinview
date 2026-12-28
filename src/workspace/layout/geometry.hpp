#pragma once

#include <algorithm>
#include <cmath>
#include <hyprutils/math/Box.hpp>

namespace HTGeometry {
    using Hyprutils::Math::CBox;
    using Hyprutils::Math::Vector2D;

    struct GridMetrics {
        Vector2D           origin;
        Vector2D           tile;
        Vector2D           gaps;

        static GridMetrics opened(Vector2D size, int cols, int rows, double gap, bool use_aspect) {
            if (size.x < 1 || size.y < 1 || cols < 1 || rows < 1)
                return {};

            Vector2D gaps{gap, use_aspect ? gap * size.y / size.x : gap};
            if (!std::isfinite(gap) || gap < 0 || gaps.x * (cols + 1) >= size.x ||
                gaps.y * (rows + 1) >= size.y)
                gaps = {};

            const auto scale  = std::min((size.x - gaps.x * (cols + 1)) / (size.x * cols),
                                         (size.y - gaps.y * (rows + 1)) / (size.y * rows));
            const auto tile   = size * scale;
            const auto extent = tile * Vector2D{cols, rows} + gaps * Vector2D{cols - 1, rows - 1};
            return {(size - extent) / 2., tile, gaps};
        }

        CBox box_for(int x, int y) const {
            return {origin + Vector2D{x, y} * (tile + gaps), tile};
        }
    };

    inline Vector2D swipe_delta(Vector2D delta, double distance, Vector2D workspace_size) {
        return delta / distance * workspace_size;
    }

    inline float drag_scale(float layout_scale, double tiled_width, double current_width) {
        if (tiled_width <= 0 || current_width <= 0)
            return layout_scale;
        return layout_scale * tiled_width / current_width;
    }

    // Layout tiles are in output-oriented pixels. The cursor and monitor
    // origin are in global logical coordinates.
    inline CBox tile_to_global(const CBox& tile, Vector2D monitor_origin, double output_scale) {
        return {monitor_origin + tile.pos() / output_scale, tile.size() / output_scale};
    }

    inline Vector2D global_to_workspace(Vector2D point, const CBox& tile, Vector2D monitor_origin,
                                        double output_scale, double oriented_width) {
        const double tile_scale = tile.w / oriented_width;
        return ((point - monitor_origin) * output_scale - tile.pos()) / (output_scale * tile_scale);
    }

    inline Vector2D workspace_to_global(Vector2D point, const CBox& tile, Vector2D monitor_origin,
                                        double output_scale, double oriented_width) {
        const double tile_scale = tile.w / oriented_width;
        return monitor_origin + tile.pos() / output_scale + point * tile_scale;
    }
} // namespace HTGeometry
