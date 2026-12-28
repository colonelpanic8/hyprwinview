#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

#include <array>
#include <cstdlib>
#include <functional>
#include <hyprutils/animation/AnimatedVariable.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "limits.hpp"

using Hyprutils::Math::Vector2D;
using WORKSPACEID = long;
constexpr WORKSPACEID WORKSPACE_INVALID = -1;
constexpr unsigned WL_KEYBOARD_KEY_STATE_RELEASED = 0;
constexpr unsigned WL_KEYBOARD_KEY_STATE_PRESSED = 1;

namespace Input {
constexpr unsigned HL_MODIFIER_SHIFT = 1 << 0;
constexpr unsigned HL_MODIFIER_CTRL = 1 << 2;
constexpr unsigned HL_MODIFIER_ALT = 1 << 3;
constexpr unsigned HL_MODIFIER_META = 1 << 6;
} // namespace Input

namespace Config {
using INTEGER = int64_t;
}

namespace HTConfig {
bool close_all = true;
bool unified = false;

template<class T>
T value(std::string_view key) {
    if (key == "gestures:open_fingers")
        return 4;
    if (key == "gestures:move_fingers")
        return 3;
    if (key == "drag_button")
        return BTN_LEFT;
    if (key == "select_button")
        return BTN_RIGHT;
    if (key == "click_drag_enabled")
        return unified;
    if (key == "click_drag_threshold")
        return 6;
    return key == "mouse_closes_all" ? close_all : 1;
}

float positive_float(std::string_view) {
    return 300.f;
}
} // namespace HTConfig

struct IPointer {
    struct SSwipeUpdateEvent {
        unsigned fingers;
        Vector2D delta;
    };
};

struct IKeyboard {
    struct SKeyEvent {
        unsigned keycode;
        unsigned state;
    };

    xkb_state* m_xkbState = nullptr;

    bool getPressed(unsigned) const {
        return true;
    }
};

struct InputManager {
    std::vector<std::shared_ptr<IKeyboard>> m_keyboards;
    unsigned modifiers = 0;
    Vector2D mouse;

    Vector2D getMouseCoordsInternal() const {
        return mouse;
    }

    unsigned getModsFromAllKBs() const {
        return modifiers;
    }
} input_manager;

auto* g_pInputManager = &input_manager;

struct LayoutManager {
    bool dragging = false;

    LayoutManager* dragController() {
        return this;
    }

    bool target() const {
        return dragging;
    }
} layout_manager;

auto* g_layoutManager = &layout_manager;
WORKSPACEID selected_workspace = WORKSPACE_INVALID;

struct Workspace {
    WORKSPACEID id;

    void ready() {}
};

using PHLWORKSPACE = std::shared_ptr<Workspace>;

WORKSPACEID get_ws_id(const PHLWORKSPACE& workspace) {
    return workspace->id;
}

struct Monitor {
    int m_id = 0;
    PHLWORKSPACE m_activeWorkspace = std::make_shared<Workspace>(1);

    void changeWorkspace(PHLWORKSPACE workspace) {
        m_activeWorkspace = workspace;
        selected_workspace = workspace->id;
    }

    void scheduleFrame() {}
};

using PHLMONITOR = std::shared_ptr<Monitor>;

PHLWORKSPACE workspace_for_monitor(WORKSPACEID id, PHLMONITOR monitor, bool create) {
    return create && monitor && id > 0 ? std::make_shared<Workspace>(id) : nullptr;
}

struct Renderer {
    void damageMonitor(PHLMONITOR) {}
} renderer;

auto* g_pHyprRenderer = &renderer;

namespace Pointer::Cursor {
constexpr int CURSOR_OVERRIDE_UNKNOWN = 0;

struct Controller {
    void setOverride(const char*, int) {}

    void unsetOverride(int) {}
} controller;

auto* overrideController = &controller;
} // namespace Pointer::Cursor

struct AnimationContext {};

constexpr int HT_VIEW_CLOSED = 0;

struct Layout {
    std::string_view name = "grid";
    int resets = 0;
    Vector2D swipe;
    float progress = 0;

    std::string_view layout_name() const {
        return name;
    }

    void build_overview_layout(int) {}

    void close_open_lerp(float value) {
        progress = value;
    }

    void on_move_swipe(Vector2D delta) {
        swipe += delta;
    }

    WORKSPACEID on_move_swipe_end() const {
        return 2;
    }

    Hyprutils::Animation::CGenericAnimatedVariable<float, AnimationContext> offset;
    std::unordered_set<WORKSPACEID> targets = {1, 2, 10, 21, 36};

    void init_position() {
        resets++;
        swipe = {};
        offset.setValueAndWarp(1.f);
    }

    bool should_manage_mouse() const {
        return true;
    }

    WORKSPACEID get_ws_id_from_global(Vector2D point) const {
        return point.x < 100 ? 1 : 2;
    }

    int hides = 0;

    void on_hide(Hyprutils::Animation::CBaseAnimatedVariable::CallbackFun callback) {
        hides++;
        offset = 1.f;
        offset.setCallbackOnEnd(callback);
    }

    void on_show() {
        offset = 0.f;
    }

    std::optional<WORKSPACEID> jump_target(size_t index) const {
        const auto id = static_cast<WORKSPACEID>(index) + 1;
        return targets.contains(id) ? std::optional(id) : std::nullopt;
    }
};

struct HTView {
    int monitor_id = 0;
    HT::CTransition transition;
    bool active = false, closing = false, navigating = false;
    std::shared_ptr<Layout> layout = std::make_shared<Layout>();
    PHLMONITOR monitor = std::make_shared<Monitor>();

    PHLMONITOR get_monitor() {
        return monitor;
    }

    bool move_id(WORKSPACEID id, bool) {
        monitor->changeWorkspace(std::make_shared<Workspace>(id));
        return true;
    }

    void show(bool recalculate = true);

    void do_exit_behavior(bool) {}

    void dismiss();

    void hide(bool exit_on_mouse, std::optional<WORKSPACEID> target_workspace = std::nullopt);
};

using PHTVIEW = std::shared_ptr<HTView>;

using PHTVIEWREF = std::weak_ptr<HTView>;

struct HTManager {
#include "swipe.inc"
    void swipe_start();
    bool swipe_update(IPointer::SSwipeUpdateEvent e);
    void swipe_end(bool cancelled);

    void refresh_grid_caches_if_dirty() {}

    std::vector<PHTVIEW> views;
    std::unordered_set<unsigned> jump_pressed_keys;

    PHTVIEW get_view_from_cursor() {
        return views.front();
    }

    enum class Interaction { Pending, Dragging, Completing, Consumed };

    struct MousePress {
        unsigned button = 0;
        Interaction action = Interaction::Consumed;
        int monitor = 0;
        WORKSPACEID workspace = WORKSPACE_INVALID;
        Vector2D origin;
        double threshold = 0;
        bool unified = false;
        bool window = false;
    };

    std::optional<MousePress> press;

    bool get_window_from_cursor(bool) {
        return true;
    }

    bool start_window_drag() {
        press->action = Interaction::Dragging;
        layout_manager.dragging = true;
        return true;
    }

    bool end_window_drag() {
        layout_manager.dragging = false;
        return true;
    }

    bool cancel_interaction() {
        if (!press || press->action == Interaction::Completing
            || press->action == Interaction::Consumed)
            return false;
        press->action = Interaction::Consumed;
        layout_manager.dragging = false;
        return true;
    }

    void hide_all_views() {}

    bool on_mouse_button(unsigned button, bool pressed);
    bool on_mouse_move();
    bool has_active_view();
    bool exit_to_workspace();
    bool on_key(IKeyboard::SKeyEvent event);
};

HTManager* ht_manager = nullptr;

static void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
