#ifndef HYPRWINVIEW_WORKSPACE_RENDER_HPP
#define HYPRWINVIEW_WORKSPACE_RENDER_HPP

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprutils/math/Box.hpp>

namespace Render {
    class CRenderContext;
}

void render_window_at_box(Render::CRenderContext& ctx, PHLWINDOW window, PHLMONITOR monitor,
                          const Time::steady_tp& time, CBox box, float alpha = 1.F);

void render_drag_preview(Render::CRenderContext& ctx, PHLMONITOR monitor,
                         const Time::steady_tp& time);

// Only valid while queuing an overview. Native passes outside it keep normal visibility.
inline const Monitor::CMonitor* overview_monitor         = nullptr;
inline bool                     rendering_workspace_tile = false;

#endif
