#ifndef HYPRWINVIEW_SETTINGS_HPP
#define HYPRWINVIEW_SETTINGS_HPP

#include <hyprland/src/config/ConfigValue.hpp>

// X(factory, type, accessor, key, description, default)
#define WINVIEW_SETTINGS(X)                                                                        \
    X(CIntValue, INTEGER, PGAP, "gap_size", "gap size", 24)                                        \
    X(CIntValue, INTEGER, PMARGIN, "margin", "margin", 48)                                         \
    X(CColorValue, INTEGER, PBACKGROUND, "background", "background color", 0x99101014)             \
    X(CIntValue, INTEGER, PBACKGROUNDBLUR, "background_blur",                                      \
      "blur the background behind the overview", 0)                                                \
    X(CColorValue, INTEGER, PBORDER, "border_col", "border color", 0x33FFFFFF)                     \
    X(CColorValue, INTEGER, PHOVERBORDER, "hover_border_col", "hover border color", 0xEE66CCFF)    \
    X(CIntValue, INTEGER, PBORDERSIZE, "border_size", "border size", 3)                            \
    X(CStringValue, STRING, PWINDOWORDER, "window_order", "overview window ordering strategy",     \
      "natural")                                                                                   \
    X(CStringValue, STRING, PKEYSLEFT, "keys:left", "left keys", "a,h,left")                       \
    X(CStringValue, STRING, PKEYSRIGHT, "keys:right", "right keys", "d,l,right")                   \
    X(CStringValue, STRING, PKEYSUP, "keys:up", "up keys", "w,k,up")                               \
    X(CStringValue, STRING, PKEYSDOWN, "keys:down", "down keys", "s,j,down")                       \
    X(CStringValue, STRING, PKEYSDEFAULTACTION, "keys:default_action", "default action keys",      \
      "return,enter,space,g,f")                                                                    \
    X(CStringValue, STRING, PKEYSBRING, "keys:bring", "bring keys", "b,shift+return,shift+space")  \
    X(CStringValue, STRING, PKEYSBRINGREPLACE, "keys:bring_replace", "bring replace keys",         \
      "shift+b")                                                                                   \
    X(CStringValue, STRING, PKEYSCLOSE, "keys:close", "close keys", "escape,q")                    \
    X(CStringValue, STRING, PKEYSFILTERTOGGLE, "keys:filter_toggle", "filter mode toggle keys",    \
      "/")                                                                                         \
    X(CStringValue, STRING, PKEYSFILTERCLOSE, "keys:filter_close", "filter mode close keys",       \
      "escape,ctrl+g")                                                                             \
    X(CStringValue, STRING, PKEYSFILTERBRING, "keys:filter_bring", "filter mode bring keys",       \
      "ctrl+b")                                                                                    \
    X(CStringValue, STRING, PKEYSFILTERBRINGREPLACE, "keys:filter_bring_replace",                  \
      "filter mode bring replace keys", "ctrl+shift+b")                                            \
    X(CStringValue, STRING, PKEYSFILTERLEFT, "keys:filter_left", "filter mode left keys",          \
      "left,ctrl+a,super+a")                                                                       \
    X(CStringValue, STRING, PKEYSFILTERRIGHT, "keys:filter_right", "filter mode right keys",       \
      "right,ctrl+d,super+d")                                                                      \
    X(CStringValue, STRING, PKEYSFILTERUP, "keys:filter_up", "filter mode up keys",                \
      "up,ctrl+p,ctrl+w,super+w")                                                                  \
    X(CStringValue, STRING, PKEYSFILTERDOWN, "keys:filter_down", "filter mode down keys",          \
      "down,ctrl+n,ctrl+s,super+s")                                                                \
    X(CIntValue, INTEGER, PSHOWAPPICON, "app_icon:enabled", "show app icon overlays", 0)           \
    X(CIntValue, INTEGER, PAPPICONSIZE, "app_icon:size", "app icon size", 48)                      \
    X(CStringValue, STRING, PAPPICONTHEME, "app_icon:theme", "app icon theme override", "")        \
    X(CStringValue, STRING, PAPPICONTHEMESOURCE, "app_icon:theme_source", "app icon theme source", \
      "auto")                                                                                      \
    X(CStringValue, STRING, PAPPICONOVERRIDES, "app_icon:overrides",                               \
      "app icon app_id=icon overrides", "")                                                        \
    X(CStringValue, STRING, PAPPICONPOSITION, "app_icon:position", "app icon position",            \
      "bottom right")                                                                              \
    X(CFloatValue, FLOAT, PAPPICONANCHORX, "app_icon:anchor_x",                                    \
      "app icon normalized x anchor override", -1.0F)                                              \
    X(CFloatValue, FLOAT, PAPPICONANCHORY, "app_icon:anchor_y",                                    \
      "app icon normalized y anchor override", -1.0F)                                              \
    X(CIntValue, INTEGER, PAPPICONMARGINX, "app_icon:margin_x", "app icon horizontal margin", 10)  \
    X(CIntValue, INTEGER, PAPPICONMARGINY, "app_icon:margin_y", "app icon vertical margin", 10)    \
    X(CFloatValue, FLOAT, PAPPICONMARGINRELX, "app_icon:margin_relative_x",                        \
      "app icon relative horizontal margin", 0.0F)                                                 \
    X(CFloatValue, FLOAT, PAPPICONMARGINRELY, "app_icon:margin_relative_y",                        \
      "app icon relative vertical margin", 0.0F)                                                   \
    X(CIntValue, INTEGER, PAPPICONOFFSETX, "app_icon:offset_x", "app icon horizontal offset", 0)   \
    X(CIntValue, INTEGER, PAPPICONOFFSETY, "app_icon:offset_y", "app icon vertical offset", 0)     \
    X(CColorValue, INTEGER, PAPPICONBACKPLATE, "app_icon:backplate_col",                           \
      "app icon backplate color", 0x66000000)                                                      \
    X(CIntValue, INTEGER, PAPPICONBACKPLATEPADDING, "app_icon:backplate_padding",                  \
      "app icon backplate padding", 6)                                                             \
    X(CIntValue, INTEGER, PSHOWAUDIOICON, "audio_icon:enabled",                                    \
      "show experimental audio playing badges", 0)                                                 \
    X(CIntValue, INTEGER, PAUDIOICONSIZE, "audio_icon:size", "audio badge size", 32)               \
    X(CColorValue, INTEGER, PAUDIOICONCOLOR, "audio_icon:color", "audio badge accent color",       \
      0xFF4ADE80)                                                                                  \
    X(CIntValue, INTEGER, PAUDIOICONANIMATE, "audio_icon:animate", "animate audio playing badges", \
      1)                                                                                           \
    X(CStringValue, STRING, PAUDIOICONPOSITION, "audio_icon:position", "audio badge position",     \
      "top right")                                                                                 \
    X(CIntValue, INTEGER, PSHOWWINDOWTEXT, "window_text:enabled",                                  \
      "show window title and class labels", 1)                                                     \
    X(CStringValue, STRING, PWINDOWTEXTFONT, "window_text:font", "window text font", "Sans")       \
    X(CIntValue, INTEGER, PWINDOWTEXTSIZE, "window_text:size", "window text size", 14)             \
    X(CColorValue, INTEGER, PWINDOWTEXTCOLOR, "window_text:color", "window text color",            \
      0xFFFFFFFF)                                                                                  \
    X(CColorValue, INTEGER, PWINDOWTEXTBACKPLATE, "window_text:backplate_col",                     \
      "window text backplate color", 0x99000000)                                                   \
    X(CIntValue, INTEGER, PWINDOWTEXTPADDING, "window_text:padding", "window text padding", 6)     \
    X(CIntValue, INTEGER, PWINDOWTEXTAPPNAME, "window_text:app_name",                              \
      "show and filter by desktop entry application names instead of raw app IDs", 1)              \
    X(CIntValue, INTEGER, PFILTERHIGHLIGHT, "filter_highlight:enabled",                            \
      "highlight the matching text in window labels while filtering", 1)                           \
    X(CColorValue, INTEGER, PFILTERHIGHLIGHTCOLOR, "filter_highlight:color",                       \
      "matching text color, transparent keeps the label color", 0xFFFFD166)                        \
    X(CColorValue, INTEGER, PFILTERHIGHLIGHTBACKGROUND, "filter_highlight:background_col",         \
      "color behind matching text", 0x40FFD166)                                                    \
    X(CIntValue, INTEGER, PFILTERHIGHLIGHTUNDERLINE, "filter_highlight:underline",                 \
      "underline matching text", 0)                                                                \
    X(CIntValue, INTEGER, PFILTERANIMATIONMS, "animations:filter_ms",                              \
      "filter narrowing animation duration", 140)                                                  \
    X(CStringValue, STRING, PANIMATION, "animations:style", "overview animation mode",             \
      "fade_scale")                                                                                \
    X(CIntValue, INTEGER, PANIMATIONINMS, "animations:in_ms",                                      \
      "overview open animation duration in milliseconds", 280)                                     \
    X(CIntValue, INTEGER, PANIMATIONOUTMS, "animations:out_ms",                                    \
      "overview close animation duration in milliseconds", 220)                                    \
    X(CFloatValue, FLOAT, PANIMATIONSPEED, "animations:speed",                                     \
      "overview animation speed multiplier", 1.0F)                                                 \
    X(CFloatValue, FLOAT, PANIMATIONSCALE, "animations:scale",                                     \
      "overview fade_scale starting scale", 0.94F)                                                 \
    X(CIntValue, INTEGER, PANIMATIONSTAGGERMS, "animations:stagger_ms",                            \
      "overview staggered animation delay between tiles in milliseconds", 16)                      \
    X(CIntValue, INTEGER, PANIMATIONSTAGGERMAXMS, "animations:stagger_max_ms",                     \
      "overview staggered animation maximum tile delay in milliseconds", 120)                      \
    X(CFloatValue, FLOAT, PANIMATIONWORKSPACEZOOMSTAGERATIO,                                       \
      "animations:workspace_zoom_stage_ratio", "overview workspace_zoom first-stage fraction",     \
      0.45F)                                                                                       \
    X(CIntValue, INTEGER, PANIMATIONWORKSPACEZOOMGAP, "animations:workspace_zoom_gap",             \
      "overview workspace_zoom panel gap", 18)

namespace WinviewConfig {
    template <typename T>
    using CSetting = CConfigValue<T>;

#define DECLARE_SETTING(factory, valueType, name, key, description, initial)                       \
    inline constexpr auto                     name##Default = initial;                             \
    inline const CSetting<Config::valueType>& name() {                                             \
        static const CSetting<Config::valueType> value("plugin:hyprwinview:" key);                 \
        return value;                                                                              \
    }
    WINVIEW_SETTINGS(DECLARE_SETTING)
#undef DECLARE_SETTING
}

#endif
