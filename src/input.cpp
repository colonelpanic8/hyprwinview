#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/macros.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <utility>

#include "config.hpp"
#include "layout/geometry.hpp"
#include "manager.hpp"
#include "overview.hpp"

bool HTManager::on_mouse_button(unsigned int button, bool pressed) {
    if (press) {
        if (button != press->button)
            return false;
        if (pressed || press->action == Interaction::Completing)
            return true;

        const auto action = std::exchange(press->action, Interaction::Completing);
        if (action == Interaction::Dragging) {
            if (!end_window_drag()) {
                press->action = Interaction::Dragging;
                cancel_interaction();
            }
        } else if (action == Interaction::Pending) {
            const auto view = get_view_from_cursor();
            const auto position = g_pInputManager->getMouseCoordsInternal();
            if (view && view->monitor_id == press->monitor
                && position.distanceSq(press->origin) <= press->threshold * press->threshold
                && view->layout->get_ws_id_from_global(position) == press->workspace)
                exit_to_workspace();
        }
        press.reset();
        return true;
    }

    const auto view = get_view_from_cursor();
    if (!pressed || !view || !view->active || view->closing
        || g_layoutManager->dragController()->target())
        return false;

    const bool unified = HTConfig::value<Config::INTEGER>("click_drag_enabled");
    const unsigned int drag = unified ? BTN_LEFT : HTConfig::value<Config::INTEGER>("drag_button");
    const unsigned int select = HTConfig::value<Config::INTEGER>("select_button");
    if (button != drag) {
        if (button != select || !exit_to_workspace())
            return false;
        press.emplace().button = button;
        return true;
    }

    press.emplace().button = button;
    if (!view->layout->should_manage_mouse()) {
        hide_all_views();
        return true;
    }

    press->origin = g_pInputManager->getMouseCoordsInternal();
    press->workspace = view->layout->get_ws_id_from_global(press->origin);
    if (press->workspace == WORKSPACE_INVALID)
        return true;
    press->monitor = view->monitor_id;
    press->window = get_window_from_cursor(false);
    press->unified = unified;
    press->threshold =
        std::max<Config::INTEGER>(0, HTConfig::value<Config::INTEGER>("click_drag_threshold"));
    press->action = Interaction::Pending;
    if (!unified)
        start_window_drag();
    return true;
}

bool HTManager::on_mouse_move() {
    if (!press || press->action != Interaction::Pending)
        return false;
    const auto mouse = g_pInputManager->getMouseCoordsInternal();
    if (mouse.distanceSq(press->origin) <= press->threshold * press->threshold)
        return true;
    return !start_window_drag();
}

PHLWINDOW HTManager::dragged_window() const {
    if (!press || press->action != Interaction::Dragging)
        return nullptr;
    const auto target = g_layoutManager->dragController()->target();
    const auto window = press->window.lock();
    return target && target->window() == window
            && g_layoutManager->dragController()->mode() == MBIND_MOVE
        ? window
        : nullptr;
}

float HTManager::drag_preview_scale(PHLWINDOW window, float layout_scale) {
    if (!press || !window || window != press->window.lock())
        return layout_scale;
    return HTGeometry::drag_scale(
        layout_scale,
        press->tiled_width,
        window->getWindowMainSurfaceBox().w
    );
}

bool HTManager::start_window_drag() {
    // Native focus and cursor changes can synchronously deliver more motion.
    press->action = Interaction::Consumed;
    const auto view = get_view_from_id(press->monitor);
    const auto monitor = view ? view->get_monitor() : nullptr;
    const auto workspace = workspace_for_monitor(press->workspace, monitor);
    const auto window = press->window.lock();
    if (!monitor || monitor->m_activeSpecialWorkspace || !view->active || view->closing
        || !workspace || !window || !window->mapped() || window->m_workspace != workspace
        || !window->layoutTarget() || g_layoutManager->dragController()->target()
        || view->layout->get_global_ws_box(press->workspace).empty()
        || view->layout->drag_window_scale() <= 0)
        return false;

    const auto grab = view->layout->global_to_local_ws_unscaled(press->origin, press->workspace)
        + monitor->m_position;
    if (!Fullscreen::controller()->isFullscreen(window)
        && window->presentation().checkInputOnDecorations(INPUT_TYPE_DRAG_START, grab))
        return false;

    const auto mouse = g_pInputManager->getMouseCoordsInternal();
    press->previous = monitor->m_activeWorkspace;
    press->source = workspace;
    press->original_box = window->layoutTarget()->position();
    press->floating = window->isFloating();
    press->fullscreen = Fullscreen::controller()->getFullscreenModes(window);
    press->layout_fullscreen = Fullscreen::controller()->layoutManagedFS(window);
    if (!press->floating && press->fullscreen.internal == Fullscreen::FSMODE_NONE)
        press->tiled_width = window->getWindowMainSurfaceBox().w;

    monitor->changeWorkspace(workspace, true);
    Pointer::mgr()->warpTo(grab);
    g_layoutManager->beginDragTarget(window->layoutTarget(), MBIND_MOVE);
    Pointer::mgr()->warpTo(mouse);
    const auto target = g_layoutManager->dragController()->target();
    if (!target || target->window() != window) {
        if (press->previous && press->previous->m_monitor == monitor)
            monitor->changeWorkspace(press->previous, true);
        return false;
    }

    press->action = Interaction::Dragging;
    if (g_layoutManager->dragController()->draggingTiled()) {
        const auto map_position = [&](Vector2D position) {
            const auto projected = view->layout->local_ws_unscaled_to_global(
                position - monitor->m_position,
                press->workspace
            );
            return (projected - press->origin) / view->layout->drag_window_scale() + mouse;
        };
        const auto current = map_position(window->positionAnimation()->value());
        const auto goal = map_position(window->positionAnimation()->goal());
        window->positionAnimation()->setValueAndWarp(current);
        *window->positionAnimation() = goal;
    } else {
        g_pInputManager->simulateMouseMovement();
    }
    return true;
}

bool HTManager::cancel_interaction() {
    if (!press || press->action == Interaction::Consumed
        || press->action == Interaction::Completing)
        return false;

    const auto action = std::exchange(press->action, Interaction::Consumed);
    if (action != Interaction::Dragging)
        return true;

    const auto view = get_view_from_id(press->monitor);
    const auto monitor = view ? view->get_monitor() : nullptr;
    const auto window = press->window.lock();
    const auto target = g_layoutManager->dragController()->target();
    if (window && target && target->window() == window) {
        const auto mouse = g_pInputManager->getMouseCoordsInternal();
        const bool can_restore =
            monitor && window->mapped() && press->source && press->source->m_monitor == monitor;
        if (can_restore) {
            if (window->m_workspace != press->source)
                Desktop::globalWindowController()->moveWindowToWorkspace(window, press->source);
            Pointer::mgr()->warpTo(
                view->layout->global_to_local_ws_unscaled(press->origin, press->workspace)
                + monitor->m_position
            );
            target->setPositionGlobal(press->original_box);
        }
        g_layoutManager->endDragTarget();
        if (can_restore && window->mapped()) {
            if (press->floating && window->isFloating())
                g_layoutManager->setTargetGeom(press->original_box, window->layoutTarget());
            if (press->fullscreen.internal != Fullscreen::FSMODE_NONE)
                Fullscreen::controller()->setFullscreenMode(
                    window,
                    press->fullscreen.internal,
                    press->fullscreen.client,
                    press->layout_fullscreen
                );
        }
        Pointer::mgr()->warpTo(mouse);
    }
    if (monitor && press->previous && press->previous->m_monitor == monitor)
        monitor->changeWorkspace(press->previous, true);
    return true;
}

bool HTManager::end_window_drag() {
    const auto target = g_layoutManager->dragController()->target();
    const auto dragged_window = press->window.lock();
    if (!target || !dragged_window || !dragged_window->mapped()
        || target->window() != dragged_window
        || g_layoutManager->dragController()->mode() != MBIND_MOVE)
        return false;

    const auto cursor_view = get_view_from_cursor();
    const auto cursor_monitor = cursor_view ? cursor_view->get_monitor() : nullptr;
    if (!cursor_monitor || cursor_monitor->m_activeSpecialWorkspace)
        return false;
    // Undo the internal source selection before committing a real workspace change.
    if (const auto source = get_view_from_id(press->monitor); source && press->previous) {
        if (const auto monitor = source->get_monitor();
            monitor && press->previous->m_monitor == monitor)
            monitor->changeWorkspace(press->previous, true);
    }
    if (!cursor_view->active || cursor_view->closing
        || !cursor_view->layout->should_manage_mouse()) {
        if (press->unified)
            return false;
        // The desktop outside a linear strip accepts a native drop.
        const auto destination = cursor_monitor->m_activeWorkspace;
        if (!destination || destination->m_monitor != cursor_monitor)
            return false;
        if (dragged_window->m_workspace != destination)
            Desktop::globalWindowController()->moveWindowToWorkspace(dragged_window, destination);
        g_layoutManager->endDragTarget();
        return true;
    }

    const auto mouse_coords = g_pInputManager->getMouseCoordsInternal();
    auto use_mouse_coords = mouse_coords;
    auto workspace_id = cursor_view->layout->get_ws_id_from_global(mouse_coords);
    if (workspace_id == WORKSPACE_INVALID && !press->unified) {
        workspace_id = get_ws_id(dragged_window->m_workspace);
        const auto tile = cursor_view->layout->get_global_ws_box(workspace_id);
        if (tile.empty())
            return false;
        use_mouse_coords = tile.closestPoint(mouse_coords);
    }
    const auto cursor_workspace = workspace_for_monitor(workspace_id, cursor_monitor, true);
    if (!cursor_workspace)
        return false;

    cursor_monitor->changeWorkspace(cursor_workspace, false, true, true);
    Desktop::globalWindowController()->moveWindowToWorkspace(dragged_window, cursor_workspace);
    cursor_workspace->ready();

    // Inverts the scale-around-mouse remap that start_window_drag applies for
    // tiled drags; without it, the post-close m_realPosition reads as
    // workspace-local (0, 0) and the window snaps to the cell's corner.
    const bool dragging_tiled = g_layoutManager->dragController()->draggingTiled();
    const Vector2D drag_pos = dragged_window->positionAnimation()->value();
    if (dragging_tiled) {
        const Vector2D drop_pos =
            cursor_view->layout->global_to_local_ws_unscaled(
                (drag_pos - use_mouse_coords) * cursor_view->layout->drag_window_scale()
                    + use_mouse_coords,
                get_ws_id(cursor_workspace)
            )
            + cursor_monitor->m_position;
        dragged_window->positionAnimation()->setValueAndWarp(drop_pos);
    }

    const Vector2D workspace_coords = cursor_view->layout->global_to_local_ws_unscaled(
                                          use_mouse_coords,
                                          get_ws_id(cursor_workspace)
                                      )
        + cursor_monitor->m_position;

    // Where the size-preserving preview was drawn, in workspace coordinates, so the re-tile
    // animation starts from what the user saw instead of Hyprland's shrunken float geometry.
    std::optional<CBox> preview_box;
    if (dragging_tiled && press->tiled_width > 0) {
        // Same box the layout renders: scaled about the real cursor, not the snapped drop point.
        const float scale =
            drag_preview_scale(dragged_window, cursor_view->layout->drag_window_scale());
        const Vector2D shown_pos = (drag_pos - mouse_coords) * scale + mouse_coords;
        const Vector2D shown_local = cursor_view->layout->global_to_local_ws_unscaled(
            shown_pos,
            get_ws_id(cursor_workspace)
        );
        preview_box = CBox {
            shown_local + cursor_monitor->m_position,
            dragged_window->sizeAnimation()->value() * drag_preview_scale(dragged_window, 1.F)
        };
    }

    Pointer::mgr()->warpTo(workspace_coords);
    g_pInputManager->simulateMouseMovement();
    // After the simulated motion, which rewrites the drag geometry.
    if (preview_box) {
        dragged_window->positionAnimation()->setValueAndWarp(preview_box->pos());
        dragged_window->sizeAnimation()->setValueAndWarp(preview_box->size());
    }
    g_layoutManager->endDragTarget();
    Pointer::mgr()->warpTo(mouse_coords);

    // The re-tile animation replaces Hyprland's cross-workspace fade.
    dragged_window->presentation()
        .alpha(Desktop::View::WINDOW_ALPHA_MOVE_TO_WORKSPACE)
        ->setValueAndWarp(1.0);
    dragged_window->presentation()
        .alpha(Desktop::View::WINDOW_ALPHA_MOVE_FROM_WORKSPACE)
        ->setValueAndWarp(1.0);

    return true;
}

bool HTManager::exit_to_workspace() {
    const PHTVIEW cursor_view = get_view_from_cursor();
    if (cursor_view == nullptr)
        return false;

    if (!cursor_view->active || cursor_view->closing || !cursor_view->layout->should_manage_mouse())
        return false;

    const bool close_all = HTConfig::value<Config::INTEGER>("mouse_closes_all");
    for (const auto& view : views) {
        if (!view || !view->active || view->closing || (!close_all && view != cursor_view))
            continue;
        view->hide(true);
    }
    return true;
}

bool HTManager::on_key(IKeyboard::SKeyEvent event) {
    if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED)
        return jump_pressed_keys.erase(event.keycode) > 0;

    if (event.state != WL_KEYBOARD_KEY_STATE_PRESSED)
        return false;

    if (event.keycode == KEY_ESC && cancel_interaction()) {
        jump_pressed_keys.insert(event.keycode);
        return true;
    }

    if (!HTConfig::value<Config::INTEGER>("jump:enabled"))
        return false;

    // Leave compositor shortcuts available, including the overview toggle.
    if (g_pInputManager->getModsFromAllKBs()
        & (Input::HL_MODIFIER_CTRL | Input::HL_MODIFIER_ALT | Input::HL_MODIFIER_META))
        return false;

    const PHTVIEW cursor_view = get_view_from_cursor();
    if (cursor_view == nullptr || !cursor_view->active)
        return false;

    std::optional<size_t> index;
    bool resolved_keyboard = false;
    for (const auto& keyboard : g_pInputManager->m_keyboards) {
        if (keyboard == nullptr || keyboard->m_xkbState == nullptr
            || !keyboard->getPressed(event.keycode))
            continue;

        resolved_keyboard = true;
        const xkb_keysym_t keysym =
            xkb_keysym_to_lower(xkb_state_key_get_one_sym(keyboard->m_xkbState, event.keycode + 8));
        if (keysym >= XKB_KEY_1 && keysym <= XKB_KEY_9)
            index = keysym - XKB_KEY_1;
        else if (keysym == XKB_KEY_0)
            index = 9;
        else if (keysym >= XKB_KEY_a && keysym <= XKB_KEY_z)
            index = 10 + keysym - XKB_KEY_a;
        break;
    }

    // Physical-key fallback for unusual keyboard implementations without XKB state.
    if (!resolved_keyboard) {
        static constexpr std::array<unsigned int, 36> KEYCODES = {
            KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0, KEY_A, KEY_B,
            KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N,
            KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
        };
        for (size_t i = 0; i < KEYCODES.size(); i++) {
            if (KEYCODES[i] == event.keycode) {
                index = i;
                break;
            }
        }
    }

    if (!index.has_value())
        return false;

    const auto target = cursor_view->layout->jump_target(*index);
    if (!target.has_value())
        return false;

    // Keep consuming the matching release even if the close animation has finished by then.
    jump_pressed_keys.insert(event.keycode);

    // Act only on the initial press.
    if (cursor_view->closing)
        return true;

    for (const PHTVIEW& view : views) {
        if (!view || !view->active || view->closing)
            continue;
        if (view == cursor_view)
            view->hide(false, *target);
        else
            view->hide(false);
    }
    return true;
}

void HTManager::swipe_start() {
    swipe_end(true);
    refresh_grid_caches_if_dirty();
    swipe.action = Swipe::Action::Pending;
}

bool HTManager::swipe_update(IPointer::SSwipeUpdateEvent e) {
    using Action = Swipe::Action;
    if (swipe.action == Action::Pending && e.delta != Vector2D {}) {
        // Decide once. A gesture already delivered to Hyprland must stay there.
        swipe.action = Action::Idle;
        const auto view = get_view_from_cursor();
        const auto monitor = view ? view->get_monitor() : nullptr;
        if (!monitor || !monitor->m_activeWorkspace || view->closing || press
            || !HTConfig::value<Config::INTEGER>("gestures:enabled"))
            return false;

        if (e.fingers == HTConfig::value<Config::INTEGER>("gestures:open_fingers")) {
            swipe.direction = HTConfig::value<Config::INTEGER>("gestures:open_positive") ? 1 : -1;
            if (std::abs(e.delta.y) <= std::abs(e.delta.x)
                || (e.delta.y * swipe.direction > 0) != view->active)
                return false;

            swipe.action = Action::Open;
            swipe.was_open = view->active;
            swipe.progress = view->active ? 1.0 : 0.0;
            if (!view->active)
                view->show();
            else if (HTConfig::value<Config::INTEGER>("exit_on_hovered"))
                swipe.target =
                    view->layout->get_ws_id_from_global(g_pInputManager->getMouseCoordsInternal());
        } else if (e.fingers == HTConfig::value<Config::INTEGER>("gestures:move_fingers")
                   && !view->active && view->layout->layout_name() == "grid") {
            swipe.action = Action::Move;
            // Continue from the visible offset when the previous snap is in flight.
            if (view->navigating)
                view->layout->build_overview_layout(HT_VIEW_CLOSED);
            else
                view->layout->init_position();
            view->navigating = true;
        } else {
            return false;
        }

        swipe.view = view;
        swipe.token = view->transition.begin();
        g_pHyprRenderer->damageMonitor(monitor);
        monitor->scheduleFrame();
    }

    if (swipe.action == Action::Idle || swipe.action == Action::Pending)
        return false;
    const auto view = swipe.view.lock();
    if (!view || !view->transition.is_current(swipe.token))
        return true;
    if (swipe.action == Action::Open) {
        const auto distance = HTConfig::positive_float("gestures:open_distance");
        swipe.progress =
            std::clamp(swipe.progress - swipe.direction * e.delta.y / distance, 0., 1.);
        view->layout->close_open_lerp(swipe.progress);
    } else {
        view->layout->on_move_swipe(e.delta);
    }
    return true;
}

void HTManager::swipe_end(bool cancelled) {
    const auto gesture = std::exchange(swipe, {});
    const auto view = gesture.view.lock();
    if (!view || !view->transition.is_current(gesture.token))
        return;
    const auto monitor = view->get_monitor();
    if (!monitor || !monitor->m_activeWorkspace) {
        view->dismiss();
        return;
    }

    if (gesture.action == Swipe::Action::Open) {
        if (cancelled ? gesture.was_open : gesture.progress >= 0.5) {
            view->show(false);
        } else {
            // A peek that returns to the desktop must never select a hovered tile.
            const auto target = gesture.target == WORKSPACE_INVALID
                ? get_ws_id(monitor->m_activeWorkspace)
                : gesture.target;
            view->hide(false, target);
            if (view->active && !view->closing)
                view->dismiss();
        }
    } else if (cancelled || !view->move_id(view->layout->on_move_swipe_end(), false)) {
        view->navigating = false;
        view->layout->init_position();
        g_pHyprRenderer->damageMonitor(monitor);
        monitor->scheduleFrame();
    }
}
