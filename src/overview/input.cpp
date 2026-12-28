#include "../overview.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

#define private   public
#define protected public
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#undef private
#undef protected

#include <hyprland/src/managers/SessionLockManager.hpp>
#include <xkbcommon/xkbcommon.h>

#include "../workspace/module.hpp"
#include "../settings.hpp"

static_assert(Winview::MOD_SHIFT == static_cast<uint32_t>(Input::HL_MODIFIER_SHIFT) &&
              Winview::MOD_CTRL == static_cast<uint32_t>(Input::HL_MODIFIER_CTRL) &&
              Winview::MOD_ALT == static_cast<uint32_t>(Input::HL_MODIFIER_ALT) &&
              Winview::MOD_SUPER == static_cast<uint32_t>(Input::HL_MODIFIER_META));

using KeySetting = const WinviewConfig::CSetting<Config::STRING>& (*)();

// Indexed by Winview::EKeySet.
static constexpr Winview::KeySetArray<KeySetting> KEY_SET_SETTINGS = {
    &WinviewConfig::PKEYSLEFT,
    &WinviewConfig::PKEYSRIGHT,
    &WinviewConfig::PKEYSUP,
    &WinviewConfig::PKEYSDOWN,
    &WinviewConfig::PKEYSDEFAULTACTION,
    &WinviewConfig::PKEYSBRING,
    &WinviewConfig::PKEYSBRINGREPLACE,
    &WinviewConfig::PKEYSCLOSE,
    &WinviewConfig::PKEYSFILTERTOGGLE,
    &WinviewConfig::PKEYSFILTERCLOSE,
    &WinviewConfig::PKEYSFILTERBRING,
    &WinviewConfig::PKEYSFILTERBRINGREPLACE,
    &WinviewConfig::PKEYSFILTERLEFT,
    &WinviewConfig::PKEYSFILTERRIGHT,
    &WinviewConfig::PKEYSFILTERUP,
    &WinviewConfig::PKEYSFILTERDOWN,
};

// Dispatched after Hyprland's binds and before the focused client.
class CClientKeyBlocker : public IKeyboardEventHandler {
  public:
    void onKeyboardKey(const IKeyboard::SKeyEvent&, SP<IKeyboard>) override {}
};

static Winview::CKeyOverrideState g_keyOverrides;
static Winview::CConsumedKeys     g_consumedKeys;
static Winview::CConsumedButtons  g_consumedButtons;

Winview::CKeyOverrideState&       Winview::keyOverrides() {
    return g_keyOverrides;
}

static Winview::SKeyBindings activeKeyBindings() {
    const auto&                       OVERRIDES = g_keyOverrides.active();
    Winview::KeySetArray<std::string> configured;
    for (size_t i = 0; i < Winview::KEY_SET_COUNT; ++i) {
        if (!OVERRIDES[i])
            configured[i] = *KEY_SET_SETTINGS[i]();
    }

    auto bindings = Winview::compileKeyBindings(
        Winview::resolveKeySpecs(OVERRIDES, configured, *WinviewConfig::PKEYSGO()));
    for (const auto& invalid : bindings.invalid)
        LOG(Log::WARN, "[hyprwinview] ignoring invalid key binding {}", invalid);
    return bindings;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
static std::string printableTextForKey(xkb_state* state, xkb_keycode_t keycode, uint32_t mods) {
    constexpr uint32_t TEXT_BLOCKING_MODS =
        Winview::MOD_CTRL | Winview::MOD_ALT | Winview::MOD_SUPER;
    if (!state || (mods & TEXT_BLOCKING_MODS) != 0)
        return "";

    char      buffer[64] = {};
    const int len        = xkb_state_key_get_utf8(state, keycode, buffer, sizeof(buffer));
    if (len <= 0)
        return "";

    std::string result(buffer, std::min<int>(len, sizeof(buffer) - 1));
    if (std::ranges::any_of(result, [](unsigned char c) { return std::iscntrl(c); }))
        return "";

    return result;
}

SP<IKeyboard> keyboardForKeyEvent(const IKeyboard::SKeyEvent& event) {
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        for (const auto& keyboard : g_pInputManager->m_keyboards) {
            if (keyboard && keyboard->m_enabled && keyboard->getPressed(event.keycode))
                return keyboard;
        }
    }

    return g_pSeatManager && !g_pSeatManager->m_keyboard.expired() ?
        g_pSeatManager->m_keyboard.lock() :
        nullptr;
}

bool CWindowOverview::isClosing() const {
    return closing;
}

bool CWindowOverview::handleKeyPress(const IKeyboard::SKeyEvent& event) {
    using Winview::EKeyAction;

    if (closing)
        return false;

    const auto KEYBOARD = keyboardForKeyEvent(event);
    if (!KEYBOARD || !KEYBOARD->m_xkbState)
        return false;

    if (!keyBindings || keyBindingsGeneration != g_keyOverrides.generation()) {
        keyBindings           = activeKeyBindings();
        keyBindingsGeneration = g_keyOverrides.generation();
    }

    const auto KEYCODE = event.keycode + 8;
    const auto KEYSYM  = xkb_state_key_get_one_sym(KEYBOARD->m_xkbState, KEYCODE);
    const auto MODS    = static_cast<uint32_t>(g_pInputManager->getModsFromAllKBs());
    const auto TEXT =
        filterMode ? printableTextForKey(KEYBOARD->m_xkbState, KEYCODE, MODS) : std::string();
    const auto ACTION = Winview::classifyKey(*keyBindings, filterMode,
                                             {.keysym = KEYSYM, .mods = MODS}, !TEXT.empty());
    if (ACTION == EKeyAction::PASS)
        return false;

    g_consumedKeys.press(event.keycode, ACTION);

    stopKeyRepeat();
    if (runRepeatableAction(ACTION)) {
        startKeyRepeat(*KEYBOARD, event.keycode, ACTION);
        return true;
    }

    switch (ACTION) {
        case EKeyAction::DEFAULT_ACTION: runDefaultSelected(); break;
        case EKeyAction::BRING: runSelected(true); break;
        case EKeyAction::BRING_REPLACE: runSelected(true, true); break;
        case EKeyAction::CLOSE: close(false); break;
        case EKeyAction::TOGGLE_FILTER: toggleFilterMode(); break;
        case EKeyAction::CLEAR_FILTER: setFilterQuery(""); break;
        case EKeyAction::INSERT_TEXT: setFilterQuery(filterQuery + TEXT); break;
        default: break;
    }

    return true;
}

void CWindowOverview::handleKeyRelease(uint32_t keycode) {
    if (keyRepeat && keyRepeat->keycode == keycode)
        stopKeyRepeat();
}

void CWindowOverview::captureClientKeys() {
    clientKeyBlocker = makeShared<CClientKeyBlocker>();
    g_pSeatManager->m_keyboardEventHandlers.push(clientKeyBlocker);
}

void handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info) {
    bool consumed = false;
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        // A new press supersedes a consumed press whose release never arrived.
        g_consumedKeys.release(event.keycode);
        if (info.cancelled || g_pSessionLockManager->isSessionLocked())
            return;
        if (g_pWindowOverview)
            consumed = g_pWindowOverview->handleKeyPress(event);
        else if (handleWorkspaceKeyPress(event)) {
            g_consumedKeys.press(event.keycode, Winview::EKeyAction::SWALLOW);
            consumed = true;
        }
    } else if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
        const auto PRESSED = g_consumedKeys.release(event.keycode);
        if (g_pWindowOverview)
            g_pWindowOverview->handleKeyRelease(event.keycode);
        consumed = PRESSED.has_value();
    } else
        consumed = g_consumedKeys.held(event.keycode);

    if (consumed)
        info.cancelled = true;
}

void handleOverviewButton(const IPointer::SButtonEvent& event, Event::SCallbackInfo& info) {
    const bool PRESSED = event.state == WL_POINTER_BUTTON_STATE_PRESSED;
    if (g_consumedButtons.release(event.button)) {
        // A new press supersedes a lost release. Never commit the old drag in that case.
        releaseWorkspaceButton(event.button, PRESSED || info.cancelled);
        if (!PRESSED)
            info.cancelled = true;
    }
    if (!PRESSED || info.cancelled || g_pSessionLockManager->isSessionLocked())
        return;

    if (!g_pWindowOverview && !handleWorkspaceButtonPress(event.button))
        return;

    info.cancelled = true;
    g_consumedButtons.press(event.button);
    if (g_pWindowOverview)
        g_pWindowOverview->selectAt(g_pInputManager->getMouseCoordsInternal());
}

void resetOverviewInput() {
    g_consumedKeys.clear();
    g_consumedButtons.clear();
}
