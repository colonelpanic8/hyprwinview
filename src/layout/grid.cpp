#include "grid.hpp"
#include "geometry.hpp"

#include <algorithm>
#include <unordered_set>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/AnimatedVariable.hpp>
#include <hyprland/src/animation/AnimationManager.hpp>
#include <hyprland/src/config/shared/animation/AnimationTree.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/config/shared/workspace/WorkspaceRuleManager.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/BorderPassElement.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>

#include "../config.hpp"
#include "../globals.hpp"
#include "../overview.hpp"
#include "../render.hpp"
#include "../selection_outline.hpp"
#include "../types.hpp"
#include "src/layout/target/Target.hpp"

using Hyprutils::Utils::CScopeGuard;

static SP<Hyprutils::Animation::SAnimationPropertyConfig> gridAnimationConfig() {
    const auto enabled = HTConfig::value<Config::INTEGER>("grid:animation:enabled");
    if (enabled < 0)
        return Config::animationTree()->getAnimationPropertyConfig("workspaces");

    static auto config = makeShared<Hyprutils::Animation::SAnimationPropertyConfig>();
    config->overridden = true;
    config->internalEnabled = enabled != 0;
    config->internalSpeed = std::max(0.1f, HTConfig::value<Config::FLOAT>("grid:animation:speed"));
    config->internalBezier = HTConfig::value<Config::STRING>("grid:animation:bezier");
    config->internalStyle = "";
    config->pValues = config;
    return config;
}

HTLayoutGrid::HTLayoutGrid(VIEWID new_view_id) : HTLayoutBase(new_view_id) {
    const auto animation_config = gridAnimationConfig();
    Animation::mgr()->createAnimation(
        {0, 0},
        offset,
        animation_config,
        AVARDAMAGE_NONE
    );
    Animation::mgr()->createAnimation(
        1.f,
        scale,
        animation_config,
        AVARDAMAGE_NONE
    );

    refresh_workspace_cache();
    init_position();
}

// Bit layout: [layer:24][y:20][x:20]. Used purely as an unordered_map key;
// All three coordinates are bounded by MAX_GRID_DIMENSION.
long long HTLayoutGrid::pack_slot(int layer, int x, int y) {
    return ((long long)layer << 40) | ((long long)(uint32_t)y << 20) | (long long)(uint32_t)x;
}

WORKSPACEID HTLayoutGrid::slot_workspace(int layer, int x, int y) {
    const auto it = slot_ws_cache.find(pack_slot(layer, x, y));
    if (it == slot_ws_cache.end())
        return WORKSPACE_INVALID;
    return it->second;
}

void HTLayoutGrid::refresh_workspace_cache(
    const std::unordered_set<WORKSPACEID>& extra_off_limits
) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    const int ROWS = HTConfig::positive_int("grid:rows");
    const int COLS = HTConfig::positive_int("grid:cols");
    const int LAYERS = HTConfig::positive_int("grid:layers");

    HTGridWorkspaces workspaces;
    workspaces.unavailable = extra_off_limits;
    const auto& rules = Config::workspaceRuleMgr();
    for (const auto& rule : rules->getAllWorkspaceRules()) {
        const auto id = rule_ws_id(*rule);
        if (id <= 0)
            continue;
        const auto bound = rules->getBoundMonitorForWS(std::to_string(id));
        workspaces.add_rule(id, bound ? std::optional(bound->m_id) : std::nullopt, view_id);
    }
    for (const auto& workspace : State::workspaceState()->workspacesCopy()) {
        const auto id = get_ws_id(workspace);
        if (id <= 0)
            continue;
        if (workspace->m_monitor != monitor)
            workspaces.unavailable.insert(id);
        else if (!extra_off_limits.contains(id))
            workspaces.local.push_back(id);
    }

    const auto slots = workspaces.arrange(COLS, ROWS, LAYERS, ws_slot_cache);
    ws_slot_cache.clear();
    slot_ws_cache.clear();
    for (int i = 0; i < static_cast<int>(slots.size()); ++i) {
        const HTGridSlot slot {i / (ROWS * COLS), i % COLS, (i / COLS) % ROWS};
        ws_slot_cache.emplace(slots[i], slot);
        slot_ws_cache.emplace(pack_slot(slot.layer, slot.x, slot.y), slots[i]);
    }
    layer = std::clamp(layer, 0, LAYERS - 1);
}

std::string HTLayoutGrid::layout_name() {
    return "grid";
}

WORKSPACEID HTLayoutGrid::get_ws_id_in_direction(int x, int y, std::string& direction) {
    const int LOOP = HTConfig::value<Config::INTEGER>("grid:loop");
    const int ROWS = HTConfig::positive_int("grid:rows");
    const int COLS = HTConfig::positive_int("grid:cols");

    if (direction == "up") {
        y--;
    } else if (direction == "down") {
        y++;
    } else if (direction == "right") {
        x++;
    } else if (direction == "left") {
        x--;
    } else {
        return WORKSPACE_INVALID;
    }

    if (LOOP) {
        x = (x + COLS) % COLS;
        y = (y + ROWS) % ROWS;
    }
    return get_ws_id_from_xy(x, y);
}

void HTLayoutGrid::on_move_swipe(Vector2D delta) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    const float MOVE_DISTANCE = HTConfig::positive_float("gestures:move_distance");
    const int ROWS = HTConfig::positive_int("grid:rows");
    const int COLS = HTConfig::positive_int("grid:cols");
    const CBox min_ws = calculate_ws_box(0, 0, HT_VIEW_CLOSED);
    const CBox max_ws = calculate_ws_box(COLS - 1, ROWS - 1, HT_VIEW_CLOSED);

    const Vector2D move_delta = HTGeometry::swipe_delta(delta, MOVE_DISTANCE, max_ws.size());
    Vector2D new_offset = offset->value() + move_delta;
    new_offset = new_offset.clamp(Vector2D {-max_ws.x, -max_ws.y}, Vector2D {-min_ws.x, -min_ws.y});

    offset->resetAllCallbacks();
    offset->setValueAndWarp(new_offset);
}

WORKSPACEID HTLayoutGrid::on_move_swipe_end() {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return WORKSPACE_INVALID;

    build_overview_layout(HT_VIEW_CLOSED);
    WORKSPACEID closest = WORKSPACE_INVALID;
    double closest_dist = 1e9;
    for (const auto& [ws_id, box] : overview_layout) {
        const float dist_sq = offset->value().distanceSq(Vector2D {-box.box.x, -box.box.y});
        if (dist_sq < closest_dist) {
            closest_dist = dist_sq;
            closest = ws_id;
        }
    }
    return closest;
}

void HTLayoutGrid::close_open_lerp(float perc) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    build_overview_layout(HT_VIEW_CLOSED);
    const auto it = overview_layout.find(get_ws_id(monitor->m_activeWorkspace));
    if (it == overview_layout.end() || it->second.box.empty())
        return;

    const double open_scale =
        calculate_ws_box(0, 0, HT_VIEW_OPENED).w / monitor->m_transformedSize.x;
    const Vector2D open_pos = {0, 0};
    const double close_scale = 1.;
    const Vector2D close_pos = -it->second.box.pos();

    double new_scale = std::lerp(close_scale, open_scale, perc);
    Vector2D new_pos = Vector2D {
        std::lerp(close_pos.x, open_pos.x, perc),
        std::lerp(close_pos.y, open_pos.y, perc)
    };

    scale->resetAllCallbacks();
    offset->resetAllCallbacks();
    scale->setValueAndWarp(new_scale);
    offset->setValueAndWarp(new_pos);
}

void HTLayoutGrid::configure_animation() {
    const auto config = gridAnimationConfig();
    scale->setConfig(config);
    offset->setConfig(config);

    // Neither AVARDAMAGE_NONE variable has a compositor-owned damage target.
    const auto schedule = [weak = PHLMONITORREF(get_monitor())](auto) {
        if (const auto monitor = weak.lock()) {
            g_pHyprRenderer->damageMonitor(monitor);
            monitor->scheduleFrame();
        }
    };
    offset->setUpdateCallback(schedule);
    scale->setUpdateCallback(schedule);
}

void HTLayoutGrid::on_show(CallbackFun on_complete) {
    layer_scroll = {};
    CScopeGuard x([this, &on_complete] {
        if (!on_complete)
            return;
        if (offset->isBeingAnimated())
            offset->setCallbackOnEnd(on_complete);
        else
            scale->setCallbackOnEnd(on_complete);
    });

    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    configure_animation();
    const auto tile = calculate_ws_box(0, 0, HT_VIEW_OPENED);
    if (tile.empty())
        return;
    *scale = tile.w / monitor->m_transformedSize.x;
    // Offset for the whole grid of workspaces
    *offset = {0, 0};
}

void HTLayoutGrid::on_hide(CallbackFun on_complete) {
    CScopeGuard x([this, &on_complete] {
        if (!on_complete)
            return;
        if (offset->isBeingAnimated())
            offset->setCallbackOnEnd(on_complete);
        else
            scale->setCallbackOnEnd(on_complete);
    });

    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    configure_animation();
    build_overview_layout(HT_VIEW_CLOSED);
    const auto it = overview_layout.find(get_ws_id(monitor->m_activeWorkspace));
    *scale = 1.;
    *offset = it == overview_layout.end() ? Vector2D {} : -it->second.box.pos();
}

void HTLayoutGrid::on_move(WORKSPACEID old_id, WORKSPACEID new_id, CallbackFun on_complete) {
    CScopeGuard x([this, &on_complete] {
        if (on_complete != nullptr)
            offset->setCallbackOnEnd(on_complete);
    });

    const PHTVIEW par_view = ht_manager->get_view_from_id(view_id);
    if (par_view == nullptr || par_view->active)
        return;

    // prevent the thing from animating
    if (const auto old_ws = workspace_for_monitor(old_id, get_monitor()))
        old_ws->m_renderOffset->warp();
    if (const auto new_ws = workspace_for_monitor(new_id, get_monitor()))
        new_ws->m_renderOffset->warp();

    configure_animation();
    build_overview_layout(HT_VIEW_CLOSED);
    const auto it = overview_layout.find(new_id);
    if (it == overview_layout.end())
        return;
    *scale = 1.;
    *offset = -it->second.box.pos();
}

int HTLayoutGrid::scroll_step(double delta) {
    if (!HTConfig::value<Config::INTEGER>("grid:scroll_layers")
        || HTConfig::positive_int("grid:layers") <= 1)
        return 0;
    return layer_scroll.step(delta);
}

float HTLayoutGrid::drag_window_scale() {
    return scale->value();
}

void HTLayoutGrid::init_position() {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    if (monitor->m_activeWorkspace == nullptr)
        return;

    // Sync to the layer of whatever workspace is currently active on this
    // monitor. Fresh views (e.g. after monitor reconnect) start at layer 0,
    // so without this the overview would open on the wrong layer.
    const auto sit = ws_slot_cache.find(get_ws_id(monitor->m_activeWorkspace));
    if (sit != ws_slot_cache.end())
        layer = sit->second.layer;

    build_overview_layout(HT_VIEW_CLOSED);

    const auto it = overview_layout.find(get_ws_id(monitor->m_activeWorkspace));
    if (it == overview_layout.end() || it->second.box.empty())
        return;

    offset->setValueAndWarp(-it->second.box.pos());
    scale->setValueAndWarp(1.f);
}

CBox HTLayoutGrid::calculate_ws_box(int x, int y, HTViewStage stage) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return {};

    // Monitor may not have its final size yet during connect/reconnect
    if (monitor->m_transformedSize.x < 1 || monitor->m_transformedSize.y < 1)
        return {};

    const int ROWS = HTConfig::positive_int("grid:rows");
    const int COLS = HTConfig::positive_int("grid:cols");
    const int GAPS_USE_ASPECT_RATIO = HTConfig::value<Config::INTEGER>("grid:gaps_use_aspect_ratio");
    const float GAP_SIZE = HTConfig::value<Config::FLOAT>("gap_size") * monitor->m_scale;
    Vector2D gaps = {
        GAP_SIZE,
        GAPS_USE_ASPECT_RATIO
            ? GAP_SIZE * monitor->m_transformedSize.y / monitor->m_transformedSize.x
            : GAP_SIZE
    };

    if (!std::isfinite(GAP_SIZE) || GAP_SIZE < 0
        || gaps.x * (COLS + 1) >= monitor->m_transformedSize.x
        || gaps.y * (ROWS + 1) >= monitor->m_transformedSize.y)
        gaps = {};

    double render_x = (monitor->m_transformedSize.x - gaps.x * (COLS + 1)) / COLS;
    double render_y = (monitor->m_transformedSize.y - gaps.y * (ROWS + 1)) / ROWS;
    const double mon_aspect = monitor->m_transformedSize.x / monitor->m_transformedSize.y;
    Vector2D start_offset {};

    // make correct aspect ratio
    if (render_y * mon_aspect > render_x) {
        start_offset.y = (render_y - render_x / mon_aspect) * ROWS / 2.f;
        render_y = render_x / mon_aspect;
    } else if (render_x / mon_aspect > render_y) {
        start_offset.x = (render_x - render_y * mon_aspect) * COLS / 2.f;
        render_x = render_y * mon_aspect;
    }

    float use_scale = scale->value();
    Vector2D use_offset = offset->value();
    if (stage == HT_VIEW_CLOSED) {
        use_scale = 1;
        use_offset = Vector2D {0, 0};
    } else if (stage == HT_VIEW_OPENED) {
        use_scale = render_x / monitor->m_transformedSize.x;
        use_offset = Vector2D {0, 0};
    }

    const Vector2D ws_sz = monitor->m_transformedSize * use_scale;
    return CBox {Vector2D {x, y} * (ws_sz + gaps) + gaps + use_offset + start_offset, ws_sz};
};

void HTLayoutGrid::build_overview_layout(HTViewStage stage) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    const int ROWS = HTConfig::positive_int("grid:rows");
    const int COLS = HTConfig::positive_int("grid:cols");

    overview_layout.clear();
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) {
            const WORKSPACEID ws_id = slot_workspace(layer, x, y);
            if (ws_id == WORKSPACE_INVALID)
                continue;
            CBox ws_box = calculate_ws_box(x, y, stage);
            // renderWorkspace checks the tile's aspect ratio before applying its scale.
            ws_box.x = std::round(ws_box.x);
            ws_box.y = std::round(ws_box.y);
            overview_layout[ws_id] = HTWorkspace {x, y, ws_box};
        }
    }
}

// Render each visible workspace directly into its grid tile via a scaled
// renderWorkspace (renderModif). The renderTexture hook keeps the per-surface
// scissor in sync with that renderModif, so window contents aren't culled near
// tile edges.
void HTLayoutGrid::render(CRenderContext& ctx) {
    HTLayoutBase::render(ctx);
    CScopeGuard x([this, &ctx] { post_render(ctx); });

    const PHTVIEW par_view = ht_manager->get_view_from_id(view_id);
    if (par_view == nullptr)
        return;
    const PHLMONITOR monitor = par_view->get_monitor();
    if (monitor == nullptr)
        return;

    static auto PACTIVECOL = CConfigValue<Config::IComplexConfigValue>("general:col.active_border");
    static auto PINACTIVECOL = CConfigValue<Config::IComplexConfigValue>("general:col.inactive_border");

    auto* const ACTIVECOL = (Config::CGradientValueData*)(PACTIVECOL.ptr());
    auto* const INACTIVECOL = (Config::CGradientValueData*)(PINACTIVECOL.ptr());

    const float BORDERSIZE = HTConfig::value<Config::FLOAT>("border_size");
    const auto time = Time::steadyNow();

    CBox monitor_box = {{0, 0}, monitor->m_transformedSize};

    CRectPassElement::SRectData bg;
    bg.color = CHyprColor {HTConfig::value<Config::INTEGER>("bg_color")}.stripA();
    bg.box = monitor_box;
    IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(bg));

    build_overview_layout(HT_VIEW_ANIMATING);

    const auto start_workspace = monitor->m_activeWorkspace;
    if (!start_workspace)
        return;

    CBox global_mon_box = {monitor->m_position, monitor->m_transformedSize};
    const auto tile_visible = [&](const CBox& box) {
        if (box.width < 0.01 || box.height < 0.01)
            return false;
        CBox global_box = {box.pos() + monitor->m_position, box.size()};
        return !global_box.expand(BORDERSIZE).intersection(global_mon_box).empty();
    };

    // Borders first, so window contents render on top of them. Workspace contents now
    // render unclipped (a window moving to a new workspace on release can extend past
    // its tile), and should not be covered by the tile borders.
    for (const auto& [ws_id, ws_layout] : overview_layout) {
        if (!tile_visible(ws_layout.box))
            continue;
        CBorderPassElement::SBorderData bdata;
        bdata.box = ws_layout.box;
        bdata.grad1 = get_ws_id(start_workspace) == ws_id ? *ACTIVECOL : *INACTIVECOL;
        bdata.borderSize = BORDERSIZE;
        IHyprRenderer::addPassElement(ctx, makeUnique<CBorderPassElement>(bdata));
    }

    // workspace may be nullptr for empty/never-visited slots: render_workspace_at_box
    // still draws their background + wallpaper layers so the tile isn't blank. Render
    // the active workspace last so its windows (e.g. one just dropped) stay on top of
    // the neighbouring tiles.
    for (const auto& [ws_id, ws_layout] : overview_layout) {
        if (!tile_visible(ws_layout.box) || ws_id == get_ws_id(start_workspace))
            continue;
        render_workspace_at_box(ctx, monitor, find_workspace(ws_id), time, ws_layout.box);
    }
    if (const auto it = overview_layout.find(get_ws_id(start_workspace));
        it != overview_layout.end() && tile_visible(it->second.box))
        render_workspace_at_box(ctx, monitor, start_workspace, time, it->second.box);

    if (par_view->active && !par_view->closing
        && HTConfig::value<Config::INTEGER>("grid:selection_outline")) {
        if (const auto it = overview_layout.find(get_ws_id(start_workspace));
            it != overview_layout.end() && tile_visible(it->second.box)) {
            static auto PGAPS = CConfigValue<Config::IComplexConfigValue>("general:gaps_out");
            static auto PROUND = CConfigValue<Config::INTEGER>("decoration:rounding");
            const auto* gaps = static_cast<Config::CCssGapData*>(PGAPS.ptr());
            const auto rule = Config::workspaceRuleMgr()->getWorkspaceRuleFor(start_workspace);
            if (rule && rule->m_gapsOut)
                gaps = &*rule->m_gapsOut;
            const auto& reserved = monitor->m_reservedArea;
            const CBox& tile = it->second.box;
            const auto shape = ht_selection_outline(
                tile.x,
                tile.y,
                tile.width,
                tile.height,
                monitor->m_transformedSize.x,
                monitor->m_scale,
                HTSelectionInsets {
                    static_cast<float>(reserved.left()),
                    static_cast<float>(reserved.right()),
                    static_cast<float>(reserved.top()),
                    static_cast<float>(reserved.bottom())
                },
                HTSelectionInsets {
                    static_cast<float>(gaps->m_left),
                    static_cast<float>(gaps->m_right),
                    static_cast<float>(gaps->m_top),
                    static_cast<float>(gaps->m_bottom)
                },
                static_cast<float>(*PROUND),
                Fullscreen::controller()->hasFullscreen(start_workspace)
            );
            if (shape) {
                CBorderPassElement::SBorderData selector;
                selector.box = CBox {shape->x, shape->y, shape->width, shape->height};
                selector.grad1 = *ACTIVECOL;
                const auto color = HTConfig::value<Config::INTEGER>("grid:selection_color");
                if (color != 0)
                    selector.grad1 = Config::CGradientValueData {CHyprColor {color}};
                selector.borderSize = shape->border;
                selector.round = shape->radius;
                IHyprRenderer::addPassElement(ctx, makeUnique<CBorderPassElement>(selector));
            }
        }
    }

    g_pHyprRenderer->damageMonitor(monitor);

    // Dragged window rendered on top, following the cursor.
    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return;
    const SP<Layout::ITarget> target = g_layoutManager->dragController()->target();
    if (target == nullptr)
        return;
    const PHLWINDOW dragged_window = target->window();
    if (dragged_window == nullptr)
        return;
    const Vector2D mouse_coords = g_pInputManager->getMouseCoordsInternal();
    const CBox window_box = dragged_window->getWindowMainSurfaceBox()
                                .translate(-mouse_coords)
                                .scale(ht_manager->drag_preview_scale(
                                    dragged_window,
                                    cursor_view->layout->drag_window_scale()
                                ))
                                .translate(mouse_coords);
    if (!window_box.intersection(monitor->logicalBox()).empty())
        render_window_at_box(ctx, dragged_window, monitor, time, window_box);
}
