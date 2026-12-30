#include "overview.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#define private   public
#define protected public
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/pointer/PointerController.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#undef private
#undef protected

#include <xkbcommon/xkbcommon.h>

#include "app_icon.hpp"
#include "audio/indicator.hpp"
#include "globals.hpp"
#include "settings.hpp"
#include "config_helpers.hpp"
#include "overview/animation.hpp"
#include "overview/filter.hpp"
#include "overview/labels.hpp"
#include "overview/text.hpp"
#include "winview_pass_element.hpp"
#include "workspace/render.hpp"

using namespace WinviewConfig;
using Winview::configStringOr;
using Winview::trimmedLower;

static std::string_view windowTitleView(const PHLWINDOW& window) {
    if (!window)
        return {};

    const auto& title = window->metadata().title();
    if (!title.empty())
        return title;

    return window->metadata().initialTitle();
}

static std::string_view windowClassView(const PHLWINDOW& window) {
    if (!window)
        return {};

    const auto& appID = window->metadata().appID();
    if (!appID.empty())
        return appID;

    return window->metadata().initialAppID();
}

static std::string searchableWindowText(const PHLWINDOW& window) {
    if (!window)
        return "";

    const auto  TITLE         = windowTitleView(window);
    const auto  CLASS         = windowClassView(window);
    const auto& INITIAL_TITLE = window->metadata().initialTitle();
    const auto& INITIAL_CLASS = window->metadata().initialAppID();
    const auto& APP_NAME      = appNameForWindow(window);

    std::string combined;
    combined.reserve(TITLE.size() + CLASS.size() + INITIAL_TITLE.size() + INITIAL_CLASS.size() +
                     APP_NAME.size() + 4);
    combined.append(TITLE);
    combined.push_back(' ');
    combined.append(CLASS);
    combined.push_back(' ');
    combined.append(INITIAL_TITLE);
    combined.push_back(' ');
    combined.append(INITIAL_CLASS);
    combined.push_back(' ');
    combined.append(APP_NAME);
    return Winview::lowercase(combined);
}

static int workspaceGridColsForCount(int count) {
    return std::max(1, (int)std::ceil(std::sqrt(std::max(1, count))));
}

static int workspaceGridRowsForCount(int count, int cols) {
    return std::max(1, (int)std::ceil((double)std::max(1, count) / std::max(1, cols)));
}

static CBox scaleBoxFromCenter(const CBox& box, double scale) {
    const auto CENTER = box.middle();
    const auto W      = box.w * scale;
    const auto H      = box.h * scale;

    return {CENTER.x - W / 2.0, CENTER.y - H / 2.0, W, H};
}

static CHyprColor multiplyAlpha(const CHyprColor& color, double alpha) {
    return color.modifyA(static_cast<float>(color.a * std::clamp(alpha, 0.0, 1.0)));
}

static CHyprColor activeBackgroundColor() {
    return CHyprColor(static_cast<uint64_t>(*PBACKGROUND()));
}

static Vector2D iconAnchorFromPosition(const std::string& position) {
    auto   anchor = Vector2D{1.0, 1.0};
    auto   value  = Winview::lowercase(position);
    size_t start  = 0;
    bool   hasX   = false;
    bool   hasY   = false;
    bool   center = false;

    while (start < value.size()) {
        const auto END = value.find_first_of(" ,", start);
        const auto TOKEN =
            value.substr(start, END == std::string::npos ? std::string::npos : END - start);

        if (TOKEN == "left") {
            anchor.x = 0.0;
            hasX     = true;
        } else if (TOKEN == "right") {
            anchor.x = 1.0;
            hasX     = true;
        } else if (TOKEN == "top") {
            anchor.y = 0.0;
            hasY     = true;
        } else if (TOKEN == "bottom") {
            anchor.y = 1.0;
            hasY     = true;
        } else if (TOKEN == "center" || TOKEN == "middle")
            center = true;

        if (END == std::string::npos)
            break;

        start = value.find_first_not_of(" ,", END);
        if (start == std::string::npos)
            break;
    }

    if (center || (hasY && !hasX))
        anchor.x = hasX ? anchor.x : 0.5;

    if (center || (hasX && !hasY))
        anchor.y = hasY ? anchor.y : 0.5;

    return anchor;
}

static double anchorOverride(double configured, double fallback) {
    return configured >= 0.0 ? std::clamp(configured, 0.0, 1.0) : fallback;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
static double edgeSignedMargin(double anchor, double absolute, double relative, double extent) {
    if (anchor < 0.5)
        return absolute + relative * extent;
    if (anchor > 0.5)
        return -(absolute + relative * extent);
    return 0.0;
}

static Vector2D configuredIconAnchor() {
    static std::string previousPosition;
    static Vector2D    cachedAnchor{1.0, 1.0};
    const auto         position = configStringOr(PAPPICONPOSITION(), "bottom right");
    if (position != previousPosition) {
        previousPosition = position;
        cachedAnchor     = iconAnchorFromPosition(position);
    }
    return cachedAnchor;
}

struct SAppIconStyle {
    int        size   = static_cast<int>(std::max<Config::INTEGER>(1, *PAPPICONSIZE()));
    Vector2D   anchor = configuredIconAnchor();
    Vector2D   margin{static_cast<double>(*PAPPICONMARGINX()),
                    static_cast<double>(*PAPPICONMARGINY())};
    Vector2D   relativeMargin{*PAPPICONMARGINRELX(), *PAPPICONMARGINRELY()};
    Vector2D   offset{static_cast<double>(*PAPPICONOFFSETX()),
                    static_cast<double>(*PAPPICONOFFSETY())};
    CHyprColor backplate{static_cast<uint64_t>(*PAPPICONBACKPLATE())};
    int        padding;
    int        pixelSize;

    explicit SAppIconStyle(double scale) :
        padding(std::max(0,
                         (int)std::round(static_cast<double>(std::max<Config::INTEGER>(
                                             0, *PAPPICONBACKPLATEPADDING())) *
                                         scale))),
        pixelSize(appIconPixelSize(scale)) {
        anchor.x = anchorOverride(*PAPPICONANCHORX(), anchor.x);
        anchor.y = anchorOverride(*PAPPICONANCHORY(), anchor.y);
    }

    CBox boxForTile(const CBox& tileLogical, double scale) const {
        const double xMargin =
            edgeSignedMargin(anchor.x, margin.x, relativeMargin.x, tileLogical.w);
        const double yMargin =
            edgeSignedMargin(anchor.y, margin.y, relativeMargin.y, tileLogical.h);
        const double x =
            tileLogical.x + anchor.x * std::max(0.0, tileLogical.w - size) + xMargin + offset.x;
        const double y =
            tileLogical.y + anchor.y * std::max(0.0, tileLogical.h - size) + yMargin + offset.y;
        return CBox{x, y, (double)size, (double)size}.scale(scale).round();
    }
};

static bool previewableWindow(const PHLWINDOW& window) {
    if (!window || !window->mapped() || window->isHidden() || !window->m_workspace)
        return false;

    const auto SIZE = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
    return SIZE.x > 1 && SIZE.y > 1 && window->m_realSize->value().x > 1 &&
        window->m_realSize->value().y > 1;
}

static bool minimizedWorkspace(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return false;

    const auto& NAME = workspace->addressableName();
    return NAME == "special:minimized" || NAME == "minimized" ||
        (workspace->type() == Workspace::eWorkspaceType::SPECIAL &&
         NAME.find("minimized") != std::string::npos);
}

static bool scratchpadWorkspace(const PHLWORKSPACE& workspace) {
    if (!workspace)
        return false;

    const auto& NAME = workspace->addressableName();
    return NAME == "special:NSP" || NAME == "NSP" || NAME.starts_with("scratch-hidden-");
}

static bool recoverableWindow(const PHLWINDOW& window) {
    if (!window)
        return false;

    return minimizedWorkspace(window->m_workspace) || scratchpadWorkspace(window->m_workspace);
}

CWindowOverview::CWindowOverview(const PHLMONITOR& monitor, SWindowOverviewOptions options_) :
    pMonitor(monitor), options(options_) {
    animationStartedAt       = Time::steadyNow();
    filterAnimationStartedAt = animationStartedAt;
    frameNow                 = animationStartedAt;
    filterMode               = options.startInFilterMode;
    initialFocusedWindow     = Desktop::focusState()->window();
    initialFocusedWorkspace  = initialFocusedWindow && initialFocusedWindow->m_workspace ?
         initialFocusedWindow->m_workspace :
         (pMonitor ? pMonitor->m_activeWorkspace : nullptr);

    collectWindows();
    rebuildVisiblePreviews(false);

    if (pMonitor)
        lastMousePosLocal = g_pInputManager->getMouseCoordsInternal() - pMonitor->m_position;
    selectedIndex = hoveredIndex();
    if (selectedIndex < 0 && !previews.empty())
        selectedIndex = 0;

    auto onCursorMove = [this](Event::SCallbackInfo& info) {
        if (closing) {
            info.cancelled = true;
            return;
        }

        info.cancelled = true;
        if (!pMonitor)
            return;

        lastMousePosLocal  = g_pInputManager->getMouseCoordsInternal() - pMonitor->m_position;
        const auto HOVERED = hoveredIndex();
        if (HOVERED >= 0)
            selectedIndex = HOVERED;
        damage();
    };

    mouseMoveHook = Event::bus()->m_events.input.mouse.move.listen(
        [onCursorMove](Vector2D, Event::SCallbackInfo& info) { onCursorMove(info); });
    touchMoveHook = Event::bus()->m_events.input.touch.motion.listen(
        [onCursorMove](const ITouch::SMotionEvent&, Event::SCallbackInfo& info) {
            onCursorMove(info);
        });
    touchDownHook = Event::bus()->m_events.input.touch.down.listen(
        [this](const ITouch::SDownEvent& event, Event::SCallbackInfo& info) {
            info.cancelled = true;
            if (!pMonitor)
                return;
            selectAt(pMonitor->m_position + event.pos * pMonitor->m_size);
        });

    mouseAxisHook = Event::bus()->m_events.input.mouse.axis.listen(
        [this](const IPointer::SAxisEvent& event, Event::SCallbackInfo& info) {
            info.cancelled = true;
            if (closing || event.axis != WL_POINTER_AXIS_VERTICAL_SCROLL)
                return;
            const int STEPS = scrollStepper.step(event.delta);
            if (STEPS != 0)
                stepSelection(STEPS);
        });

    auto refreshWindows = [this] {
        windowsDirty = true;
        damage();
    };
    auto refreshTitles = [this] {
        titlesDirty = true;
        damage();
    };
    auto& events = Event::bus()->m_events;
    windowChangeHooks.push_back(events.window.open.listen(refreshWindows));
    windowChangeHooks.push_back(events.window.close.listen(refreshWindows));
    windowChangeHooks.push_back(events.window.title.listen(refreshTitles));
    windowChangeHooks.push_back(events.window.class_.listen(refreshWindows));
    windowChangeHooks.push_back(events.window.moveToWorkspace.listen(refreshWindows));
    windowChangeHooks.push_back(events.monitor.layoutChanged.listen(refreshWindows));

    Pointer::Cursor::overrideController->setOverride("left_ptr",
                                                     Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
    cursorOverrideSet = true;

    captureClientKeys();
    damage();
}

CWindowOverview::~CWindowOverview() {
    if (cursorOverrideSet)
        Pointer::Cursor::overrideController->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);

    if (keyRepeatTimer && g_pEventLoopManager)
        g_pEventLoopManager->removeTimer(keyRepeatTimer);

    allPreviews.clear();
    previews.clear();
    exitingPreviews.clear();
    framePreviews.clear();
}

void CWindowOverview::collectWindows() {
    allPreviews.clear();

    const auto  CURRENT_WORKSPACE = pMonitor ? pMonitor->m_activeWorkspace : nullptr;

    const auto& WINDOWS = Desktop::windowState()->windows();
    for (auto it = WINDOWS.rbegin(); it != WINDOWS.rend(); ++it) {
        const auto& window = *it;
        if (!previewableWindow(window))
            continue;

        if (!options.includeCurrentWorkspace && CURRENT_WORKSPACE &&
            window->m_workspace == CURRENT_WORKSPACE)
            continue;

        allPreviews.push_back({
            .window         = window,
            .searchableText = searchableWindowText(window),
        });
    }

    std::ranges::reverse(allPreviews);
    applyWindowOrdering(allPreviews);
    updateWorkspaceGrid();
}

void CWindowOverview::refreshWindowTitles() {
    for (auto& preview : allPreviews)
        preview.searchableText = searchableWindowText(preview.window);

    if (filterQuery.empty())
        return;

    const auto TOKENS         = Winview::queryTokens(filterQuery);
    size_t     matchIndex     = 0;
    bool       matchesChanged = false;
    for (const auto& preview : allPreviews) {
        if (!TOKENS.empty() && !Winview::matchesQuery(preview.searchableText, TOKENS))
            continue;
        if (matchIndex >= previews.size() || previews[matchIndex].window != preview.window) {
            matchesChanged = true;
            break;
        }
        ++matchIndex;
    }
    if (!matchesChanged && matchIndex != previews.size())
        matchesChanged = true;

    if (!matchesChanged)
        return;

    rebuildVisiblePreviews(filterAnimating, false);
}

void CWindowOverview::updateWorkspaceGrid() {
    int workspaceCount = 1;

    for (const auto& workspace : State::workspaceState()->workspaces()) {
        const auto ID = workspace ? workspace->numberedID() : std::nullopt;
        if (!ID)
            continue;

        workspaceCount = std::max(workspaceCount, (int)*ID);
    }

    for (const auto& preview : allPreviews) {
        const auto ID = preview.window && preview.window->m_workspace ?
            preview.window->m_workspace->numberedID() :
            std::nullopt;
        if (!ID)
            continue;

        workspaceCount = std::max(workspaceCount, (int)*ID);
    }

    workspaceGridCount = workspaceCount;
    workspaceGridCols  = workspaceGridColsForCount(workspaceGridCount);
    workspaceGridRows  = workspaceGridRowsForCount(workspaceGridCount, workspaceGridCols);
}

void CWindowOverview::rebuildVisiblePreviews(bool animate, bool snapMouseToSelection) {
    auto OLD_PREVIEWS = previews;
    if (filterAnimating) {
        frameNow = Time::steadyNow();
        for (auto& preview : OLD_PREVIEWS)
            preview.tileLogical = filterTransitionTileLogicalBox(preview);
    }

    const auto OLD_SELECTED = selectedIndex >= 0 && selectedIndex < (int)previews.size() ?
        previews[selectedIndex].window :
        PHLWINDOW{};

    const auto TOKENS = Winview::queryTokens(filterQuery);
    previews.clear();
    for (const auto& preview : allPreviews) {
        if (TOKENS.empty() || Winview::matchesQuery(preview.searchableText, TOKENS))
            previews.push_back(preview);
    }

    updateLayout();

    if (animate) {
        exitingPreviews.clear();

        for (const auto& oldPreview : OLD_PREVIEWS) {
            const bool STILL_VISIBLE = std::ranges::any_of(
                previews, [&oldPreview](const auto& p) { return p.window == oldPreview.window; });
            if (!STILL_VISIBLE) {
                auto exiting               = oldPreview;
                exiting.filterStartLogical = oldPreview.tileLogical;
                exitingPreviews.push_back(std::move(exiting));
            }
        }

        for (auto& preview : previews) {
            const auto OLD = std::ranges::find_if(
                OLD_PREVIEWS, [&preview](const auto& old) { return old.window == preview.window; });
            preview.filterStartLogical =
                OLD != OLD_PREVIEWS.end() ? OLD->tileLogical : preview.tileLogical;
        }

        filterAnimating          = true;
        filterAnimationStartedAt = Time::steadyNow();
        frameNow                 = filterAnimationStartedAt;
    } else {
        exitingPreviews.clear();
        filterAnimating = false;
        for (auto& preview : previews)
            preview.filterStartLogical = preview.tileLogical;
    }

    selectedIndex = -1;
    if (OLD_SELECTED) {
        for (size_t i = 0; i < previews.size(); ++i) {
            if (previews[i].window == OLD_SELECTED) {
                selectedIndex = static_cast<int>(i);
                break;
            }
        }
    }

    if (selectedIndex < 0 && !previews.empty())
        selectedIndex = 0;

    const auto NEW_SELECTED     = selectedIndex >= 0 && selectedIndex < (int)previews.size() ?
            previews[selectedIndex].window :
            PHLWINDOW{};
    const bool selectionChanged = NEW_SELECTED != OLD_SELECTED;

    if (selectedIndex >= 0 && (snapMouseToSelection || selectionChanged))
        lastMousePosLocal = previews[selectedIndex].tileLogical.middle();
}

void CWindowOverview::updateLayout() {
    if (!pMonitor || previews.empty()) {
        gridCols = 1;
        return;
    }

    const double count  = static_cast<double>(previews.size());
    const double aspect = std::max(0.1, pMonitor->m_size.x / std::max(1.0, pMonitor->m_size.y));
    int          cols   = std::max(1, (int)std::ceil(std::sqrt(count * aspect)));
    int          rows   = std::max(1, (int)std::ceil(count / cols));

    while (cols > 1 && (cols - 1) * rows >= (int)previews.size())
        cols--;

    rows     = std::max(1, (int)std::ceil(count / cols));
    gridCols = cols;

    const double margin = static_cast<double>(std::max<Config::INTEGER>(0, *PMARGIN()));
    const double gap    = static_cast<double>(std::max<Config::INTEGER>(0, *PGAP()));
    const double areaW  = std::max(1.0, pMonitor->m_size.x - margin * 2.0);
    const double areaH  = std::max(1.0, pMonitor->m_size.y - margin * 2.0);
    const double cellW  = (areaW - gap * (cols - 1)) / cols;
    const double cellH  = (areaH - gap * (rows - 1)) / rows;

    for (size_t i = 0; i < previews.size(); ++i) {
        auto&        preview = previews[i];
        const auto   cell    = visualCellForPreviewIndex((int)i);
        const double row     = cell.first;
        const double col     = cell.second;
        const auto   winSize = preview.window->m_realSize->value();
        const double scale =
            std::min(cellW / std::max(1.0, winSize.x), cellH / std::max(1.0, winSize.y));
        const double w = std::max(1.0, winSize.x * scale);
        const double h = std::max(1.0, winSize.y * scale);
        const double x = margin + col * (cellW + gap) + (cellW - w) / 2.0;
        const double y = margin + row * (cellH + gap) + (cellH - h) / 2.0;

        preview.tileLogical = {x, y, w, h};
    }
}

int CWindowOverview::hoveredIndex() const {
    for (size_t i = 0; i < previews.size(); ++i) {
        if (previews[i].tileLogical.containsPoint(lastMousePosLocal))
            return static_cast<int>(i);
    }

    return -1;
}

void CWindowOverview::render(Render::CRenderContext&               ctx,
                             std::chrono::steady_clock::time_point now) {
    frameNow = now;

    if (shouldFinishClose(now) || !pMonitor)
        return;

    if (const auto GENERATION = appNameGeneration(); GENERATION != appNamesSeen) {
        appNamesSeen = GENERATION;
        titlesDirty  = true;
    }

    if (windowsDirty && !closing) {
        windowsDirty = false;
        titlesDirty  = false;
        collectWindows();
        rebuildVisiblePreviews(false);
    } else if (titlesDirty && !closing) {
        titlesDirty = false;
        refreshWindowTitles();
    }

    const double SCALE      = pMonitor->m_scale;
    const auto   ANIMATION  = overviewAnimation();
    const auto   VISIBLE    = animationVisibleAmount();
    const auto   BASE_SCALE = std::clamp<double>(*PANIMATIONSCALE(), 0.01, 1.0);
    const bool   SETTLED    = !closing && animationComplete(now);
    const auto   ZOOM_FRAME = !SETTLED && animationUsesWorkspaceZoom(ANIMATION) ?
          prepareWorkspaceZoomFrame() :
          SWorkspaceZoomFrame{};

    framePreviews.clear();
    framePreviews.reserve(exitingPreviews.size() + previews.size());

    const auto FILTER_PROGRESS = filterTransitionVisibleAmount();
    for (auto& preview : exitingPreviews) {
        const auto EXIT_VISIBLE = VISIBLE * (1.0 - FILTER_PROGRESS);
        if (EXIT_VISIBLE <= 0.0 || !previewableWindow(preview.window))
            continue;

        CBox tilePx = scaleBoxFromCenter(preview.tileLogical, 0.96 + 0.04 * EXIT_VISIBLE)
                          .scale(SCALE)
                          .round();
        framePreviews.push_back({preview.window, tilePx, EXIT_VISIBLE, EXIT_VISIBLE, false,
                                 preview.tileLogical.w * SCALE});
    }

    for (size_t i = 0; i < previews.size(); ++i) {
        auto& preview = previews[i];
        if (!previewableWindow(preview.window))
            continue;

        const auto TILE_VISIBLE = SETTLED ? 1.0 : tileAnimationVisibleAmount(i);
        const auto WINDOW_ALPHA = SETTLED ? 1.0 : animatedTileTextureAlpha(i, TILE_VISIBLE);
        const auto TILE_SCALE   = !SETTLED && animationScalesTiles(ANIMATION) ?
              BASE_SCALE + (1.0 - BASE_SCALE) * TILE_VISIBLE :
              1.0;
        const auto TILE         = SETTLED ? filterTransitionTileLogicalBox(preview) :
                                            animatedTileLogicalBox(i, ZOOM_FRAME);
        CBox       tilePx       = scaleBoxFromCenter(TILE, TILE_SCALE).scale(SCALE).round();
        framePreviews.push_back({preview.window, tilePx, TILE_VISIBLE, WINDOW_ALPHA,
                                 (int)i == selectedIndex, preview.tileLogical.w * SCALE});
    }

    Render::IHyprRenderer::addPassElement(ctx, makeUnique<CWinviewPassElement>(false));

    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;
    for (const auto& preview : framePreviews) {
        CBox globalLogical = preview.tilePx.copy().scale(1.0 / SCALE);
        globalLogical      = globalLogical.translate(MONITOR->m_position);
        render_window_at_box(ctx, preview.window, MONITOR, frameNow, globalLogical,
                             static_cast<float>(preview.windowAlpha));
    }

    Render::IHyprRenderer::addPassElement(ctx, makeUnique<CWinviewPassElement>(true));

    // Software cursors are queued before RENDER_LAST_MOMENT, so the overview passes
    // above would cover them; queue another cursor draw on top. No-op with hardware
    // cursors (renderSoftwareCursorsFor returns early when none are locked).
    if (g_pHyprRenderer->shouldRenderCursor())
        Pointer::mgr()->renderSoftwareCursorsFor(ctx, MONITOR, frameNow, ctx.m_data.damage);

    // Windows on inactive workspaces do not necessarily damage this monitor when their
    // contents update. Keep the overview on the monitor's refresh loop so every tile is
    // genuinely live, matching the workspace overview behavior.
    damage();
}

void CWindowOverview::drawBackground(Render::CRenderContext& ctx) {
    if (!pMonitor)
        return;

    const auto VISIBLE    = animationVisibleAmount();
    const int  BORDER     = static_cast<int>(std::max<Config::INTEGER>(0, *PBORDERSIZE()));
    CRegion    fullDamage = {0, 0, INT16_MAX, INT16_MAX};

    Render::GL::g_pHyprOpenGL->renderRect(
        ctx, CBox{{0, 0}, pMonitor->m_transformedSize},
        multiplyAlpha(activeBackgroundColor(), VISIBLE),
        {.damage = &fullDamage, .blur = backgroundBlurEnabled(), .blurA = (float)VISIBLE});

    if (BORDER <= 0)
        return;

    const auto HOVER_COLOR  = CHyprColor(*PHOVERBORDER());
    const auto BORDER_COLOR = CHyprColor(*PBORDER());
    for (const auto& preview : framePreviews) {
        const auto& COLOR  = preview.selected ? HOVER_COLOR : BORDER_COLOR;
        const auto& TILE   = preview.tilePx;
        const CBox  OUTER  = TILE.copy().expand(BORDER);
        const auto  WIDTH  = preview.window->sizeAnimation()->value().x;
        const auto  CORNER = std::min(
            std::floor(std::min(TILE.w, TILE.h) / 2.0),
            std::ceil(preview.window->presentation().rounding() * TILE.w / std::max(1.0, WIDTH)));

        // Fill only the frame and the rounded corners, so the color does not show through
        // fading or translucent windows.
        CRegion frame{OUTER};
        frame.subtract(CBox{TILE.x + CORNER, TILE.y, TILE.w - CORNER * 2, TILE.h});
        frame.subtract(CBox{TILE.x, TILE.y + CORNER, TILE.w, TILE.h - CORNER * 2});
        Render::GL::g_pHyprOpenGL->renderRect(ctx, OUTER, multiplyAlpha(COLOR, preview.visible),
                                              {.damage = &frame, .round = BORDER * 2});
    }
}

void CWindowOverview::drawForeground(Render::CRenderContext& ctx) {
    if (!pMonitor)
        return;

    const double                 SCALE      = pMonitor->m_scale;
    const auto                   VISIBLE    = animationVisibleAmount();
    CRegion                      fullDamage = {0, 0, INT16_MAX, INT16_MAX};

    std::optional<SAppIconStyle> iconStyle;
    if (*PSHOWAPPICON() != 0 && !framePreviews.empty())
        iconStyle.emplace(SCALE);
    const bool SHOW_TEXT   = *PSHOWWINDOWTEXT() != 0;
    const bool SHOW_FILTER = filterMode || !filterQuery.empty();
    const auto TEXT_SIZE   = *PWINDOWTEXTSIZE();
    const int  TEXT_PADDING =
        std::max(0, (int)std::round(static_cast<double>(*PWINDOWTEXTPADDING()) * SCALE));
    const int TEXT_FONT_SIZE = std::max(1, (int)std::round(static_cast<double>(TEXT_SIZE) * SCALE));
    const auto TEXT_COLOR    = CHyprColor(*PWINDOWTEXTCOLOR());
    const auto TEXT_BACKPLATE = CHyprColor(*PWINDOWTEXTBACKPLATE());
    const auto TEXT_FONT =
        SHOW_TEXT || SHOW_FILTER ? configStringOr(PWINDOWTEXTFONT(), "Sans") : std::string{};

    const auto TOKENS = SHOW_TEXT ? Winview::queryTokens(filterQuery) : std::vector<std::string>{};
    const bool HIGHLIGHT_MATCHES = !TOKENS.empty() && *PFILTERHIGHLIGHT() != 0;
    std::vector<Winview::STextRange> matchRanges;
    COverviewLabels::SHighlight      highlight{
             .color      = CHyprColor(*PFILTERHIGHLIGHTCOLOR()),
             .background = CHyprColor(*PFILTERHIGHLIGHTBACKGROUND()),
             .underline  = *PFILTERHIGHLIGHTUNDERLINE() != 0,
    };

    auto& labelCache = overviewLabels();
    for (const auto& preview : framePreviews) {
        const auto& tilePx      = preview.tilePx;
        const auto  tileVisible = preview.visible;

        if (iconStyle) {
            if (const auto ICON = appIconTextureForWindow(preview.window, iconStyle->pixelSize)) {
                CBox      currentLogicalTile{tilePx.x / SCALE, tilePx.y / SCALE, tilePx.w / SCALE,
                                        tilePx.h / SCALE};
                CBox      iconBox = iconStyle->boxForTile(currentLogicalTile, SCALE);
                const int PADDING = iconStyle->padding;
                if (PADDING > 0)
                    Render::GL::g_pHyprOpenGL->renderRect(
                        ctx, iconBox.copy().expand(PADDING).round(),
                        multiplyAlpha(iconStyle->backplate, tileVisible),
                        {.damage = &fullDamage, .round = std::max(1, PADDING)});

                Render::GL::g_pHyprOpenGL->renderTexture(
                    ctx, ICON, iconBox, {.damage = &fullDamage, .a = (float)tileVisible});
            }
        }

        Winview::drawAudioBadge(ctx, pMonitor.lock(), preview.window, tilePx, tileVisible,
                                fullDamage);

        if (SHOW_TEXT) {
            const int  PADDING   = TEXT_PADDING;
            const int  MAX_WIDTH = std::max(1, (int)std::round(preview.labelWidthPx - PADDING * 2));
            const auto TITLE     = windowTitleView(preview.window);
            const auto APP       = Winview::appLabel(
                {TITLE, appNameForWindow(preview.window), windowClassView(preview.window)}, TOKENS);
            std::array<std::string_view, 2> lines;
            size_t                          lineCount = 0;
            if (!TITLE.empty())
                lines[lineCount++] = TITLE;
            if (!APP.empty() && APP != TITLE)
                lines[lineCount++] = APP;

            matchRanges.clear();
            if (HIGHLIGHT_MATCHES) {
                for (size_t i = 0; i < lineCount; ++i)
                    Winview::appendMatchRanges(matchRanges, i, lines[i], TOKENS);
            }
            highlight.ranges = matchRanges;

            if (lineCount > 0) {
                const auto TEXT = labelCache.textureForLines(
                    std::span<const std::string_view>{lines.data(), lineCount}, TEXT_FONT_SIZE,
                    MAX_WIDTH, TEXT_COLOR, TEXT_FONT, highlight);
                if (TEXT.texture) {
                    const auto LABEL_SCALE =
                        std::min(1.0, std::max(0.0, tilePx.w - PADDING * 2) / TEXT.size.x);
                    const auto WIDTH  = TEXT.size.x * LABEL_SCALE;
                    const auto HEIGHT = TEXT.size.y * LABEL_SCALE;
                    CBox       labelBox{
                        tilePx.x + PADDING,
                        std::max(tilePx.y + PADDING, tilePx.y + tilePx.h - HEIGHT - PADDING),
                        WIDTH,
                        HEIGHT,
                    };

                    Render::GL::g_pHyprOpenGL->renderRect(
                        ctx, labelBox.copy().expand(PADDING).round(),
                        multiplyAlpha(TEXT_BACKPLATE, tileVisible),
                        {.damage = &fullDamage, .round = std::max(1, PADDING)});
                    Render::GL::g_pHyprOpenGL->renderTexture(
                        ctx, TEXT.texture, labelBox,
                        {.damage = &fullDamage, .a = (float)tileVisible});
                }
            }
        }
    }

    if (SHOW_FILTER) {
        const int PADDING = std::max(4, (int)std::round(8.0 * SCALE));
        const int FONT_SIZE =
            std::max(1, (int)std::round(static_cast<double>(TEXT_SIZE + 2) * SCALE));
        const int MAX_WIDTH = std::max(1, (int)std::round(pMonitor->m_transformedSize.x * 0.72));
        const std::string promptLine = "Filter: " + filterQuery + (filterMode ? "_" : "");
        std::array<std::string_view, 2> lines;
        size_t                          lineCount = 0;
        lines[lineCount++]                        = promptLine;
        if (previews.empty() && !filterQuery.empty())
            lines[lineCount++] = "No matches";

        const auto TEXT =
            labelCache.textureForLines(std::span<const std::string_view>{lines.data(), lineCount},
                                       FONT_SIZE, MAX_WIDTH, TEXT_COLOR, TEXT_FONT, {});
        if (TEXT.texture) {
            CBox promptBox{
                std::round((pMonitor->m_transformedSize.x - TEXT.size.x) / 2.0),
                std::round(static_cast<double>(std::max<Config::INTEGER>(0, *PMARGIN())) * SCALE /
                           2.0),
                TEXT.size.x,
                TEXT.size.y,
            };
            Render::GL::g_pHyprOpenGL->renderRect(
                ctx, promptBox.copy().expand(PADDING).round(),
                multiplyAlpha(TEXT_BACKPLATE, VISIBLE),
                {.damage = &fullDamage, .round = std::max(1, PADDING)});
            Render::GL::g_pHyprOpenGL->renderTexture(ctx, TEXT.texture, promptBox,
                                                     {.damage = &fullDamage, .a = (float)VISIBLE});
        }
    }

    if (filterAnimating && filterTransitionVisibleAmount() >= 1.0) {
        filterAnimating = false;
        exitingPreviews.clear();
    }
}

void CWindowOverview::damage() {
    if (pMonitor)
        g_pHyprRenderer->damageMonitor(pMonitor.lock());
}

void CWindowOverview::selectHoveredWindow() {
    selectedIndex = hoveredIndex();
}

void CWindowOverview::selectAt(const Vector2D& globalPos) {
    if (closing || !pMonitor)
        return;

    lastMousePosLocal = globalPos - pMonitor->m_position;
    selectHoveredWindow();
    runDefaultSelected();
}

std::pair<int, int> CWindowOverview::visualCellForPreviewIndex(int index) const {
    const int cols     = std::max(1, gridCols);
    const int row      = index / cols;
    const int colInRow = index % cols;
    const int col      = row % 2 == 0 ? colInRow : cols - 1 - colInRow;

    return {row, col};
}

int CWindowOverview::previewIndexForVisualCell(int row, int col) const {
    const int cols = std::max(1, gridCols);

    if (row < 0 || col < 0 || col >= cols)
        return -1;

    const int colInRow = row % 2 == 0 ? col : cols - 1 - col;
    const int index    = row * cols + colInRow;

    if (index < 0 || index >= (int)previews.size())
        return -1;

    return index;
}

void CWindowOverview::moveSelection(int dx, int dy) {
    if (previews.empty())
        return;

    if (selectedIndex < 0 || selectedIndex >= (int)previews.size())
        selectedIndex = 0;

    const int  cols   = std::max(1, gridCols);
    const auto cell   = visualCellForPreviewIndex(selectedIndex);
    const int  row    = cell.first;
    const int  col    = cell.second;
    const int  newCol = std::clamp(col + dx, 0, cols - 1);
    const int  maxRow = ((int)previews.size() - 1) / cols;
    const int  newRow = std::clamp(row + dy, 0, maxRow);
    int        next   = previewIndexForVisualCell(newRow, newCol);

    if (next < 0)
        next = static_cast<int>(previews.size()) - 1;

    if (next != selectedIndex) {
        selectedIndex     = next;
        lastMousePosLocal = previews[selectedIndex].tileLogical.middle();
        damage();
    }
}

void CWindowOverview::stepSelection(int delta) {
    if (previews.empty() || delta == 0)
        return;

    const int next = Winview::wrapIndex(selectedIndex, delta, static_cast<int>(previews.size()));
    if (next >= 0 && next != selectedIndex) {
        selectedIndex     = next;
        lastMousePosLocal = previews[selectedIndex].tileLogical.middle();
        damage();
    }
}

void CWindowOverview::runSelected(bool bring, bool replaceInitial) {
    close(true, bring, replaceInitial);
}

void CWindowOverview::runDefaultSelected() {
    switch (options.defaultAction) {
        case EWinviewDefaultAction::BRING_REPLACE: runSelected(true, true); return;
        case EWinviewDefaultAction::BRING: runSelected(true); return;
        case EWinviewDefaultAction::SELECT: runSelected(false); return;
    }
}

bool CWindowOverview::backgroundBlurEnabled() const {
    return *PBACKGROUNDBLUR() != 0;
}

bool CWindowOverview::occludesScene() const {
    return !isAnimating() && activeBackgroundColor().a >= 1.0;
}

bool CWindowOverview::deleteFilterCharacter() {
    auto query = filterQuery;
    if (!Winview::eraseLastCodepoint(query))
        return false;

    setFilterQuery(std::move(query));
    return true;
}

bool CWindowOverview::runRepeatableAction(Winview::EKeyAction action) {
    using Winview::EKeyAction;

    switch (action) {
        case EKeyAction::LEFT: moveSelection(-1, 0); return true;
        case EKeyAction::RIGHT: moveSelection(1, 0); return true;
        case EKeyAction::UP: moveSelection(0, -1); return true;
        case EKeyAction::DOWN: moveSelection(0, 1); return true;
        case EKeyAction::DELETE_CHARACTER: deleteFilterCharacter(); return true;
        default: return false;
    }
}

void CWindowOverview::startKeyRepeat(const IKeyboard& keyboard, std::uint32_t keycode,
                                     Winview::EKeyAction action) {
    if (keyboard.m_repeatRate <= 0 || !g_pEventLoopManager)
        return;

    keyRepeat = SKeyRepeat{
        .keycode  = keycode,
        .action   = action,
        .interval = std::chrono::milliseconds(std::max(1, 1000 / keyboard.m_repeatRate)),
    };

    if (!keyRepeatTimer) {
        keyRepeatTimer = makeShared<CEventLoopTimer>(
            std::nullopt,
            [this](const SP<CEventLoopTimer>& self, void*) {
                if (!keyRepeat || closing)
                    return;

                runRepeatableAction(keyRepeat->action);
                self->updateTimeout(keyRepeat->interval);
            },
            nullptr);
        g_pEventLoopManager->addTimer(keyRepeatTimer);
    }

    keyRepeatTimer->updateTimeout(std::chrono::milliseconds(std::max(1, keyboard.m_repeatDelay)));
}

void CWindowOverview::stopKeyRepeat() {
    keyRepeat.reset();
    if (keyRepeatTimer)
        keyRepeatTimer->updateTimeout(std::nullopt);
}

void CWindowOverview::toggleFilterMode() {
    stopKeyRepeat();
    filterMode = !filterMode;
    damage();
}

void CWindowOverview::setFilterQuery(std::string query, bool animate) {
    if (filterQuery == query)
        return;

    filterQuery = std::move(query);
    rebuildVisiblePreviews(animate);
    damage();
}

void CWindowOverview::focusWindow(const PHLWINDOW& window, bool bring, bool replaceInitial) {
    if (!window || !window->mapped() || !window->m_workspace)
        return;

    const auto FOCUSSTATE                  = Desktop::focusState();
    const auto MONITOR                     = FOCUSSTATE->monitor();
    const auto TARGET_WORKSPACE            = replaceInitial && initialFocusedWorkspace ?
                   initialFocusedWorkspace :
                   (MONITOR ? MONITOR->m_activeWorkspace : nullptr);
    const auto SELECTED_ORIGINAL_WORKSPACE = window->m_workspace;
    const auto SELECTED_TARGET             = window->layoutTarget();
    const auto INITIAL_TARGET =
        initialFocusedWindow ? initialFocusedWindow->layoutTarget() : SP<Layout::ITarget>{};
    const bool CAN_REPLACE_INITIAL = replaceInitial && g_layoutManager && initialFocusedWindow &&
        initialFocusedWindow != window && initialFocusedWindow->mapped() &&
        initialFocusedWindow->m_workspace && SELECTED_ORIGINAL_WORKSPACE && SELECTED_TARGET &&
        INITIAL_TARGET && !Fullscreen::controller()->isFullscreen(window) &&
        !Fullscreen::controller()->isFullscreen(initialFocusedWindow);

    if (CAN_REPLACE_INITIAL) {
        g_layoutManager->switchTargets(SELECTED_TARGET, INITIAL_TARGET, true);
    } else if (replaceInitial && initialFocusedWindow && initialFocusedWindow != window &&
               initialFocusedWindow->mapped() && initialFocusedWindow->m_workspace &&
               SELECTED_ORIGINAL_WORKSPACE &&
               initialFocusedWindow->m_workspace != SELECTED_ORIGINAL_WORKSPACE) {
        Desktop::globalWindowController()->moveWindowToWorkspace(initialFocusedWindow,
                                                                 SELECTED_ORIGINAL_WORKSPACE);
    }

    if ((bring || replaceInitial) && TARGET_WORKSPACE && window->m_workspace != TARGET_WORKSPACE) {
        Desktop::globalWindowController()->moveWindowToWorkspace(window, TARGET_WORKSPACE);
    }

    FOCUSSTATE->fullWindowFocus(window, Desktop::FOCUS_REASON_KEYBIND);
    Pointer::pointerController()->warpTo(window->middle());
}

void CWindowOverview::finishClose() {
    const auto MONITOR = g_pWindowOverview ? g_pWindowOverview->pMonitor.lock() : nullptr;

    g_pWindowOverview.reset();

    if (MONITOR && g_pHyprRenderer)
        g_pHyprRenderer->damageMonitor(MONITOR);
}

void CWindowOverview::close(bool focusSelection, bool bringSelection,
                            bool replaceInitialSelection) {
    if (closing)
        return;

    stopKeyRepeat();
    // Typing already belongs to the window that is about to be revealed.
    clientKeyBlocker.reset();

    if (cursorOverrideSet) {
        Pointer::Cursor::overrideController->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
        cursorOverrideSet = false;
    }

    closing            = true;
    animationStartedAt = Time::steadyNow();
    frameNow           = animationStartedAt;

    PHLWINDOW selectedWindow;
    if (focusSelection && selectedIndex >= 0 && selectedIndex < (int)previews.size())
        selectedWindow = previews[selectedIndex].window;

    if (selectedWindow)
        focusWindow(selectedWindow, bringSelection || recoverableWindow(selectedWindow),
                    replaceInitialSelection);

    damage();
}

bool windowOverviewActive() {
    return g_pWindowOverview != nullptr;
}

void closeWindowOverviewImmediately() {
    const auto MONITOR = g_pWindowOverview ? g_pWindowOverview->pMonitor.lock() : nullptr;
    g_pWindowOverview.reset();

    if (g_pHyprRenderer)
        g_pHyprRenderer->context().m_pass.removeAllOfType("CWinviewPassElement");
    if (MONITOR && g_pHyprRenderer)
        g_pHyprRenderer->damageMonitor(MONITOR);
}
