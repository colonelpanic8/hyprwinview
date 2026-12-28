#pragma once

#include <hyprutils/math/Box.hpp>

namespace HTGeometry {
using Hyprutils::Math::CBox;
using Hyprutils::Math::Vector2D;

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

inline Vector2D global_to_workspace(
    Vector2D point,
    const CBox& tile,
    Vector2D monitor_origin,
    double output_scale,
    double oriented_width
) {
    const double tile_scale = tile.w / oriented_width;
    return ((point - monitor_origin) * output_scale - tile.pos()) / (output_scale * tile_scale);
}

inline Vector2D workspace_to_global(
    Vector2D point,
    const CBox& tile,
    Vector2D monitor_origin,
    double output_scale,
    double oriented_width
) {
    const double tile_scale = tile.w / oriented_width;
    return monitor_origin + tile.pos() / output_scale + point * tile_scale;
}
} // namespace HTGeometry
