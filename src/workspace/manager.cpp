#include "manager.hpp"

#include <algorithm>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/state/ViewState.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <unordered_set>
#include <vector>

#include "config.hpp"
#include "globals.hpp"
#include "layout/grid.hpp"
#include "overview.hpp"

PHTVIEW HTManager::get_view_from_monitor(PHLMONITOR monitor) {
    return monitor ? get_view_from_id(monitor->m_id) : nullptr;
}

PHTVIEW HTManager::get_view_from_cursor() {
    return get_view_from_monitor(
        State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run());
}

PHTVIEW HTManager::get_view_from_id(VIEWID view_id) {
    for (PHTVIEW view : views) {
        if (view == nullptr)
            continue;
        if (view->monitor_id != view_id)
            continue;
        return view;
    }
    return nullptr;
}

PHLWINDOW HTManager::get_window_from_cursor(bool return_focused) {
    const PHLMONITOR cursor_monitor =
        State::monitorState()->query().vec(g_pInputManager->getMouseCoordsInternal()).run();
    if (!cursor_monitor || !cursor_monitor->m_activeWorkspace)
        return nullptr;

    if (return_focused)
        return cursor_monitor->m_activeWorkspace->getLastFocusedWindow();

    const PHTVIEW cursor_view = get_view_from_monitor(cursor_monitor);
    if (cursor_view == nullptr)
        return nullptr;

    const Vector2D mouse_coords = g_pInputManager->getMouseCoordsInternal();

    if (!cursor_view->active || !cursor_view->layout->should_manage_mouse()) {
        return Desktop::viewState()->hitTest().windowAt(mouse_coords,
                                                        Desktop::View::RESERVED_EXTENTS |
                                                            Desktop::View::INPUT_EXTENTS |
                                                            Desktop::View::ALLOW_FLOATING);
    }

    const WORKSPACEID  ws_id             = cursor_view->layout->get_ws_id_from_global(mouse_coords);
    const PHLWORKSPACE hovered_workspace = HT::workspace_for_monitor(ws_id, cursor_monitor);
    if (hovered_workspace == nullptr)
        return nullptr;

    const Vector2D ws_coords =
        cursor_view->layout->global_to_local_ws_unscaled(mouse_coords, ws_id) +
        cursor_monitor->m_position;

    const auto window = Desktop::viewState()->hitTest().windowAtWorkspace(
        ws_coords, hovered_workspace,
        Desktop::View::RESERVED_EXTENTS | Desktop::View::INPUT_EXTENTS |
            Desktop::View::USE_PROP_TILED | Desktop::View::ALLOW_FLOATING);
    return window && window->m_workspace == hovered_workspace ? window : nullptr;
}

void HTManager::show_all_views() {
    register_monitors();
    for (PHTVIEW view : views) {
        if (!view || (view->active && !view->closing))
            continue;
        view->show();
    }
}

void HTManager::hide_all_views() {
    for (PHTVIEW view : views) {
        if (!view || !view->active || view->closing)
            continue;
        view->hide(false);
    }
}

void HTManager::show_cursor_view() {
    refresh_grid_caches_if_dirty();
    auto view = get_view_from_cursor();
    if (!view) {
        // Some outputs are still unsized when monitor.added fires.
        register_monitors();
        view = get_view_from_cursor();
    }
    if (view != nullptr)
        view->show();
}

void HTManager::dismiss_all() {
    cancel_interaction();
    press.reset();
    swipe = {};
    for (const auto& view : views)
        if (view)
            view->dismiss();
}

void HTManager::register_monitors() {
    for (const auto& monitor : State::monitorState()->monitors()) {
        if (!monitor || monitor->isMirror() || monitor->m_transformedSize.x < 1 ||
            monitor->m_transformedSize.y < 1 || get_view_from_monitor(monitor))
            continue;
        views.push_back(makeShared<HTView>(monitor->m_id));
        LOG(Log::DEBUG, "[Hyprtasking] Registering view for monitor {} with resolution {}x{}",
            monitor->m_description, monitor->m_transformedSize.x, monitor->m_transformedSize.y);
    }
    refresh_all_grid_caches();
}

static std::array<int, 3> gridDimensions() {
    return {HTConfig::positiveGridCols(), HTConfig::positiveGridRows(),
            HTConfig::positiveGridLayers()};
}

void HTManager::mark_grid_caches_dirty() {
    grid_caches_dirty = true;
}

void HTManager::refresh_grid_caches_if_dirty() {
    if (grid_caches_dirty || grid_dimensions != gridDimensions())
        refresh_all_grid_caches();
}

void HTManager::refresh_all_grid_caches() {
    const auto dimensions = gridDimensions();
    const bool resized    = dimensions != grid_dimensions;
    grid_dimensions       = dimensions;
    grid_caches_dirty     = false;

    std::vector<HTLayoutGrid*> grids;
    grids.reserve(views.size());
    for (PHTVIEW view : views) {
        if (view == nullptr || view->layout == nullptr)
            continue;
        if (view->layout->layout_name() != "grid")
            continue;
        grids.push_back(static_cast<HTLayoutGrid*>(view->layout.get()));
    }
    // Sorted iteration so synthetic-ID assignment is stable run-to-run.
    std::sort(grids.begin(), grids.end(),
              [](HTLayoutGrid* a, HTLayoutGrid* b) { return a->get_view_id() < b->get_view_id(); });

    std::unordered_set<WORKSPACEID> taken;
    for (HTLayoutGrid* grid : grids) {
        grid->refresh_workspace_cache(taken);
        for (const auto& [id, slot] : grid->cache())
            taken.insert(id);
    }

    // Refreshing the cache must not interrupt an in-flight swipe or navigation.
    for (PHTVIEW view : views) {
        if (view == nullptr || view->layout == nullptr)
            continue;
        if (!view->active && !view->navigating)
            view->layout->init_position();
        else if (resized && view->active && !view->closing && swipe.view.lock() != view &&
                 view->layout->layout_name() == "grid")
            view->layout->on_show();
    }
}

void HTManager::remove_view_for_monitor_id(MONITORID mid) {
    cancel_interaction();
    if (const auto view = get_view_from_id(mid))
        view->dismiss();
    std::erase_if(views, [mid](const PHTVIEW& v) { return v == nullptr || v->monitor_id == mid; });
}

bool HTManager::has_active_view() {
    for (const auto& view : views) {
        if (view == nullptr)
            continue;
        if (view->active && !view->closing)
            return true;
    }
    return false;
}

bool HTManager::cursor_view_active() {
    const PHTVIEW view = get_view_from_cursor();
    if (view == nullptr)
        return false;
    return view->active && !view->closing;
}
