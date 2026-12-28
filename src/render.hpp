#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprutils/math/Box.hpp>

void render_drag_preview(
    Render::CRenderContext& ctx,
    PHLMONITOR monitor,
    const Time::steady_tp& time
);

// Only valid while queuing an overview. Native passes outside it keep normal visibility.
inline const Monitor::CMonitor* overview_monitor = nullptr;
inline bool rendering_workspace_tile = false;
