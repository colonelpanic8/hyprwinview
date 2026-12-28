#ifndef HYPRWINVIEW_OVERVIEW_ANIMATION_HPP
#define HYPRWINVIEW_OVERVIEW_ANIMATION_HPP

#include <cstdint>

enum class EOverviewAnimation : uint8_t {
    NONE,
    FADE,
    FADE_SCALE,
    STAGGERED_FADE_SCALE,
    WORKSPACE_ZOOM,
};

struct SWorkspaceZoomFrame {
    double margin        = 0.0;
    double gap           = 0.0;
    double cellW         = 1.0;
    double cellH         = 1.0;
    int    count         = 1;
    int    cols          = 1;
    double cameraScaleX  = 1.0;
    double cameraScaleY  = 1.0;
    double cameraOffsetX = 0.0;
    double cameraOffsetY = 0.0;
    double stageProgress = 1.0;
    bool   inCameraStage = false;
    bool   valid         = false;
};

EOverviewAnimation overviewAnimation();
bool               animationScalesTiles(EOverviewAnimation animation);
bool               animationUsesWorkspaceZoom(EOverviewAnimation animation);

#endif
