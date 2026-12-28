#include "linear.hpp"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/animation/AnimationManager.hpp>
#include <hyprland/src/config/shared/animation/AnimationTree.hpp>
#include <hyprland/src/config/shared/workspace/WorkspaceRuleManager.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/pass/BorderPassElement.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>
#include <ranges>

#include "../config.hpp"
#include "../globals.hpp"
#include "../render.hpp"
#include "layout_base.hpp"

using Hyprutils::Utils::CScopeGuard;

HTLayoutLinear::HTLayoutLinear(VIEWID new_view_id) : HTLayoutBase(new_view_id) {
    auto &anim_tree = Config::animationTree();
    Animation::mgr()->createAnimation(
        0.f,
        scroll_offset,
        anim_tree->getAnimationPropertyConfig("windowsMove"),
        AVARDAMAGE_NONE
    );
    Animation::mgr()->createAnimation(
        0.f,
        view_offset,
        anim_tree->getAnimationPropertyConfig("windowsMove"),
        AVARDAMAGE_NONE
    );
    Animation::mgr()->createAnimation(
        0.f,
        blur_strength,
        anim_tree->getAnimationPropertyConfig("fadeIn"),
        AVARDAMAGE_NONE
    );
    Animation::mgr()->createAnimation(
        0.f,
        dim_opacity,
        anim_tree->getAnimationPropertyConfig("fadeDim"),
        AVARDAMAGE_NONE
    );

    init_position();
}

std::string HTLayoutLinear::layout_name() {
    return "linear";
}

void HTLayoutLinear::close_open_lerp(float perc) {
    const float progress = std::clamp(perc, 0.f, 1.f);
    view_offset->resetAllCallbacks();
    blur_strength->resetAllCallbacks();
    dim_opacity->resetAllCallbacks();
    view_offset->setValueAndWarp(progress);
    blur_strength->setValueAndWarp(2.0f * progress);
    dim_opacity->setValueAndWarp(0.4f * progress);
}

void HTLayoutLinear::on_show(CallbackFun on_complete) {
    CScopeGuard x([this, &on_complete] {
        if (on_complete != nullptr)
            view_offset->setCallbackOnEnd(on_complete);
    });

    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    *view_offset = 1.f;
    *blur_strength = 2.0;
    *dim_opacity = 0.4;
}

void HTLayoutLinear::on_hide(CallbackFun on_complete) {
    if (view_offset->value() <= 0.001f) {
        close_open_lerp(0.f);
        if (on_complete)
            on_complete(view_offset);
        return;
    }
    *view_offset = 0;
    *blur_strength = 0;
    *dim_opacity = 0;
    if (on_complete)
        view_offset->setCallbackOnEnd(on_complete);
}

void HTLayoutLinear::on_move(WORKSPACEID old_id, WORKSPACEID new_id, CallbackFun on_complete) {
    CScopeGuard x([this, &on_complete] {
        if (on_complete != nullptr)
            scroll_offset->setCallbackOnEnd(on_complete);
    });

    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    build_overview_layout(HT_VIEW_ANIMATING);
    const auto tile = overview_layout.find(new_id);
    if (tile == overview_layout.end())
        return;

    const double left = tile->second.box.x - metrics.gap;
    const double right = tile->second.box.x + tile->second.box.w + metrics.gap;
    if (left < -0.5)
        *scroll_offset = metrics.scroll(scroll_offset->value() - left);
    else if (right > monitor->m_transformedSize.x + 0.5)
        *scroll_offset =
            metrics.scroll(scroll_offset->value() - (right - monitor->m_transformedSize.x));
}

bool HTLayoutLinear::on_mouse_axis(double delta) {
    if (!should_manage_mouse())
        return false;

    const auto speed = HTConfig::value<Config::FLOAT>("linear:scroll_speed");
    *scroll_offset = metrics.scroll(scroll_offset->goal() - delta * speed * 10.);
    return true;
}

CBox HTLayoutLinear::strip_box(PHLMONITOR monitor, float progress) const {
    const bool top = HTConfig::value<Config::INTEGER>("linear:top");
    const auto size = monitor->m_transformedSize;
    return {0, metrics.y(size.y, progress, top), size.x, metrics.height};
}

bool HTLayoutLinear::should_manage_mouse() {
    const auto monitor = get_monitor();
    if (!monitor || monitor->m_scale <= 0 || metrics.height <= 0)
        return false;

    const auto mouse = g_pInputManager->getMouseCoordsInternal();
    return strip_box(monitor, view_offset->value())
        .containsPoint((mouse - monitor->m_position) * monitor->m_scale);
}

float HTLayoutLinear::drag_window_scale() {
    const auto monitor = get_monitor();
    if (!monitor || monitor->m_transformedSize.x <= 0 || !should_manage_mouse())
        return 1.f;
    return metrics.tile_width / monitor->m_transformedSize.x;
}

void HTLayoutLinear::init_position() {
    scroll_offset->setValueAndWarp(0);
    close_open_lerp(0.f);
    build_overview_layout(HT_VIEW_CLOSED);
}

CBox HTLayoutLinear::calculate_ws_box(int x, int y, HTViewStage stage) {
    const auto monitor = get_monitor();
    if (!monitor || metrics.tile_width <= 0)
        return {};
    float progress = view_offset->value();
    if (stage == HT_VIEW_CLOSED)
        progress = 0;
    else if (stage == HT_VIEW_OPENED)
        progress = 1;

    const auto ws_x = scroll_offset->value() + x * (metrics.gap + metrics.tile_width) + metrics.gap;
    const auto ws_y = strip_box(monitor, progress).y + metrics.gap;
    return {ws_x, ws_y, metrics.tile_width, metrics.height - 2 * metrics.gap};
}

void HTLayoutLinear::build_overview_layout(HTViewStage stage) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    overview_layout.clear();

    std::vector<WORKSPACEID> monitor_workspaces;
    WORKSPACEID highest_id = 0;
    for (PHLWORKSPACE workspace : State::workspaceState()->workspacesCopy()) {
        if (workspace == nullptr)
            continue;
        const auto id = get_ws_id(workspace);
        if (id <= 0)
            continue;
        highest_id = std::max(highest_id, id);
        if (workspace->m_monitor == monitor)
            monitor_workspaces.push_back(id);
    }
    std::sort(monitor_workspaces.begin(), monitor_workspaces.end());

    // Assign each view a distinct synthetic ID, even if another output
    // starts with consecutive numbered workspaces.
    auto rank = std::ranges::count_if(ht_manager->views, [this](const auto& view) {
        return view && view->monitor_id < view_id;
    });
    for (auto id = highest_id + 1; id <= UINT32_MAX; ++id) {
        if (Config::workspaceRuleMgr()->getBoundMonitorForWS(std::to_string(id)))
            continue;
        if (rank-- == 0) {
            monitor_workspaces.push_back(id);
            break;
        }
    }

    metrics = HTLinearMetrics::calculate(
        monitor->m_transformedSize.x,
        monitor->m_transformedSize.y,
        monitor->m_scale,
        HTConfig::value<Config::FLOAT>("linear:height"),
        HTConfig::value<Config::FLOAT>("gap_size"),
        monitor_workspaces.size(),
        HTConfig::value<Config::INTEGER>("linear:auto_fit")
    );
    const float clamped = metrics.scroll(scroll_offset->goal());
    if (clamped != scroll_offset->goal())
        *scroll_offset = clamped;

    for (const auto& [x, ws_id] : monitor_workspaces | std::views::enumerate) {
        CBox ws_box = calculate_ws_box(x, 0, stage);
        overview_layout[ws_id] = {x, 0, ws_box};
    }
}

void HTLayoutLinear::render(CRenderContext& ctx) {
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

    g_pHyprRenderer->damageMonitor(monitor);

    // The desktop behind the strip keeps its live workspace animations.
    const auto big_ws = monitor->m_activeWorkspace;
    const CBox mon_box = {{0, 0}, monitor->m_transformedSize};
    // Render the current workspace on the screen
    ((render_workspace_t)(render_workspace_hook->m_original))(
        g_pHyprRenderer.get(),
        ctx,
        monitor,
        big_ws,
        time,
        mon_box
    );

    // add blur/dim over the original workspace
    CRectPassElement::SRectData blur_data;
    blur_data.color = CHyprColor(0, 0, 0, dim_opacity->value());
    blur_data.box = mon_box;
    blur_data.blur = (bool)HTConfig::value<Config::INTEGER>("linear:blur");
    blur_data.blurA = blur_strength->value();
    IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(blur_data));

    build_overview_layout(HT_VIEW_ANIMATING);
    static auto background = CConfigValue<Config::INTEGER>("plugin:hyprtasking:bg_color");
    CRectPassElement::SRectData data;
    data.color = CHyprColor {*background};
    if (!background.setByUser())
        data.color = data.color.stripA();
    data.box = strip_box(monitor, view_offset->value());
    data.blur = blur_data.blur && data.color.a < 1.f;
    data.blurA = blur_data.blurA;
    IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(data));

    CBox global_mon_box = {monitor->m_position, monitor->m_transformedSize};
    for (const auto& [ws_id, ws_layout] : overview_layout) {
        // Could be nullptr, in which we render only layers
        const PHLWORKSPACE workspace = find_workspace(ws_id);

        CBox global_box = {ws_layout.box.pos() + monitor->m_position, ws_layout.box.size()};
        if (global_box.intersection(global_mon_box).empty())
            continue;

        const Config::CGradientValueData border_col = workspace == big_ws ? *ACTIVECOL : *INACTIVECOL;
        CBox border_box = ws_layout.box;

        CBorderPassElement::SBorderData data;
        data.box = border_box;
        data.grad1 = border_col;
        data.borderSize = BORDERSIZE;
        IHyprRenderer::addPassElement(ctx, makeUnique<CBorderPassElement>(data));

        render_workspace_at_box(ctx, monitor, workspace, time, ws_layout.box);
    }

    // Render dragged window at mouse cursor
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
