#pragma once

#include <array>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/helpers/AnimatedVariable.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenTypes.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <memory>
#include <optional>
#include <vector>

#include "overview.hpp"

class HTManager {
  public:
    std::vector<PHTVIEW> views;

    PHTVIEW              get_view_from_monitor(PHLMONITOR pMonitor);
    PHTVIEW              get_view_from_cursor();
    PHTVIEW              get_view_from_id(VIEWID view_id);

    PHLWINDOW            get_window_from_cursor(bool return_focused = true);

    void                 register_monitors();

    void                 show_all_views();
    void                 hide_all_views();
    void                 show_cursor_view();

    void                 mark_grid_caches_dirty();
    void                 refresh_grid_caches_if_dirty();
    void                 refresh_all_grid_caches();
    void                 remove_view_for_monitor_id(MONITORID mid);

    bool                 press_button(uint32_t button);
    void                 release_button(uint32_t button, bool cancelled);
    bool                 cancel_interaction();
    void                 dismiss_all();
    bool                 exit_to_workspace();
    bool                 on_key_press(const IKeyboard::SKeyEvent& event);
    bool                 on_mouse_move();
    PHLWINDOW            dragged_window() const;
    // Hyprland shrinks a tiled window when it floats it for a drag; scale the drag preview so
    // it keeps the width the window had before the drag began.
    float drag_preview_scale(PHLWINDOW window, float layout_scale);

    void  swipe_start();
    bool  swipe_update(IPointer::SSwipeUpdateEvent e);
    void  swipe_end(bool cancelled);

    bool  has_active_view();
    bool  cursor_view_active();

  private:
    struct Swipe {
        enum class Action {
            Idle,
            Pending,
            Open,
            Move
        };
        Action      action = Action::Idle;
        PHTVIEWREF  view;
        uint64_t    token     = 0;
        double      progress  = 0;
        double      direction = 1;
        bool        was_open  = false;
        WORKSPACEID target    = WORKSPACE_INVALID;
    } swipe;

    bool               grid_caches_dirty = true;
    std::array<int, 3> grid_dimensions{};
    enum class Interaction {
        Pending,
        Dragging,
        Completing,
        Consumed
    };

    struct MousePress {
        unsigned int                button    = 0;
        Interaction                 action    = Interaction::Consumed;
        MONITORID                   monitor   = MONITOR_INVALID;
        WORKSPACEID                 workspace = WORKSPACE_INVALID;
        Vector2D                    origin;
        double                      threshold = 0;
        bool                        unified   = false;
        PHLWINDOWREF                window;
        PHLWORKSPACE                previous;
        PHLWORKSPACE                source;
        CBox                        original_box;
        Fullscreen::SFullscreenMode fullscreen;
        bool                        layout_fullscreen = false;
        bool                        floating          = false;
        double                      tiled_width       = 0;
    };

    std::optional<MousePress> press;

    bool                      start_window_drag();
    bool                      end_window_drag();
};

inline std::unique_ptr<HTManager> ht_manager;
