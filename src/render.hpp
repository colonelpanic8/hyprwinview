#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprutils/math/Box.hpp>

void render_window_at_box(
    Render::CRenderContext& ctx,
    PHLWINDOW window,
    PHLMONITOR monitor,
    const Time::steady_tp& time,
    CBox box
);

// Only valid while queuing an overview. Native passes outside it keep normal visibility.
inline const Monitor::CMonitor* overview_monitor = nullptr;
inline bool rendering_workspace_tile = false;
