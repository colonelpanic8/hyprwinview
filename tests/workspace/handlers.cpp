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

#include "overview/keys.hpp"
#include "workspace/limits.hpp"

using Hyprutils::Math::Vector2D;
template <typename T>
using SP = std::shared_ptr<T>;

namespace Event {
    struct SCallbackInfo {
        bool cancelled = false;
    };
}
constexpr unsigned WL_POINTER_BUTTON_STATE_PRESSED = 1;

using WORKSPACEID                                    = long;
constexpr WORKSPACEID WORKSPACE_INVALID              = -1;
constexpr unsigned    WL_KEYBOARD_KEY_STATE_RELEASED = 0;
constexpr unsigned    WL_KEYBOARD_KEY_STATE_PRESSED  = 1;

namespace Input {
    constexpr unsigned HL_MODIFIER_SHIFT = 1 << 0;
    constexpr unsigned HL_MODIFIER_CTRL  = 1 << 2;
    constexpr unsigned HL_MODIFIER_ALT   = 1 << 3;
    constexpr unsigned HL_MODIFIER_META  = 1 << 6;
} // namespace Input

namespace Config {
    using INTEGER = int64_t;
}

namespace HTConfig {
    bool            close_all = true;
    bool            unified   = false;

    Config::INTEGER gesturesOpenFingers() {
        return 4;
    }
    Config::INTEGER gesturesMoveFingers() {
        return 3;
    }
    int dragButton() {
        return BTN_LEFT;
    }
    int selectButton() {
        return BTN_RIGHT;
    }
    bool clickDragEnabled() {
        return unified;
    }
    int clickDragThreshold() {
        return 6;
    }
    bool mouseClosesAll() {
        return close_all;
    }
    bool jumpEnabled() {
        return true;
    }
    bool gesturesEnabled() {
        return true;
    }
    bool gesturesOpenPositive() {
        return true;
    }
    bool exitOnHovered() {
        return true;
    }
    float positiveOpenDistance() {
        return 300.f;
    }
} // namespace HTConfig

struct IPointer {
    struct SButtonEvent {
        unsigned button;
        unsigned state;
    };
    struct SSwipeEndEvent {
        bool cancelled;
    };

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

    bool       m_enabled  = true;
    xkb_state* m_xkbState = nullptr;

    bool       getPressed(unsigned) const {
        return true;
    }
};

struct InputManager {
    std::vector<std::shared_ptr<IKeyboard>> m_keyboards;
    unsigned                                modifiers = 0;
    Vector2D                                mouse;

    Vector2D                                getMouseCoordsInternal() const {
        return mouse;
    }

    unsigned getModsFromAllKBs() const {
        return modifiers;
    }
} input_manager;

auto* g_pInputManager = &input_manager;

struct LayoutManager {
    bool           dragging = false;

    LayoutManager* dragController() {
        return this;
    }

    bool target() const {
        return dragging;
    }
} layout_manager;

auto*       g_layoutManager    = &layout_manager;
WORKSPACEID selected_workspace = WORKSPACE_INVALID;

struct Workspace {
    WORKSPACEID id;

    void        ready() {}
};

using PHLWORKSPACE = std::shared_ptr<Workspace>;

namespace HT {
    WORKSPACEID workspace_id(const PHLWORKSPACE& workspace) {
        return workspace->id;
    }
}

struct Monitor {
    int          m_id              = 0;
    PHLWORKSPACE m_activeWorkspace = std::make_shared<Workspace>(1);

    void         changeWorkspace(PHLWORKSPACE workspace) {
        m_activeWorkspace  = workspace;
        selected_workspace = workspace->id;
    }

    void scheduleFrame() {}
};

using PHLMONITOR = std::shared_ptr<Monitor>;

namespace HT {
    PHLWORKSPACE workspace_for_monitor(WORKSPACEID id, PHLMONITOR monitor, bool create) {
        return create && monitor && id > 0 ? std::make_shared<Workspace>(id) : nullptr;
    }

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
    std::string_view name   = "grid";
    int              resets = 0;
    Vector2D         swipe;
    float            progress = 0;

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

    void                            init_position() {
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

    int  hides = 0;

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
    int                     monitor_id = 0;
    HT::CTransition         transition;
    bool                    active = false, closing = false, navigating = false;
    std::shared_ptr<Layout> layout  = std::make_shared<Layout>();
    PHLMONITOR              monitor = std::make_shared<Monitor>();

    PHLMONITOR              get_monitor() {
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
    void                 swipe_start();
    bool                 swipe_update(IPointer::SSwipeUpdateEvent e);
    void                 swipe_end(bool cancelled);

    void                 refresh_grid_caches_if_dirty() {}

    std::vector<PHTVIEW> views;

    PHTVIEW              get_view_from_cursor() {
        return views.front();
    }

    enum class Interaction {
        Pending,
        Dragging,
        Completing,
        Consumed
    };

    struct MousePress {
        unsigned    button    = 0;
        Interaction action    = Interaction::Consumed;
        int         monitor   = 0;
        WORKSPACEID workspace = WORKSPACE_INVALID;
        Vector2D    origin{};
        double      threshold = 0;
        bool        unified   = false;
        bool        window    = false;
    };

    std::optional<MousePress> press;

    bool                      get_window_from_cursor(bool) {
        return true;
    }

    bool start_window_drag() {
        press->action           = Interaction::Dragging;
        layout_manager.dragging = true;
        return true;
    }

    bool end_window_drag() {
        layout_manager.dragging = false;
        return true;
    }

    bool cancel_interaction() {
        if (!press || press->action == Interaction::Completing ||
            press->action == Interaction::Consumed)
            return false;
        press->action           = Interaction::Consumed;
        layout_manager.dragging = false;
        return true;
    }

    void hide_all_views() {}

    bool press_button(uint32_t button);
    void release_button(uint32_t button, bool cancelled);
    void dismiss_all();
    bool on_mouse_move();
    bool has_active_view();
    bool exit_to_workspace();
    bool on_key_press(const IKeyboard::SKeyEvent& event);
};

HTManager*  ht_manager = nullptr;

static void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct SeatManager {
    std::weak_ptr<IKeyboard> m_keyboard;
} seat;
auto* g_pSeatManager = &seat;

struct SessionLockManager {
    bool locked = false;

    bool isSessionLocked() const {
        return locked;
    }
} sessionLock;
auto*                     g_pSessionLockManager = &sessionLock;

Winview::CConsumedKeys    g_consumedKeys;
Winview::CConsumedButtons g_consumedButtons;

struct WindowOverview {
    int  presses = 0;
    int  clicks  = 0;
    bool handleKeyPress(const IKeyboard::SKeyEvent& event) {
        ++presses;
        g_consumedKeys.press(event.keycode, Winview::EKeyAction::SWALLOW);
        return true;
    }
    void handleKeyRelease(uint32_t) {}
    void selectAt(Vector2D) {
        ++clicks;
    }
} windowOverview;

WindowOverview* g_pWindowOverview = nullptr;

void            closeWindowOverviewImmediately() {
    g_pWindowOverview = nullptr;
}

#include "handlers.inc"

static bool key(IKeyboard::SKeyEvent event, bool cancelled = false) {
    Event::SCallbackInfo info{cancelled};
    handleOverviewKey(event, info);
    return info.cancelled;
}

static bool button(unsigned id, bool pressed, bool cancelled = false) {
    Event::SCallbackInfo info{cancelled};
    handleOverviewButton({id, static_cast<unsigned>(pressed)}, info);
    return info.cancelled;
}

static void check_mode_switches() {
    HTManager manager;
    ht_manager    = &manager;
    auto view     = std::make_shared<HTView>();
    manager.views = {view};
    view->show();
    check(key({KEY_2, WL_KEYBOARD_KEY_STATE_PRESSED}, true) && !view->closing,
          "a previously cancelled key must not jump");
    check(button(BTN_LEFT, true, true) && !manager.press,
          "a previously cancelled press must not start a drag");
    check(!key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}) && !button(BTN_LEFT, false),
          "unowned releases must not be consumed");

    check(button(BTN_LEFT, true) && layout_manager.dragging, "start workspace drag");
    manager.dismiss_all();
    g_pWindowOverview = &windowOverview;
    check(!layout_manager.dragging && button(BTN_LEFT, false) && !windowOverview.clicks,
          "switching to windows cancels the drag and pairs its release");
    check(!button(BTN_LEFT, false), "a second release passes through");

    check(key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}) && button(BTN_RIGHT, true),
          "window mode accepts input");
    view->show();
    check(!g_pWindowOverview && !view->closing, "workspace mode replaces window mode");
    check(key({KEY_1, WL_KEYBOARD_KEY_STATE_RELEASED}) && button(BTN_RIGHT, false) &&
              !view->closing,
          "window releases stay paired after switching to workspaces");
    check(key({KEY_2, WL_KEYBOARD_KEY_STATE_PRESSED}) && view->closing, "select workspace");
    manager.dismiss_all();
    g_pWindowOverview = &windowOverview;
    check(key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}) && windowOverview.presses == 1,
          "a jump release after a switch cannot act on the window overview");

    sessionLock.locked = true;
    resetOverviewInput();
    check(!key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}) && !button(BTN_LEFT, true),
          "locked session keeps key and button input");
    sessionLock.locked = false;
    closeWindowOverviewImmediately();
    view->show();
    HTConfig::unified = true;
    check(button(BTN_LEFT, true) && button(BTN_LEFT, false, true) && !view->closing &&
              !manager.press,
          "a cancelled release cannot select a pending click");
    HTConfig::unified = false;
    manager.dismiss_all();
}

static void check_swipes() {
    HTManager manager;
    ht_manager    = &manager;
    auto view     = std::make_shared<HTView>();
    auto other    = std::make_shared<HTView>();
    manager.views = {view, other};

    manager.swipe_start();
    check(!manager.swipe_update({4, {40, -1}}), "horizontal motion stays with the client");
    check(!manager.swipe_update({4, {0, -250}}), "cannot claim a gesture halfway through");
    manager.swipe_end(false);
    check(!view->active, "ignored gesture must not open the overview");

    manager.swipe_start();
    check(manager.swipe_update({3, {-200, 0}}),
          "consume first movement before Hyprland handles it");
    std::swap(manager.views[0], manager.views[1]);
    manager.swipe_update({3, {-30, 0}});
    check(view->layout->swipe.x == -230 && !other->navigating, "swipe belongs to one output");
    Event::SCallbackInfo end_info;
    on_swipe_end({true}, end_info);
    check(!end_info.cancelled, "the compositor must receive the end of a claimed swipe");
    check(!view->navigating && HT::workspace_id(view->monitor->m_activeWorkspace) == 1,
          "cancelling a move must not select the nearest workspace");
    std::swap(manager.views[0], manager.views[1]);

    view->navigating = true;
    const int resets = view->layout->resets;
    manager.swipe_start();
    manager.swipe_update({3, {-25, 0}});
    check(view->layout->resets == resets, "continue a pending snap without resetting the offset");
    manager.swipe_end(false);
    check(HT::workspace_id(view->monitor->m_activeWorkspace) == 2, "commit the nearest workspace");
    view->navigating = false;

    input_manager.mouse = {5, 5};
    view->layout->name  = "linear";
    manager.swipe_start();
    check(!manager.swipe_update({3, {20, 0}}), "linear layout has no move gesture");
    manager.swipe_end(false);
    manager.swipe_start();
    check(manager.swipe_update({4, {0, -320}}), "consume the first open motion");
    check(view->layout->progress == 1.f, "a full swipe reaches the open endpoint");
    manager.swipe_end(true);
    check(!manager.has_active_view() && HT::workspace_id(view->monitor->m_activeWorkspace) == 2,
          "cancelled opening cannot select a hovered workspace");

    view->show();
    manager.swipe_start();
    manager.swipe_update({4, {0, 260}});
    check(!view->closing, "delay leaving the workspace until swipe end");
    manager.swipe_end(true);
    check(manager.has_active_view() && HT::workspace_id(view->monitor->m_activeWorkspace) == 2,
          "cancelled closing must keep the original workspace");
    manager.swipe_start();
    manager.swipe_update({4, {0, 260}});
    view->dismiss();
    manager.swipe_end(false);
    check(!view->active && HT::workspace_id(view->monitor->m_activeWorkspace) == 2,
          "a stale end event must not override dismissal");
}

int main() {
    check_mode_switches();
    check_swipes();
    HTManager manager;
    ht_manager    = &manager;
    auto view     = std::make_shared<HTView>();
    auto other    = std::make_shared<HTView>();
    manager.views = {view, other};

    view->show();
    other->show();
    check(key({KEY_2, WL_KEYBOARD_KEY_STATE_PRESSED}), "plain digit must jump");
    check(selected_workspace == 2 && view->closing && view->layout->hides == 1 && other->closing &&
              other->layout->hides == 1,
          "jump must close all active views");
    check(!manager.has_active_view(), "closing views must allow immediate toggle reopen");
    view->show();
    check(view->active && !view->closing, "reopening during close must stay active");
    other->dismiss();
    other->layout->offset.warp();
    check(!other->active && !other->closing && manager.has_active_view(),
          "dismissing another monitor must not cancel the reopened view");
    check(key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}), "handled release must be consumed");
    check(!key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}), "release consumed only once");

    for (unsigned modifiers :
         {Input::HL_MODIFIER_META, Input::HL_MODIFIER_CTRL, Input::HL_MODIFIER_ALT}) {
        input_manager.modifiers = modifiers;
        int hides               = view->layout->hides;
        check(!key({KEY_K, WL_KEYBOARD_KEY_STATE_PRESSED}), "modified letter must reach keybinds");
        check(view->layout->hides == hides, "modified letter must not select workspace 21");
        check(!key({KEY_K, WL_KEYBOARD_KEY_STATE_RELEASED}),
              "unhandled shortcut release must pass through");
    }
    input_manager.modifiers = 0;
    check(key({KEY_K, WL_KEYBOARD_KEY_STATE_PRESSED}), "plain k must select workspace 21");
    check(selected_workspace == 21, "plain letter maps to correct workspace");
    input_manager.modifiers = Input::HL_MODIFIER_META;
    view->active            = false;
    check(key({KEY_K, WL_KEYBOARD_KEY_STATE_RELEASED}),
          "release remains paired after close or modifier changes");
    input_manager.modifiers = 0;
    check(!key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}), "inactive overview must pass keys through");

    view->show();
    check(key({KEY_0, WL_KEYBOARD_KEY_STATE_PRESSED}), "zero must select workspace 10");
    check(selected_workspace == 10, "zero maps to workspace 10");
    view->layout->offset.warp();
    check(!view->active && !view->closing, "completed close must clear state");
    view->show();
    check(view->active && !view->closing, "reopen after completed close must stay active");
    check(!key({KEY_3, WL_KEYBOARD_KEY_STATE_PRESSED}), "unavailable target must pass through");

    view->hide(false);
    view->show(false);
    view->layout->offset.warp();
    check(view->active && !view->closing, "retargeting without initialization ran a stale close");

    other->show();
    HTConfig::close_all = false;
    check(manager.exit_to_workspace() && view->closing && !other->closing,
          "local mouse selection must leave the other view open");
    HTConfig::close_all = true;
    view->show();
    check(manager.exit_to_workspace() && view->closing && other->closing,
          "default mouse selection must close both views");
    check(!manager.exit_to_workspace(), "closing view must ignore repeated selection");

    view->show();
    layout_manager.dragging = true;
    check(!button(BTN_LEFT, false) && layout_manager.dragging,
          "unmatched release must not end a native drag");
    layout_manager.dragging = false;
    check(button(BTN_LEFT, true) && layout_manager.dragging,
          "the default drag button must start immediately");
    check(!button(BTN_RIGHT, false) && layout_manager.dragging,
          "an unrelated button cannot release a drag");
    check(button(BTN_LEFT, false) && !layout_manager.dragging && !view->closing,
          "dropping must keep the overview open");

    HTConfig::unified   = true;
    input_manager.mouse = {10, 20};
    check(button(BTN_LEFT, true), "unified press must be consumed");
    input_manager.mouse = {16, 20};
    check(manager.on_mouse_move() && !layout_manager.dragging, "threshold is inclusive for clicks");
    check(button(BTN_LEFT, false) && view->closing, "a short click selects");
    view->show();
    button(BTN_LEFT, true);
    input_manager.mouse = {21, 25};
    check(!manager.on_mouse_move() && layout_manager.dragging, "diagonal travel must start a drag");
    check(key({KEY_ESC, WL_KEYBOARD_KEY_STATE_PRESSED}) && !layout_manager.dragging,
          "Escape must cancel a drag");
    check(key({KEY_ESC, WL_KEYBOARD_KEY_STATE_RELEASED}), "pair the Escape release");
    check(button(BTN_LEFT, false) && !view->closing, "cancel must not select");

    input_manager.mouse = {98, 20};
    button(BTN_LEFT, true);
    input_manager.mouse = {101, 20};
    check(button(BTN_LEFT, false) && !view->closing, "do not click a different tile");
    button(BTN_LEFT, true);
    view->hide(false);
    view->show();
    check(button(BTN_LEFT, false) && !view->closing, "pair release across reopen");

    auto context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    check(context != nullptr, "XKB context must initialize");
    xkb_rule_names names{};
    names.layout = "de";
    auto keymap  = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    check(keymap != nullptr, "German XKB keymap must initialize");
    auto state = xkb_state_new(keymap);
    check(state != nullptr, "German XKB state must initialize");
    auto keyboard             = std::make_shared<IKeyboard>();
    keyboard->m_xkbState      = state;
    input_manager.m_keyboards = {keyboard};
    view->show();
    check(!key({KEY_Z, WL_KEYBOARD_KEY_STATE_PRESSED}),
          "German z position produces y, unavailable workspace 35");
    check(key({KEY_Y, WL_KEYBOARD_KEY_STATE_PRESSED}), "German y position produces z");
    check(selected_workspace == 36, "XKB mapping must override physical fallback");
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);

    names.layout = "fr";
    keymap       = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    check(keymap != nullptr, "French XKB keymap must initialize");
    state = xkb_state_new(keymap);
    check(state != nullptr, "French XKB state must initialize");
    keyboard->m_xkbState = state;
    view->show();
    check(!key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}),
          "French unshifted digit position is not a jump label");
    xkb_state_update_mask(state, 1 << xkb_keymap_mod_get_index(keymap, XKB_MOD_NAME_SHIFT), 0, 0, 0,
                          0, 0);
    input_manager.modifiers = Input::HL_MODIFIER_SHIFT;
    check(key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}),
          "Shift must allow typing French numeric jump labels");
    check(selected_workspace == 1, "French shifted digit must select workspace 1");
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);
    std::cout << "swipes, reopen, shortcuts, paired releases and XKB layouts: passed\n";
}
