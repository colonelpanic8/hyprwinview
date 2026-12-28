#include "workspace/layout/geometry.hpp"

#include <cmath>
#include <iostream>

using namespace HTGeometry;

int main() {
    for (const auto size : {Vector2D{1920, 1080}, Vector2D{800, 1280}}) {
        for (bool aspect : {false, true}) {
            const auto grid    = GridMetrics::opened(size, 3, 2, 10., aspect);
            const auto last    = grid.box_for(2, 1);
            const auto padding = size - last.pos() - last.size();
            if (padding.distanceSq(grid.origin) > 1e-8 || grid.origin.x < 9.99 ||
                grid.origin.y < grid.gaps.y - 1e-8 ||
                std::abs(last.w / last.h - size.x / size.y) > 1e-8) {
                std::cerr << "Grid is skewed or off-center on a non-square output\n";
                return 1;
            }
        }
    }
    const auto small = GridMetrics::opened({640, 360}, 4, 4, 200., false);
    if (small.gaps != Vector2D{} || small.tile != Vector2D{160, 90} ||
        !GridMetrics::opened({0, 0}, 2, 3, 0, true).box_for(0, 0).empty()) {
        std::cerr << "Oversized gaps and unavailable monitors must not produce invalid tiles\n";
        return 1;
    }

    if (swipe_delta({75, -150}, 300, {1920, 1080}) != Vector2D{480, -540} ||
        swipe_delta({75, -150}, 300, {800, 1280}) != Vector2D{200, -640}) {
        std::cerr << "Swipe distance must use each axis independently\n";
        return 1;
    }
    if (drag_scale(0.25, 800, 640) * 640 != 200 || drag_scale(1, 800, 640) * 640 != 800 ||
        drag_scale(0.25, 800, 0) != 0.25 || drag_scale(0.25, 0, 640) != 0.25) {
        std::cerr << "Dragged preview and drop should preserve the tiled width\n";
        return 1;
    }

    const CBox       portrait_tile{20, 40, 250, 400};
    const Vector2D   origin{-800, -120};
    constexpr double output_scale   = 1.25;
    constexpr double oriented_width = 800;

    const auto       global_box = tile_to_global(portrait_tile, origin, output_scale);
    if (global_box.pos() != Vector2D{-784, -88} || global_box.size() != Vector2D{200, 320}) {
        std::cerr << "Incorrect tile bounds on a scaled portrait output\n";
        return 1;
    }

    const Vector2D window_point{523, 978};
    const auto     pointer =
        workspace_to_global(window_point, portrait_tile, origin, output_scale, oriented_width);
    const auto result =
        global_to_workspace(pointer, portrait_tile, origin, output_scale, oriented_width);
    if (!global_box.containsPoint(pointer) || std::abs(result.x - window_point.x) > 1e-8 ||
        std::abs(result.y - window_point.y) > 1e-8) {
        std::cerr << "The workspace coordinate did not round trip through the preview\n";
        return 1;
    }
}
