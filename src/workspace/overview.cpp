#include "overview.hpp"

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/macros.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprutils/math/Box.hpp>

#include "config.hpp"
#include "globals.hpp"
#include "layout/grid.hpp"
#include "layout/linear.hpp"
#include "../overview.hpp"

HTView::HTView(MONITORID in_monitor_id) {
    monitor_id = in_monitor_id;
    active     = false;
    closing    = false;
    navigating = false;

    change_layout(HTConfig::layout());
}

void HTView::change_layout(const std::string& layout_name) {
    if (layout != nullptr && layout->layout_name() == layout_name) {
        layout->init_position();
        return;
    }

    if (layout_name == "grid") {
        layout = makeShared<HTLayoutGrid>(monitor_id);
    } else if (layout_name == "linear") {
        layout = makeShared<HTLayoutLinear>(monitor_id);
    } else {
        LOG(Log::ERR, "[Hyprtasking] Unknown layout '{}', using grid", layout_name);
        layout = makeShared<HTLayoutGrid>(monitor_id);
    }
}

void HTView::do_exit_behavior(bool exit_on_mouse) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;

    auto try_get_hover_id = [this, &monitor]() {
        const PHLMONITOR cursor_monitor =
            State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
        if (cursor_monitor != monitor)
            return WORKSPACE_INVALID;

        const Vector2D mouse_coords = g_pInputManager->getMouseCoordsInternal();
        return layout->get_ws_id_from_global(mouse_coords);
    };

    const int         EXIT_ON_HOVERED = HTConfig::exitOnHovered();

    const WORKSPACEID ws_id     = (exit_on_mouse || EXIT_ON_HOVERED) ?
            try_get_hover_id() :
            HT::workspace_id(monitor->m_activeWorkspace);
    const auto        workspace = HT::workspace_for_monitor(ws_id, monitor, true);
    if (workspace == nullptr)
        return;

    monitor->changeWorkspace(workspace);
    workspace->ready();
}

void HTView::show(bool recalculate) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;
    const PHLWORKSPACE active_workspace = monitor->m_activeWorkspace;
    if (active_workspace == nullptr)
        return;

    closeWindowOverviewImmediately();
    transition.begin();
    if (recalculate && !closing)
        layout->init_position();

    // init_position may finish the previous close animation and run its callback.
    active     = true;
    closing    = false;
    navigating = false;
    layout->on_show();

    Pointer::Cursor::overrideController->setOverride("left_ptr",
                                                     Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);

    g_pHyprRenderer->damageMonitor(monitor);
    monitor->scheduleFrame();
}

void HTView::dismiss() {
    if (!active && !navigating)
        return;
    transition.begin();
    active = closing = navigating = false;
    if (!ht_manager->has_active_view())
        Pointer::Cursor::overrideController->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
    if (const auto monitor = get_monitor()) {
        g_pHyprRenderer->damageMonitor(monitor);
        monitor->scheduleFrame();
    }
}

void HTView::hide(bool exit_on_mouse, std::optional<WORKSPACEID> target_workspace) {
    if (!active)
        return;
    ht_manager->cancel_interaction();
    const PHLMONITOR monitor = get_monitor();
    if (!monitor || !monitor->m_activeWorkspace) {
        dismiss();
        return;
    }

    if (target_workspace.has_value()) {
        const auto workspace = HT::workspace_for_monitor(*target_workspace, monitor, true);
        if (workspace == nullptr)
            return;
        monitor->changeWorkspace(workspace);
        workspace->ready();
    } else {
        do_exit_behavior(exit_on_mouse);
    }

    const auto token = transition.begin();
    active           = true;
    closing          = true;
    navigating       = false;

    layout->on_hide([this, token](auto) {
        if (!transition.is_current(token))
            return;
        active  = false;
        closing = false;
    });

    if (!ht_manager->has_active_view())
        Pointer::Cursor::overrideController->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);

    g_pHyprRenderer->damageMonitor(monitor);
    monitor->scheduleFrame();
}

void HTView::warp_window(Config::INTEGER warp, PHLWINDOW window) {
    // taken from Hyprland:
    // https://github.com/hyprwm/Hyprland/blob/ea42041f936d5810c5cfa45d6bece12dde2fd9b6/src/managers/KeybindManager.cpp#L1319
    if (warp > 0) {
        auto HLSurface =
            Desktop::View::CWLSurface::fromResource(g_pSeatManager->m_state.pointerFocus.lock());

        if (window && (!HLSurface || HLSurface->view()))
            window->warpCursor(warp == 2);
    }
}

bool HTView::move_id(WORKSPACEID ws_id, bool move_window) {
    const auto monitor = get_monitor();
    if (closing || !monitor || !monitor->m_activeWorkspace)
        return false;
    const PHLWORKSPACE active_workspace = monitor->m_activeWorkspace;
    const auto         hovered_window   = ht_manager->get_window_from_cursor();
    if (move_window && (!hovered_window || hovered_window->m_monitor != monitor))
        return false;

    const auto other_workspace = HT::workspace_for_monitor(ws_id, monitor, true);
    if (!other_workspace)
        return false;

    closeWindowOverviewImmediately();
    monitor->changeWorkspace(other_workspace);
    if (move_window) {
        Desktop::globalWindowController()->moveWindowToWorkspace(hovered_window, other_workspace);
    }
    other_workspace->ready();

    Config::INTEGER warp;

    if (move_window) {
        Desktop::focusState()->fullWindowFocus(hovered_window, Desktop::FOCUS_REASON_CLICK);
        warp = HTConfig::warpOnMoveWindow();
    } else {
        static const CConfigValue<Config::INTEGER> warpOnChange("cursor:warp_on_change_workspace");
        warp = *warpOnChange;
    }
    warp_window(warp, hovered_window);

    const auto token = transition.begin();
    navigating       = true;
    layout->on_move(HT::workspace_id(active_workspace), HT::workspace_id(other_workspace),
                    [this, token](auto) {
                        if (transition.is_current(token))
                            navigating = false;
                    });
    return true;
}

void HTView::move(std::string arg, bool move_window) {
    ht_manager->refresh_grid_caches_if_dirty();
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return;
    const PHLWORKSPACE active_workspace = monitor->m_activeWorkspace;
    if (active_workspace == nullptr)
        return;
    PHLWINDOW hovered_window = ht_manager->get_window_from_cursor();
    if (hovered_window == nullptr && move_window)
        return;

    // if moving a window, the up/down/left/right should be relative to the window (and cursor) and not necessarily the active workspace
    const WORKSPACEID source_ws_id = move_window ? HT::workspace_id(hovered_window->m_workspace) :
                                                   HT::workspace_id(active_workspace);
    if (!navigating && !active) {
        layout->init_position();
    } else {
        layout->build_overview_layout(HT_VIEW_CLOSED);
    }
    const auto source = layout->overview_layout.find(source_ws_id);
    if (source == layout->overview_layout.end())
        return;
    const auto&       tile = source->second;
    const WORKSPACEID id   = layout->get_ws_id_in_direction(tile.x, tile.y, arg);

    move_id(id, move_window);
}

PHLMONITOR HTView::get_monitor() {
    const PHLMONITOR monitor = State::monitorState()->query().id(monitor_id).run();
    if (monitor == nullptr)
        LOG(Log::WARN, "[Hyprtasking] Returning null monitor from get_monitor!");
    return monitor;
}
