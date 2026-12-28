#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/helpers/AnimatedVariable.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/Texture.hpp>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>

#include "overview.hpp"

struct HTJumpLabelKey {
    char    label     = 0;
    int     font_size = 0;
    int64_t color     = 0;

    bool    operator==(const HTJumpLabelKey&) const = default;
};

struct HTJumpLabelKeyHash {
    size_t operator()(const HTJumpLabelKey& key) const noexcept {
        size_t h = std::hash<char>{}(key.label);
        h ^= std::hash<int>{}(key.font_size) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        h ^= std::hash<int64_t>{}(key.color) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    }
};

class HTManager {
  public:
    HTManager();

    std::vector<PHTVIEW> views;

    PHTVIEW              get_view_from_monitor(PHLMONITOR pMonitor);
    PHTVIEW              get_view_from_cursor();
    PHTVIEW              get_view_from_id(VIEWID view_id);

    PHLWINDOW            get_window_from_cursor(bool return_focused = true);

    void                 reset();

    void                 show_all_views();
    void                 hide_all_views();
    void                 hide_all_views_immediately();
    void                 show_cursor_view();

    void                 register_monitors();
    void                 refresh_all_grid_caches(bool enforce_rules = true);
    void                 mark_grid_caches_dirty();
    void                 refresh_grid_caches_if_dirty(bool enforce_rules = true);
    void                 remove_view_for_monitor_id(MONITORID mid);

    // Begins or ends a window drag like Hyprland's mouse binds.
    void change_mouse_bind_mode(eMouseBindMode mode);
    bool start_window_drag();
    bool end_window_drag();
    bool exit_to_workspace();
    bool on_key(IKeyboard::SKeyEvent event);
    bool on_mouse_move();
    bool on_mouse_axis(double delta);
    // Hyprland shrinks a tiled window when it floats it for a drag; scale the drag preview so
    // it keeps the width the window had before the drag began.
    float drag_preview_scale(PHLWINDOW window, float layout_scale);

    enum swipe_state_t {
        HT_SWIPE_OPEN,
        HT_SWIPE_MOVE,
        HT_SWIPE_NONE,
    };

    swipe_state_t                swipe_state;
    float                        swipe_amt;
    std::unordered_set<uint32_t> jump_pressed_keys;
    void                         swipe_start();
    bool                         swipe_update(IPointer::SSwipeUpdateEvent e);
    bool                         swipe_end();

    bool                         has_active_view();
    bool                         cursor_view_active();

    // Rasterized jump labels, owned here so the GL textures are released at plugin exit.
    std::unordered_map<HTJumpLabelKey, SP<Render::ITexture>, HTJumpLabelKeyHash>
        jump_label_textures;

  private:
    bool         grid_caches_dirty = false;
    PHLWINDOWREF drag_window;
    Vector2D     drag_window_size;
};
