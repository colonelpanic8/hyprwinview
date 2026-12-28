#pragma once

#include <linux/input-event-codes.h>

#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>

#include "limits.hpp"

#define HT_SETTINGS(X)                                                                             \
    X(CStringValue, STRING, layout, "layout", "layout", "grid")                                    \
    X(CIntValue, INTEGER, bgColor, "bg_color", "background color", 0x000000FF)                     \
    X(CFloatValue, FLOAT, gapSize, "gap_size", "gap size", 8.f)                                    \
    X(CFloatValue, FLOAT, borderSize, "border_size", "border size", 4.f)                           \
    X(CIntValue, INTEGER, exitOnHovered, "exit_on_hovered", "exit on hovered", 0)                  \
    X(CIntValue, INTEGER, warpOnMoveWindow, "warp_on_move_window", "warp on move window", 1)       \
    X(CIntValue, INTEGER, closeOverviewOnReload, "close_overview_on_reload",                       \
      "close overview on reload", 1)                                                               \
    X(CIntValue, INTEGER, dragButton, "drag_button", "drag button", BTN_LEFT)                      \
    X(CIntValue, INTEGER, selectButton, "select_button", "select button", BTN_RIGHT)               \
    X(CIntValue, INTEGER, jumpEnabled, "jump:enabled", "enable keyboard workspace jump labels", 0) \
    X(CIntValue, INTEGER, jumpLabelColor, "jump:label_color", "jump label color", 0xFFFFFFFF)      \
    X(CIntValue, INTEGER, jumpLabelBackground, "jump:label_background", "jump label background",   \
      0x000000CC)                                                                                  \
    X(CIntValue, INTEGER, jumpLabelSize, "jump:label_size", "jump label font size", 32)            \
    X(CIntValue, INTEGER, gesturesEnabled, "gestures:enabled", "enabled", 1)                       \
    X(CIntValue, INTEGER, gesturesMoveFingers, "gestures:move_fingers", "move fingers", 3)         \
    X(CFloatValue, FLOAT, gesturesMoveDistance, "gestures:move_distance", "move distance", 300.0,  \
      Config::Values::SFloatValueOptions{.min = 1.F})                                              \
    X(CIntValue, INTEGER, gesturesOpenFingers, "gestures:open_fingers", "open fingers", 4)         \
    X(CFloatValue, FLOAT, gesturesOpenDistance, "gestures:open_distance", "open distance", 300.0,  \
      Config::Values::SFloatValueOptions{.min = 1.F})                                              \
    X(CIntValue, INTEGER, gesturesOpenPositive, "gestures:open_positive", "open positive", 1)      \
    X(CIntValue, INTEGER, gridRows, "grid:rows", "rows", 3,                                        \
      Config::Values::SIntValueOptions{.min = 1, .max = HT::MAX_GRID_DIMENSION})                   \
    X(CIntValue, INTEGER, gridCols, "grid:cols", "cols", 3,                                        \
      Config::Values::SIntValueOptions{.min = 1, .max = HT::MAX_GRID_DIMENSION})                   \
    X(CIntValue, INTEGER, gridLayers, "grid:layers", "layers", 1,                                  \
      Config::Values::SIntValueOptions{.min = 1, .max = HT::MAX_GRID_DIMENSION})                   \
    X(CIntValue, INTEGER, gridLoopLayers, "grid:loop_layers", "loop layers", 1)                    \
    X(CIntValue, INTEGER, gridLoop, "grid:loop", "loop", 0)                                        \
    X(CIntValue, INTEGER, gridGapsUseAspectRatio, "grid:gaps_use_aspect_ratio",                    \
      "gaps use aspect ratio", 0)                                                                  \
    X(CIntValue, INTEGER, linearBlur, "linear:blur", "blur", 1)                                    \
    X(CFloatValue, FLOAT, linearHeight, "linear:height", "height", 300.f)                          \
    X(CFloatValue, FLOAT, linearScrollSpeed, "linear:scroll_speed", "scroll speed", 1.f)           \
    X(CIntValue, INTEGER, linearTop, "linear:top", "top", 0)

namespace HTConfig {
#define DECLARE_HT_SETTING(factory, valueType, accessor, key, description, initial, ...)           \
    inline Config::valueType accessor() {                                                          \
        static const CConfigValue<Config::valueType> value("plugin:hyprtasking:" key);             \
        return *value;                                                                             \
    }
    HT_SETTINGS(DECLARE_HT_SETTING)
#undef DECLARE_HT_SETTING

    inline int positiveGridRows() {
        return HT::positive_count(gridRows());
    }

    inline int positiveGridCols() {
        return HT::positive_count(gridCols());
    }

    inline int positiveGridLayers() {
        return HT::positive_count(gridLayers());
    }

    inline float positiveMoveDistance() {
        return static_cast<float>(HT::positive_distance(gesturesMoveDistance()));
    }

    inline float positiveOpenDistance() {
        return static_cast<float>(HT::positive_distance(gesturesOpenDistance()));
    }

} // namespace HTConfig
