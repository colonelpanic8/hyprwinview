static void check_swipes() {
    HTManager manager;
    ht_manager = &manager;
    auto view = std::make_shared<HTView>();
    auto other = std::make_shared<HTView>();
    manager.views = {view, other};

    manager.swipe_start();
    check(!manager.swipe_update({4, {40, -1}}), "horizontal motion stays with the client");
    check(!manager.swipe_update({4, {0, -250}}), "cannot claim a gesture halfway through");
    manager.swipe_end(false);
    check(!view->active, "ignored gesture must not open the overview");

    manager.swipe_start();
    check(
        manager.swipe_update({3, {-200, 0}}),
        "consume first movement before Hyprland handles it"
    );
    std::swap(manager.views[0], manager.views[1]);
    manager.swipe_update({3, {-30, 0}});
    check(view->layout->swipe.x == -230 && !other->navigating, "swipe belongs to one output");
    manager.swipe_end(true);
    check(
        !view->navigating && get_ws_id(view->monitor->m_activeWorkspace) == 1,
        "cancelling a move must not select the nearest workspace"
    );
    std::swap(manager.views[0], manager.views[1]);

    view->navigating = true;
    const int resets = view->layout->resets;
    manager.swipe_start();
    manager.swipe_update({3, {-25, 0}});
    check(view->layout->resets == resets, "continue a pending snap without resetting the offset");
    manager.swipe_end(false);
    check(get_ws_id(view->monitor->m_activeWorkspace) == 2, "commit the nearest workspace");
    view->navigating = false;

    input_manager.mouse = {5, 5};
    view->layout->name = "linear";
    manager.swipe_start();
    check(!manager.swipe_update({3, {20, 0}}), "linear layout has no move gesture");
    manager.swipe_end(false);
    manager.swipe_start();
    check(manager.swipe_update({4, {0, -320}}), "consume the first open motion");
    check(view->layout->progress == 1.f, "a full swipe reaches the open endpoint");
    manager.swipe_end(true);
    check(
        !manager.has_active_view() && get_ws_id(view->monitor->m_activeWorkspace) == 2,
        "cancelled opening cannot select a hovered workspace"
    );

    view->show();
    manager.swipe_start();
    manager.swipe_update({4, {0, 260}});
    check(!view->closing, "delay leaving the workspace until swipe end");
    manager.swipe_end(true);
    check(
        manager.has_active_view() && get_ws_id(view->monitor->m_activeWorkspace) == 2,
        "cancelled closing must keep the original workspace"
    );
    manager.swipe_start();
    manager.swipe_update({4, {0, 260}});
    view->dismiss();
    manager.swipe_end(false);
    check(
        !view->active && get_ws_id(view->monitor->m_activeWorkspace) == 2,
        "a stale end event must not override dismissal"
    );
}

int main() {
    check_swipes();
    HTManager manager;
    ht_manager = &manager;
    auto view = std::make_shared<HTView>();
    auto other = std::make_shared<HTView>();
    manager.views = {view, other};

    view->show();
    other->show();
    check(manager.on_key({KEY_2, WL_KEYBOARD_KEY_STATE_PRESSED}), "plain digit must jump");
    check(
        selected_workspace == 2 && view->closing && view->layout->hides == 1 && other->closing
            && other->layout->hides == 1,
        "jump must close all active views"
    );
    check(!manager.has_active_view(), "closing views must allow immediate toggle reopen");
    view->show();
    check(view->active && !view->closing, "reopening during close must stay active");
    other->dismiss();
    other->layout->offset.warp();
    check(
        !other->active && !other->closing && manager.has_active_view(),
        "dismissing another monitor must not cancel the reopened view"
    );
    check(
        manager.on_key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}),
        "handled release must be consumed"
    );
    check(!manager.on_key({KEY_2, WL_KEYBOARD_KEY_STATE_RELEASED}), "release consumed only once");

    for (unsigned modifiers :
         {Input::HL_MODIFIER_META, Input::HL_MODIFIER_CTRL, Input::HL_MODIFIER_ALT}) {
        input_manager.modifiers = modifiers;
        int hides = view->layout->hides;
        check(
            !manager.on_key({KEY_K, WL_KEYBOARD_KEY_STATE_PRESSED}),
            "modified letter must reach keybinds"
        );
        check(view->layout->hides == hides, "modified letter must not select workspace 21");
        check(
            !manager.on_key({KEY_K, WL_KEYBOARD_KEY_STATE_RELEASED}),
            "unhandled shortcut release must pass through"
        );
    }
    input_manager.modifiers = 0;
    check(
        manager.on_key({KEY_K, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "plain k must select workspace 21"
    );
    check(selected_workspace == 21, "plain letter maps to correct workspace");
    input_manager.modifiers = Input::HL_MODIFIER_META;
    view->active = false;
    check(
        manager.on_key({KEY_K, WL_KEYBOARD_KEY_STATE_RELEASED}),
        "release remains paired after close or modifier changes"
    );
    input_manager.modifiers = 0;
    check(
        !manager.on_key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "inactive overview must pass keys through"
    );

    view->show();
    check(manager.on_key({KEY_0, WL_KEYBOARD_KEY_STATE_PRESSED}), "zero must select workspace 10");
    check(selected_workspace == 10, "zero maps to workspace 10");
    view->layout->offset.warp();
    check(!view->active && !view->closing, "completed close must clear state");
    view->show();
    check(view->active && !view->closing, "reopen after completed close must stay active");
    check(
        !manager.on_key({KEY_3, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "unavailable target must pass through"
    );

    view->hide(false);
    view->show(false);
    view->layout->offset.warp();
    check(view->active && !view->closing, "retargeting without initialization ran a stale close");

    other->show();
    HTConfig::close_all = false;
    check(
        manager.exit_to_workspace() && view->closing && !other->closing,
        "local mouse selection must leave the other view open"
    );
    HTConfig::close_all = true;
    view->show();
    check(
        manager.exit_to_workspace() && view->closing && other->closing,
        "default mouse selection must close both views"
    );
    check(!manager.exit_to_workspace(), "closing view must ignore repeated selection");

    view->show();
    layout_manager.dragging = true;
    check(
        !manager.on_mouse_button(BTN_LEFT, false) && layout_manager.dragging,
        "unmatched release must not end a native drag"
    );
    layout_manager.dragging = false;
    check(
        manager.on_mouse_button(BTN_LEFT, true) && layout_manager.dragging,
        "the default drag button must start immediately"
    );
    check(
        !manager.on_mouse_button(BTN_RIGHT, false) && layout_manager.dragging,
        "an unrelated button cannot release a drag"
    );
    check(
        manager.on_mouse_button(BTN_LEFT, false) && !layout_manager.dragging && !view->closing,
        "dropping must keep the overview open"
    );

    HTConfig::unified = true;
    input_manager.mouse = {10, 20};
    check(manager.on_mouse_button(BTN_LEFT, true), "unified press must be consumed");
    input_manager.mouse = {16, 20};
    check(manager.on_mouse_move() && !layout_manager.dragging, "threshold is inclusive for clicks");
    check(manager.on_mouse_button(BTN_LEFT, false) && view->closing, "a short click selects");
    view->show();
    manager.on_mouse_button(BTN_LEFT, true);
    input_manager.mouse = {21, 25};
    check(!manager.on_mouse_move() && layout_manager.dragging, "diagonal travel must start a drag");
    check(
        manager.on_key({KEY_ESC, WL_KEYBOARD_KEY_STATE_PRESSED}) && !layout_manager.dragging,
        "Escape must cancel a drag"
    );
    check(manager.on_key({KEY_ESC, WL_KEYBOARD_KEY_STATE_RELEASED}), "pair the Escape release");
    check(manager.on_mouse_button(BTN_LEFT, false) && !view->closing, "cancel must not select");

    input_manager.mouse = {98, 20};
    manager.on_mouse_button(BTN_LEFT, true);
    input_manager.mouse = {101, 20};
    check(
        manager.on_mouse_button(BTN_LEFT, false) && !view->closing,
        "do not click a different tile"
    );
    manager.on_mouse_button(BTN_LEFT, true);
    view->hide(false);
    view->show();
    check(manager.on_mouse_button(BTN_LEFT, false) && !view->closing, "pair release across reopen");

    auto context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    check(context != nullptr, "XKB context must initialize");
    xkb_rule_names names {};
    names.layout = "de";
    auto keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    check(keymap != nullptr, "German XKB keymap must initialize");
    auto state = xkb_state_new(keymap);
    check(state != nullptr, "German XKB state must initialize");
    auto keyboard = std::make_shared<IKeyboard>();
    keyboard->m_xkbState = state;
    input_manager.m_keyboards = {keyboard};
    view->show();
    check(
        !manager.on_key({KEY_Z, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "German z position produces y, unavailable workspace 35"
    );
    check(manager.on_key({KEY_Y, WL_KEYBOARD_KEY_STATE_PRESSED}), "German y position produces z");
    check(selected_workspace == 36, "XKB mapping must override physical fallback");
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);

    names.layout = "fr";
    keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    check(keymap != nullptr, "French XKB keymap must initialize");
    state = xkb_state_new(keymap);
    check(state != nullptr, "French XKB state must initialize");
    keyboard->m_xkbState = state;
    view->show();
    check(
        !manager.on_key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "French unshifted digit position is not a jump label"
    );
    xkb_state_update_mask(
        state,
        1 << xkb_keymap_mod_get_index(keymap, XKB_MOD_NAME_SHIFT),
        0,
        0,
        0,
        0,
        0
    );
    input_manager.modifiers = Input::HL_MODIFIER_SHIFT;
    check(
        manager.on_key({KEY_1, WL_KEYBOARD_KEY_STATE_PRESSED}),
        "Shift must allow typing French numeric jump labels"
    );
    check(selected_workspace == 1, "French shifted digit must select workspace 1");
    xkb_state_unref(state);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);
    std::cout << "swipes, reopen, shortcuts, paired releases and XKB layouts: passed\n";
}
