#include "../overview.hpp"
#include "animation.hpp"
#include "../settings.hpp"
#include "../config_helpers.hpp"

#include <algorithm>
#include <cmath>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/helpers/time/Time.hpp>

using namespace WinviewConfig;
using Winview::configStringOr;
using Winview::trimmedLower;

static EOverviewAnimation parseAnimation(const std::string& name) {
    const auto NAME = trimmedLower(name);

    if (NAME == "none" || NAME == "off" || NAME == "disable" || NAME == "disabled")
        return EOverviewAnimation::NONE;
    if (NAME == "fade")
        return EOverviewAnimation::FADE;
    if (NAME == "stagger" || NAME == "staggered" || NAME == "staggered_fade_scale")
        return EOverviewAnimation::STAGGERED_FADE_SCALE;
    if (NAME == "workspace_zoom" || NAME == "workspace-zoom" || NAME == "expo" ||
        NAME == "hyprexpo")
        return EOverviewAnimation::WORKSPACE_ZOOM;

    return EOverviewAnimation::FADE_SCALE;
}

EOverviewAnimation overviewAnimation() {
    static std::string        previousName;
    static EOverviewAnimation animation = EOverviewAnimation::WORKSPACE_ZOOM;
    const auto                name      = configStringOr(PANIMATION(), PANIMATIONDefault);
    if (name != previousName) {
        previousName = name;
        animation    = parseAnimation(name);
    }
    return animation;
}

bool animationScalesTiles(EOverviewAnimation animation) {
    return animation == EOverviewAnimation::FADE_SCALE ||
        animation == EOverviewAnimation::STAGGERED_FADE_SCALE;
}

static bool animationStaggersTiles(EOverviewAnimation animation) {
    return animation == EOverviewAnimation::STAGGERED_FADE_SCALE;
}

bool animationUsesWorkspaceZoom(EOverviewAnimation animation) {
    return animation == EOverviewAnimation::WORKSPACE_ZOOM;
}

static double workspaceZoomStageRatio() {
    return std::clamp<double>(*PANIMATIONWORKSPACEZOOMSTAGERATIO(), 0.1, 0.9);
}

static double animationDurationMs(bool closing) {
    const double SPEED = std::clamp<double>(*PANIMATIONSPEED(), 0.1, 10.0);
    return static_cast<double>(
               std::max<Config::INTEGER>(0, closing ? *PANIMATIONOUTMS() : *PANIMATIONINMS())) /
        SPEED;
}

static double easeOutCubic(double t) {
    const double u = 1.0 - std::clamp(t, 0.0, 1.0);
    return 1.0 - u * u * u;
}

static double easeInCubic(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t;
}

static double rawProgressForElapsed(double elapsedMs, double durationMs) {
    if (durationMs <= 0.0)
        return 1.0;

    return std::clamp(elapsedMs / durationMs, 0.0, 1.0);
}

static double visibleAmountForElapsed(double elapsedMs, double durationMs, bool closing) {
    if (durationMs <= 0.0)
        return closing ? 0.0 : 1.0;

    const auto T = std::clamp(elapsedMs / durationMs, 0.0, 1.0);
    return closing ? 1.0 - easeInCubic(T) : easeOutCubic(T);
}

static double lerpDouble(double from, double to, double progress) {
    return from + (to - from) * std::clamp(progress, 0.0, 1.0);
}

static CBox lerpBox(const CBox& from, const CBox& to, double progress) {
    return {
        lerpDouble(from.x, to.x, progress),
        lerpDouble(from.y, to.y, progress),
        lerpDouble(from.w, to.w, progress),
        lerpDouble(from.h, to.h, progress),
    };
}

static CBox workspacePanelCellLogical(int index, const SWorkspaceZoomFrame& frame) {
    index         = std::clamp(index, 0, frame.count - 1);
    const int col = index % frame.cols;
    const int row = index / frame.cols;

    return {frame.margin + col * (frame.cellW + frame.gap),
            frame.margin + row * (frame.cellH + frame.gap), frame.cellW, frame.cellH};
}

double CWindowOverview::animationVisibleAmount() const {
    const auto ANIMATION = overviewAnimation();
    if (ANIMATION == EOverviewAnimation::NONE)
        return 1.0;

    const auto DURATION =
        animationDurationMs(closing) + (closing ? maxTileAnimationDelayMs() : 0.0);
    const auto ELAPSED =
        std::chrono::duration<double, std::milli>(frameNow - animationStartedAt).count();

    return visibleAmountForElapsed(ELAPSED, DURATION, closing);
}

double CWindowOverview::tileAnimationVisibleAmount(size_t index) const {
    const auto ANIMATION = overviewAnimation();
    if (ANIMATION == EOverviewAnimation::NONE)
        return 1.0;

    const auto DURATION = animationDurationMs(closing);
    const auto ELAPSED =
        std::chrono::duration<double, std::milli>(frameNow - animationStartedAt).count() -
        tileAnimationDelayMs(index);

    return visibleAmountForElapsed(ELAPSED, DURATION, closing);
}

double CWindowOverview::tileAnimationDelayMs(size_t index) const {
    const auto ANIMATION = overviewAnimation();
    if (!animationStaggersTiles(ANIMATION) || previews.empty())
        return 0.0;

    const auto STAGGER_MS     = std::max<Config::INTEGER>(0, *PANIMATIONSTAGGERMS());
    const auto MAX_STAGGER_MS = std::max<Config::INTEGER>(0, *PANIMATIONSTAGGERMAXMS());
    if (STAGGER_MS <= 0 || MAX_STAGGER_MS <= 0)
        return 0.0;

    const size_t ORDER_INDEX =
        closing ? previews.size() - 1 - std::min(index, previews.size() - 1) : index;
    return std::min<double>(static_cast<double>(ORDER_INDEX) * static_cast<double>(STAGGER_MS),
                            static_cast<double>(MAX_STAGGER_MS));
}

double CWindowOverview::maxTileAnimationDelayMs() const {
    const auto ANIMATION = overviewAnimation();
    if (!animationStaggersTiles(ANIMATION) || previews.empty())
        return 0.0;

    const auto STAGGER_MS     = std::max<Config::INTEGER>(0, *PANIMATIONSTAGGERMS());
    const auto MAX_STAGGER_MS = std::max<Config::INTEGER>(0, *PANIMATIONSTAGGERMAXMS());
    if (STAGGER_MS <= 0 || MAX_STAGGER_MS <= 0)
        return 0.0;

    return std::min<double>(static_cast<double>(previews.size() - 1) *
                                static_cast<double>(STAGGER_MS),
                            static_cast<double>(MAX_STAGGER_MS));
}

int CWindowOverview::workspacePanelIndexForWorkspace(const PHLWORKSPACE& workspace) const {
    if (const auto ID = workspace ? workspace->numberedID() : std::nullopt)
        return std::clamp((int)*ID - 1, 0, std::max(0, workspaceGridCount - 1));

    return std::clamp(workspaceGridCount / 2, 0, std::max(0, workspaceGridCount - 1));
}

SWorkspaceZoomFrame CWindowOverview::prepareWorkspaceZoomFrame() const {
    SWorkspaceZoomFrame frame;
    if (!pMonitor || !animationUsesWorkspaceZoom(overviewAnimation()))
        return frame;

    frame.count    = std::max(1, workspaceGridCount);
    frame.cols     = std::max(1, workspaceGridCols);
    const int rows = std::max(1, workspaceGridRows);

    frame.margin = static_cast<double>(std::max<Config::INTEGER>(0, *PMARGIN()));
    frame.gap    = static_cast<double>(std::max<Config::INTEGER>(0, *PANIMATIONWORKSPACEZOOMGAP()));
    const double areaW = std::max(1.0, pMonitor->m_size.x - frame.margin * 2.0);
    const double areaH = std::max(1.0, pMonitor->m_size.y - frame.margin * 2.0);
    frame.cellW        = std::max(1.0, (areaW - frame.gap * (frame.cols - 1)) / frame.cols);
    frame.cellH        = std::max(1.0, (areaH - frame.gap * (rows - 1)) / rows);

    const auto DURATION = animationDurationMs(closing);
    const auto ELAPSED =
        std::chrono::duration<double, std::milli>(frameNow - animationStartedAt).count();
    const auto RAW   = rawProgressForElapsed(ELAPSED, DURATION);
    const auto SPLIT = workspaceZoomStageRatio();

    const auto START_WORKSPACE =
        initialFocusedWorkspace ? initialFocusedWorkspace : pMonitor->m_activeWorkspace;
    const auto START_CELL =
        workspacePanelCellLogical(workspacePanelIndexForWorkspace(START_WORKSPACE), frame);
    const double startScaleX = pMonitor->m_size.x / std::max(1.0, START_CELL.w);
    const double startScaleY = pMonitor->m_size.y / std::max(1.0, START_CELL.h);
    const double startX      = -START_CELL.x * startScaleX;
    const double startY      = -START_CELL.y * startScaleY;

    if (closing) {
        const auto GATHER_DURATION = 1.0 - SPLIT;
        if (RAW <= GATHER_DURATION) {
            frame.inCameraStage = false;
            frame.stageProgress = easeInCubic(RAW / GATHER_DURATION);
        } else {
            frame.inCameraStage         = true;
            const double cameraProgress = 1.0 - easeInCubic((RAW - GATHER_DURATION) / SPLIT);
            frame.cameraScaleX          = lerpDouble(startScaleX, 1.0, cameraProgress);
            frame.cameraScaleY          = lerpDouble(startScaleY, 1.0, cameraProgress);
            frame.cameraOffsetX         = lerpDouble(startX, 0.0, cameraProgress);
            frame.cameraOffsetY         = lerpDouble(startY, 0.0, cameraProgress);
        }
    } else if (RAW <= SPLIT) {
        frame.inCameraStage         = true;
        const double cameraProgress = easeOutCubic(RAW / SPLIT);
        frame.cameraScaleX          = lerpDouble(startScaleX, 1.0, cameraProgress);
        frame.cameraScaleY          = lerpDouble(startScaleY, 1.0, cameraProgress);
        frame.cameraOffsetX         = lerpDouble(startX, 0.0, cameraProgress);
        frame.cameraOffsetY         = lerpDouble(startY, 0.0, cameraProgress);
    } else {
        frame.inCameraStage = false;
        frame.stageProgress = easeOutCubic((RAW - SPLIT) / (1.0 - SPLIT));
    }

    frame.valid = true;
    return frame;
}

CBox CWindowOverview::workspacePanelBoxForPreview(const SWindowPreview&      preview,
                                                  const SWorkspaceZoomFrame& frame) const {
    if (!preview.window || !pMonitor)
        return {};

    const auto SOURCE_MONITOR =
        preview.window->m_monitor.lock() ? preview.window->m_monitor.lock() : pMonitor.lock();
    if (!SOURCE_MONITOR)
        return preview.tileLogical;

    const auto panelIndex = workspacePanelIndexForWorkspace(preview.window->m_workspace);
    const auto CELL       = workspacePanelCellLogical(panelIndex, frame);
    const auto WIN_POS    = preview.window->positionAnimation()->value();
    const auto WIN_SIZE   = preview.window->sizeAnimation()->value();
    const auto MONITOR_W  = std::max(1.0, SOURCE_MONITOR->m_size.x);
    const auto MONITOR_H  = std::max(1.0, SOURCE_MONITOR->m_size.y);
    const auto LOCAL_X    = (WIN_POS.x - SOURCE_MONITOR->m_position.x) / MONITOR_W;
    const auto LOCAL_Y    = (WIN_POS.y - SOURCE_MONITOR->m_position.y) / MONITOR_H;
    const auto LOCAL_W    = WIN_SIZE.x / MONITOR_W;
    const auto LOCAL_H    = WIN_SIZE.y / MONITOR_H;

    return {
        CELL.x + LOCAL_X * CELL.w,
        CELL.y + LOCAL_Y * CELL.h,
        std::max(1.0, LOCAL_W * CELL.w),
        std::max(1.0, LOCAL_H * CELL.h),
    };
}

CBox CWindowOverview::animatedTileLogicalBox(size_t                     index,
                                             const SWorkspaceZoomFrame& zoomFrame) const {
    if (index >= previews.size())
        return {};

    if (!zoomFrame.valid)
        return filterTransitionTileLogicalBox(previews[index]);

    const auto& PREVIEW = previews[index];
    const auto  PANEL   = workspacePanelBoxForPreview(PREVIEW, zoomFrame);

    if (zoomFrame.inCameraStage) {
        return {
            PANEL.x * zoomFrame.cameraScaleX + zoomFrame.cameraOffsetX,
            PANEL.y * zoomFrame.cameraScaleY + zoomFrame.cameraOffsetY,
            PANEL.w * zoomFrame.cameraScaleX,
            PANEL.h * zoomFrame.cameraScaleY,
        };
    }

    const auto FINAL = filterTransitionTileLogicalBox(PREVIEW);
    return closing ? lerpBox(FINAL, PANEL, zoomFrame.stageProgress) :
                     lerpBox(PANEL, FINAL, zoomFrame.stageProgress);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
double CWindowOverview::animatedTileTextureAlpha(size_t index, double progress) const {
    if (index >= previews.size())
        return 0.0;

    if (!animationUsesWorkspaceZoom(overviewAnimation()))
        return progress;

    return 1.0;
}

CBox CWindowOverview::filterTransitionTileLogicalBox(const SWindowPreview& preview) const {
    if (closing || !filterAnimating)
        return preview.tileLogical;

    return lerpBox(preview.filterStartLogical, preview.tileLogical,
                   filterTransitionVisibleAmount());
}

double CWindowOverview::filterTransitionVisibleAmount() const {
    if (!filterAnimating)
        return 1.0;

    const double DURATION =
        static_cast<double>(std::max<Config::INTEGER>(0, *PFILTERANIMATIONMS()));
    if (DURATION <= 0.0)
        return 1.0;

    const auto ELAPSED =
        std::chrono::duration<double, std::milli>(frameNow - filterAnimationStartedAt).count();
    return easeOutCubic(ELAPSED / DURATION);
}

bool CWindowOverview::animationComplete(std::chrono::steady_clock::time_point now) const {
    const auto ANIMATION = overviewAnimation();
    if (ANIMATION == EOverviewAnimation::NONE)
        return true;

    const auto DURATION = animationDurationMs(closing);
    if (DURATION <= 0.0)
        return true;

    const auto ELAPSED =
        std::chrono::duration<double, std::milli>(now - animationStartedAt).count();
    const auto TOTAL_TIME_MS = DURATION + maxTileAnimationDelayMs();
    return ELAPSED >= TOTAL_TIME_MS;
}

bool CWindowOverview::shouldFinishClose(std::chrono::steady_clock::time_point now) const {
    return closing && animationComplete(now);
}

bool CWindowOverview::isAnimating() const {
    return !animationComplete(frameNow) ||
        (filterAnimating && filterTransitionVisibleAmount() < 1.0);
}
