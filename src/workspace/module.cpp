#include <linux/input-event-codes.h>

#include <cmath>
#include <utility>
#include <hyprutils/utils/ScopeGuard.hpp>
#include <hyprland/src/managers/SessionLockManager.hpp>
#include <vector>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/SharedDefs.hpp>
#include <hyprland/src/config/shared/actions/ConfigActions.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/devices/IKeyboard.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/macros.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/plugins/HookSystem.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/plugins/PluginSystem.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>
#include <hyprlang.hpp>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <lua.hpp>

#include "config.hpp"
#include "config/ConfigManager.hpp"
#include "globals.hpp"
#include "layout/grid.hpp"
#include "layer.hpp"
#include "module.hpp"
#include "pass/pass_element.hpp"
#include "radius_scale.hpp"
#include "render.hpp"
#include "tile_window_visibility.hpp"
#include "overview.hpp"
#include "types.hpp"
#include "../overview.hpp"
#include "../lua_args.hpp"

using namespace Config::Actions;
using namespace Config::Values;

static std::vector<CHyprSignalListener> callbackListeners;

#define DISPATCHER(name)                                                                           \
    static SDispatchResult run_##name(std::string arg);                                            \
    static SDispatchResult dispatch_##name(std::string arg) {                                      \
        if (g_pSessionLockManager->isSessionLocked())                                              \
            return {};                                                                             \
        return run_##name(std::move(arg));                                                         \
    }                                                                                              \
    static int lua_##name(lua_State* L) {                                                          \
        const char* arg = luaL_optstring(L, 1, "");                                                \
        return Winview::luaBoundary(L, [arg](lua_State*) -> std::expected<void, std::string> {     \
            const auto result = dispatch_##name(arg);                                              \
            if (!result.success)                                                                   \
                return std::unexpected(result.error);                                              \
            return {};                                                                             \
        });                                                                                        \
    }                                                                                              \
    static SDispatchResult run_##name([[maybe_unused]] std::string arg)

// Hyprland 0.57 removed named string dispatchers, so there is nothing to pass through to.
static SDispatchResult dispatch(std::string arg) {
    return {.success = false,
            .error   = "string dispatchers are unavailable since Hyprland 0.57, cannot dispatch: " +
                arg + " (use hl.plugin.hyprtasking.is_active() instead)"};
}

static SDispatchResult dispatch_if(std::string arg, bool is_active) {
    if (ht_manager == nullptr)
        return {.passEvent = true, .success = false, .error = "ht_manager is null"};
    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return {.passEvent = true, .success = false, .error = "cursor_view is null"};
    if (cursor_view->active != is_active) {
        switch (Config::mgr()->type()) {
            // silently exit with no error cuz hyprland
            // does not have support for error silencing on lua side
            case Config::CONFIG_LUA: return {};
            default: return {.success = false, .error = "unsupported configuration type"};
        }
    }
    return dispatch(arg);
}

static SDispatchResult change_layer(std::string arg, bool move_window) {
    if (ht_manager == nullptr)
        return {.success = false, .error = "ht_manager is null"};

    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return {.success = false, .error = "cursor_view is null"};

    if (cursor_view->layout->layout_name() != "grid")
        return {.success = false, .error = "layers are only supported in grid layout"};

    ht_manager->refresh_grid_caches_if_dirty();
    const int  LAYERS         = HTConfig::positiveGridLayers();
    const int  LOOP_LAYERS    = HTConfig::gridLoopLayers();
    const int  original_layer = cursor_view->layout->layer;

    const auto requested =
        HT::targetLayer(arg.empty() ? "+1" : arg, original_layer, LAYERS, LOOP_LAYERS);
    if (!requested)
        return {.success = false, .error = requested.error()};
    if (*requested < 0 || *requested >= LAYERS || cursor_view->closing)
        return {};
    const int        resulting_layer = static_cast<int>(*requested);

    const PHLMONITOR monitor = cursor_view->get_monitor();
    if (monitor == nullptr)
        return {.success = false, .error = "monitor is null"};
    const PHLWORKSPACE active_workspace = monitor->m_activeWorkspace;
    if (active_workspace == nullptr)
        return {.success = false, .error = "active_workspace is null"};
    const WORKSPACEID source_ws_id = HT::workspace_id(active_workspace);

    auto*             grid   = static_cast<HTLayoutGrid*>(cursor_view->layout.get());
    const auto        src_it = grid->cache().find(source_ws_id);
    if (src_it == grid->cache().end())
        return {.success = false, .error = "active workspace not in grid cache"};

    const HTGridSlot  src_slot     = src_it->second;
    const WORKSPACEID target_ws_id = grid->slot_workspace(resulting_layer, src_slot.x, src_slot.y);
    if (target_ws_id == WORKSPACE_INVALID)
        return {.success = false, .error = "target slot has no workspace"};

    cursor_view->layout->layer = resulting_layer;
    if (!cursor_view->move_id(target_ws_id, move_window))
        cursor_view->layout->layer = original_layer;
    return {};
}

DISPATCHER(if_not_active) {
    return dispatch_if(arg, false);
}

DISPATCHER(if_active) {
    return dispatch_if(arg, true);
}

DISPATCHER(toggle) {
    if (ht_manager == nullptr)
        return {.success = false, .error = "ht_manager is null"};

    if (arg == "all") {
        if (ht_manager->has_active_view())
            ht_manager->hide_all_views();
        else
            ht_manager->show_all_views();
    } else if (arg == "current" || arg == "cursor" || arg.empty()) {
        const auto view = ht_manager->get_view_from_cursor();
        if (!view || !view->active || view->closing)
            ht_manager->show_cursor_view();
        else if (arg == "current")
            view->hide(false);
        else
            ht_manager->hide_all_views();
    } else {
        return {.success = false, .error = "invalid arg: " + arg};
    }
    return {};
}

DISPATCHER(move) {
    if (ht_manager == nullptr)
        return {.success = false, .error = "ht_manager is null"};
    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return {.success = false, .error = "cursor_view is null"};
    if (arg == "in") {
        return change_layer("-1", false);
    }
    if (arg == "out") {
        return change_layer("+1", false);
    }
    cursor_view->move(arg, false);
    return {};
}

DISPATCHER(movewindow) {
    if (ht_manager == nullptr)
        return {.success = false, .error = "ht_manager is null"};
    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return {.success = false, .error = "cursor_view is null"};
    if (arg == "in") {
        return change_layer("-1", true);
    }
    if (arg == "out") {
        return change_layer("+1", true);
    }
    cursor_view->move(arg, true);
    return {};
}

DISPATCHER(setlayer) {
    return change_layer(arg, false);
}

DISPATCHER(setlayerwindow) {
    return change_layer(arg, true);
}

// Convert ActionResult to SDispatchResult
static SDispatchResult wrap(ActionResult res) {
    if (!res)
        return {.success = false, .error = res.error().message};
    return {.passEvent = res->passEvent};
}

DISPATCHER(killhovered) {
    if (ht_manager == nullptr)
        return {.success = false, .error = "ht_manager is null"};

    const PHTVIEW cursor_view = ht_manager->get_view_from_cursor();
    if (cursor_view == nullptr)
        return {.success = false, .error = "cursor_view is null"};
    // Only use actually hovered window when overview is active
    // Use focused otherwise
    const PHLWINDOW hovered_window = ht_manager->get_window_from_cursor(!cursor_view->active);
    if (hovered_window == nullptr)
        return {.success = false, .error = "hovered_window is null"};

    return wrap(closeWindow(hovered_window));
}

static void hook_render_workspace(void* thisptr, CRenderContext& ctx, PHLMONITOR monitor,
                                  PHLWORKSPACE workspace, const Time::steady_tp& now,
                                  const CBox& geometry) {
    const auto view = ht_manager ? ht_manager->get_view_from_monitor(monitor) : nullptr;
    if (view && (view->active || view->navigating) && !monitor->isMirror() &&
        monitor->m_activeWorkspace && !g_pSessionLockManager->isSessionLocked()) {
        ht_manager->refresh_grid_caches_if_dirty();
        const auto                    previous = std::exchange(overview_monitor, monitor.get());
        Hyprutils::Utils::CScopeGuard restore([previous] { overview_monitor = previous; });
        view->layout->render(ctx);
        return;
    }
    ((render_workspace_t)render_workspace_hook->m_original)(thisptr, ctx, monitor, workspace, now,
                                                            geometry);
}

typedef void (*render_texture_t)(void* thisptr, CRenderContext& ctx, SP<Render::ITexture> tex,
                                 const CBox&                                     box,
                                 Render::GL::CHyprOpenGLImpl::STextureRenderData data);

static bool ht_scaled_render(CRenderContext& ctx) {
    const auto& modif = ctx.m_data.renderModif;
    return HTPassElement::scaled_context == &ctx && modif.enabled && !modif.modifs.empty();
}

// Hyprland applies the active renderModif to a texture's quad, but NOT to any of the
// regions it derives the per-surface scissor from. renderTextureInternal scissors to
// ctx.m_data.clipBox / data.clipRegion when either is set, else to data.damage --
// all in the window's UNtransformed coordinates (and data.damage is only the damaged
// slice of the frame). Under hyprtasking's scaled overview / dragged-window renderModif
// the renderModif already confines each quad to its tile, so the scissor only ever cuts
// contents off at the tile edges. Drop the clip regions and scissor to the whole monitor
// so scaled surfaces are never clipped. Gated on an active renderModif, so normal desktop
// rendering (and its damage tracking) is untouched.
static void hook_render_texture(void* thisptr, CRenderContext& ctx, SP<Render::ITexture> tex,
                                const CBox&                                     box,
                                Render::GL::CHyprOpenGLImpl::STextureRenderData data) {
    auto& render_data  = ctx.m_data;
    auto& render_modif = render_data.renderModif;

    if (!ht_scaled_render(ctx) || render_data.pMonitor == nullptr) {
        ((render_texture_t)(render_texture_hook->m_original))(thisptr, ctx, tex, box, data);
        return;
    }

    CRegion full_damage;
    full_damage     = CBox{0, 0, render_data.pMonitor->m_transformedSize.x,
                       render_data.pMonitor->m_transformedSize.y};
    data.damage     = &full_damage;
    data.clipRegion = {};
    data.a *= HTPassElement::scaled_alpha;
    // Hyprland disables blending for opaque windows without knowing about scaled_alpha.
    if (HTPassElement::scaled_alpha < 1.F)
        Render::GL::g_pHyprOpenGL->blend(true);
    data.round                = ht_scaled_radius(data.round, render_modif.combinedScale());
    const CBox saved_clip_box = render_data.clipBox;
    render_data.clipBox       = HTPassElement::scaled_clip;

    if (data.blur) {
        // The blur backdrop derives both its quad position and its sample UVs from
        // `box`, but Hyprland only applies the renderModif to the quad -- the UVs (and,
        // on the optimized path, the backdrop quad itself) stay untransformed, so the
        // blur lands in the wrong place. Pre-bake the transform into the box and disable
        // the renderModif so the quad and its UVs agree on the tile. The blur source is
        // handled separately by hook_blur_optimizations.
        CBox tbox = box;
        render_modif.applyToBox(tbox);
        const auto saved_modif = render_modif;
        render_modif.enabled   = false;
        ((render_texture_t)(render_texture_hook->m_original))(thisptr, ctx, tex, tbox, data);
        render_modif = saved_modif;
    } else {
        ((render_texture_t)(render_texture_hook->m_original))(thisptr, ctx, tex, box, data);
    }

    render_data.clipBox = saved_clip_box;
}

typedef void (*render_border_t)(void* thisptr, CRenderContext& ctx, const CBox& box,
                                const Config::CGradientValueData&              grad,
                                Render::GL::CHyprOpenGLImpl::SBorderRenderData data);
typedef void (*render_border2_t)(void* thisptr, CRenderContext& ctx, const CBox& box,
                                 const Config::CGradientValueData& grad1,
                                 const Config::CGradientValueData& grad2, float lerp,
                                 Render::GL::CHyprOpenGLImpl::SBorderRenderData data);

// renderBorder builds its border ring from `ctx.m_data.damage ∩ applyToBox(box)`
// (transformed) but then subtracts `box` (UNtransformed) and scissors with the result.
// Under a scaled overview the untransformed interior swallows the whole transformed ring,
// so no window border draws. Pre-bake the transform into the box and pre-scale the border
// size, then disable the renderModif, so every coordinate renderBorder touches lives in
// the same (already-scaled) space. Shared by both renderBorder overloads.
template <typename Fn>
static void render_border_scaled(CRenderContext& ctx, CBox& box,
                                 Render::GL::CHyprOpenGLImpl::SBorderRenderData& data,
                                 Fn&&                                            call_original) {
    auto& render_modif = ctx.m_data.renderModif;
    if (!ht_scaled_render(ctx)) {
        call_original();
        return;
    }
    render_modif.applyToBox(box);
    const float scale      = render_modif.combinedScale();
    data.round             = ht_scaled_radius(data.round, scale);
    data.outerRound        = ht_scaled_outer_radius(data.outerRound, scale);
    data.borderSize        = std::round(data.borderSize * scale);
    const auto saved_modif = render_modif;
    render_modif.enabled   = false;
    call_original();
    render_modif = saved_modif;
}

static void hook_render_border(void* thisptr, CRenderContext& ctx, const CBox& box,
                               const Config::CGradientValueData&              grad,
                               Render::GL::CHyprOpenGLImpl::SBorderRenderData data) {
    CBox tbox = box;
    render_border_scaled(ctx, tbox, data, [&] {
        ((render_border_t)(render_border_hook->m_original))(thisptr, ctx, tbox, grad, data);
    });
}

static void hook_render_border2(void* thisptr, CRenderContext& ctx, const CBox& box,
                                const Config::CGradientValueData& grad1,
                                const Config::CGradientValueData& grad2, float lerp,
                                Render::GL::CHyprOpenGLImpl::SBorderRenderData data) {
    CBox tbox = box;
    render_border_scaled(ctx, tbox, data, [&] {
        ((render_border2_t)(render_border2_hook->m_original))(thisptr, ctx, tbox, grad1, grad2,
                                                              lerp, data);
    });
}

typedef bool (*blur_optimizations_t)(void* thisptr, CRenderContext& ctx, PHLLS pLayer,
                                     PHLWINDOW pWindow);

// The optimized blur path samples the precomputed monitor blur framebuffer, which holds
// the pre-overview desktop and is sampled at the wrong place once tiles are scaled. Force
// the fresh path during a scaled render so each window's blur is taken from the current
// framebuffer (the overview as drawn so far), clipped to its tile.
static bool hook_blur_optimizations(void* thisptr, CRenderContext& ctx, PHLLS pLayer,
                                    PHLWINDOW pWindow) {
    if (ht_scaled_render(ctx))
        return false;
    return ((blur_optimizations_t)(blur_optimizations_hook->m_original))(thisptr, ctx, pLayer,
                                                                         pWindow);
}

static bool hook_should_render_window(void* thisptr, PHLWINDOW window, PHLMONITOR monitor) {
    if (monitor && window && overview_monitor == monitor.get()) {
        if (ht_manager && ht_manager->dragged_window() == window)
            return false;
        if (!window->m_workspace ||
            !hyprtasking_tile_accepts_window(
                rendering_workspace_tile,
                static_cast<bool>(window->m_state & Desktop::View::WINDOW_STATE_PINNED),
                window->onSpecialWorkspace(), window->m_workspace == monitor->m_activeWorkspace))
            return false;
    }
    return ((should_render_window_t)should_render_window_hook->m_original)(thisptr, window,
                                                                           monitor);
}

// isSolitaryBlocked is a CMonitor member, and a solitary client also enables direct
// scanout; either one skips renderWorkspace and RENDER_LAST_MOMENT for that monitor.
static uint32_t hook_is_solitary_blocked(void* thisptr, bool full) {
    if (g_pSessionLockManager->isSessionLocked())
        return (*(origIsSolitaryBlocked)is_solitary_blocked_hook->m_original)(thisptr, full);
    const PHLMONITOR monitor = static_cast<Monitor::CMonitor*>(thisptr)->m_self.lock();
    if (monitor != nullptr && g_pWindowOverview != nullptr &&
        g_pWindowOverview->pMonitor == monitor)
        return Monitor::CMonitor::SC_UNKNOWN;

    const PHTVIEW view =
        ht_manager == nullptr ? nullptr : ht_manager->get_view_from_monitor(monitor);
    if (view != nullptr && (view->active || view->navigating))
        return Monitor::CMonitor::SC_UNKNOWN;
    return (*(origIsSolitaryBlocked)is_solitary_blocked_hook->m_original)(thisptr, full);
}

static bool input_blocked(const Event::SCallbackInfo& info) {
    return !ht_manager || info.cancelled || g_pSessionLockManager->isSessionLocked();
}

static void on_mouse_move(Vector2D, Event::SCallbackInfo& info) {
    if (input_blocked(info))
        return;
    info.cancelled = ht_manager->on_mouse_move();
}

static void on_mouse_axis(IPointer::SAxisEvent e, Event::SCallbackInfo& info) {
    if (input_blocked(info))
        return;
    const auto view = ht_manager->get_view_from_cursor();
    if (!view || !view->active)
        return;
    if (view->layout->layout_name() != "grid") {
        if (!view->closing)
            info.cancelled = view->layout->on_mouse_axis(e.delta);
        return;
    }

    // Do not scroll the client behind a grid, even when switching is disabled.
    info.cancelled = true;
    if (view->closing || e.axis != WL_POINTER_AXIS_VERTICAL_SCROLL)
        return;
    ht_manager->refresh_grid_caches_if_dirty();
    const auto step = static_cast<HTLayoutGrid*>(view->layout.get())->scroll_step(e.delta);
    if (step)
        change_layer(step > 0 ? "+1" : "-1", false);
}

static void on_swipe_begin(IPointer::SSwipeBeginEvent, Event::SCallbackInfo& info) {
    if (input_blocked(info))
        return;
    ht_manager->swipe_start();
}

static void on_swipe_update(IPointer::SSwipeUpdateEvent e, Event::SCallbackInfo& info) {
    if (input_blocked(info))
        return;
    info.cancelled = ht_manager->swipe_update(e);
}

static void on_swipe_end(IPointer::SSwipeEndEvent e, Event::SCallbackInfo& info) {
    if (ht_manager == nullptr)
        return;
    // Hyprland must see every swipe end to clear its active gesture before a pinch.
    ht_manager->swipe_end(e.cancelled || info.cancelled);
}

static void cancel_event(Event::SCallbackInfo& info) {
    if (input_blocked(info) || !ht_manager->cursor_view_active())
        return;
    info.cancelled = true;
}

static void register_monitors() {
    if (ht_manager != nullptr)
        ht_manager->register_monitors();
}

static void on_monitor_removed(PHLMONITOR monitor) {
    if (ht_manager == nullptr || monitor == nullptr)
        return;
    ht_manager->remove_view_for_monitor_id(monitor->m_id);
    ht_manager->refresh_all_grid_caches();
}

static void on_config_reloaded() {
    if (ht_manager == nullptr)
        return;

    ht_manager->swipe_end(true);
    ht_manager->cancel_interaction();
    const auto new_layout = HTConfig::layout();
    const bool close      = HTConfig::closeOverviewOnReload();
    for (const auto& view : ht_manager->views) {
        if (!view)
            continue;
        if (view->layout->layout_name() != new_layout) {
            // Replacing the layout destroys its pending animation callbacks.
            view->dismiss();
            view->change_layout(new_layout);
        } else if (close && view->active && !view->closing) {
            view->hide(false);
        }
    }

    register_monitors();
}

static void mark_grid_caches_dirty() {
    if (ht_manager)
        ht_manager->mark_grid_caches_dirty();
}

static void init_functions() {
    bool success = true;

    // renderWorkspace is overloaded; hook the monitor/geometry variant.
    const auto FNS1 = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render13IHyprRenderer15renderWorkspaceERNS_14CRenderContextEN9Hyprutils6Memory14CSha"
        "redPointerIN7Monitor8CMonitorEEENS5_IN9Workspace12CHLWorkspaceEEERKNSt6chrono10time_poin"
        "tINSC_3_V212steady_clockENSC_8durationIlSt5ratioILl1ELl1000000000EEEEEERKNS3_4Math4CBoxE");
    if (FNS1.empty())
        fail_exit("No renderWorkspace!");
    render_workspace_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS1[0].address, (void*)hook_render_workspace);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS1[0].signature);
    success = render_workspace_hook->hook();

    // Specific renderTexture overload taking STextureRenderData (several functions
    // share the "renderTexture" name). Used to keep the per-surface scissor in sync
    // with the active renderModif so scaled overview renders aren't culled.
    const auto FNS_RT = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render2GL15CHyprOpenGLImpl13renderTextureERNS_14CRenderContextEN9Hyprutils6Memory14CS"
        "haredPointerINS_8ITextureEEERKNS4_4Math4CBoxENS1_18STextureRenderDataE");
    if (FNS_RT.empty())
        fail_exit("No renderTexture");
    render_texture_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS_RT[0].address, (void*)hook_render_texture);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS_RT[0].signature);
    success = render_texture_hook->hook() && success;

    // Both renderBorder overloads, kept in sync with the active renderModif so scaled
    // overview window borders aren't culled (see render_border_scaled).
    const auto FNS_RB = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render2GL15CHyprOpenGLImpl12renderBorderERNS_14CRenderContextERKN9Hyprutils4Math4CBox"
        "ERKN6Config18CGradientValueDataENS1_17SBorderRenderDataE");
    if (FNS_RB.empty())
        fail_exit("No renderBorder");
    render_border_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS_RB[0].address, (void*)hook_render_border);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS_RB[0].signature);
    success = render_border_hook->hook() && success;

    const auto FNS_RB2 = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render2GL15CHyprOpenGLImpl12renderBorderERNS_14CRenderContextERKN9Hyprutils4Math4CBox"
        "ERKN6Config18CGradientValueDataESC_fNS1_17SBorderRenderDataE");
    if (FNS_RB2.empty())
        fail_exit("No renderBorder (lerp)");
    render_border2_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS_RB2[0].address, (void*)hook_render_border2);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS_RB2[0].signature);
    success = render_border2_hook->hook() && success;

    // Force the fresh blur path during scaled renders (see hook_blur_optimizations).
    const auto FNS_BO = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render13IHyprRenderer29shouldUseNewBlurOptimizationsERNS_14CRenderContextEN9Hyprutils"
        "6Memory14CSharedPointerIN7Desktop4View13CLayerSurfaceEEENS5_INS7_7CWindowEEE");
    if (FNS_BO.empty())
        fail_exit("No shouldUseNewBlurOptimizations");
    blur_optimizations_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS_BO[0].address, (void*)hook_blur_optimizations);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS_BO[0].signature);
    success = blur_optimizations_hook->hook() && success;

    // make sure this signature has "CMonitor"!
    const auto FNS2 = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render13IHyprRenderer18shouldRenderWindowEN9Hyprutils6Memory14CSharedPointerIN7Desktop"
        "4View7CWindowEEENS3_IN7Monitor8CMonitorEEE");
    if (FNS2.empty())
        fail_exit("No shouldRenderWindow");
    should_render_window_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS2[0].address, (void*)hook_should_render_window);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS2[0].signature);
    success = should_render_window_hook->hook() && success;

    // Right now (in v0.54.0) there are several "renderWindow" functions
    // This is needed so it won't break on update that adds/removes a
    // function with this name
    // This, however, requires checking for signautre changes
    // Use this command to get the signature:
    // strings /usr/bin/hyprland | grep renderWindow
    const auto FNS3 = HyprlandAPI::findFunctionsByName(
        PHANDLE,
        "_ZN6Render13IHyprRenderer12renderWindowERNS_14CRenderContextEN9Hyprutils6Memory14CSharedPo"
        "interIN7Desktop4View7CWindowEEENS5_IN7Monitor8CMonitorEEERKNS_25SWindowRenderPresentationE"
        "RKNSt6chrono10time_pointINSG_3_V212steady_clockENSG_8durationIlSt5ratioILl1ELl1000000000EE"
        "EEEEbNS_15eRenderPassModeEbb");
    if (FNS3.empty())
        fail_exit("No renderWindow");
    render_window = FNS3[0].address;

    const auto FNS4 = HyprlandAPI::findFunctionsByName(PHANDLE, "isSolitaryBlocked");
    if (FNS4.empty())
        fail_exit("No isSolitaryBlocked");

    is_solitary_blocked_hook =
        HyprlandAPI::createFunctionHook(PHANDLE, FNS4[0].address, (void*)hook_is_solitary_blocked);
    LOG(Log::DEBUG, "[Hyprtasking] Attempting hook {}", FNS4[0].signature);
    success = is_solitary_blocked_hook->hook() && success;

    if (!success)
        fail_exit("Failed initializing hooks");
}

static void register_callbacks() {
    callbackListeners.clear();
    callbackListeners.push_back(Event::bus()->m_events.input.mouse.move.listen(on_mouse_move));
    callbackListeners.push_back(Event::bus()->m_events.input.mouse.axis.listen(on_mouse_axis));

    // TODO: support touch
    callbackListeners.push_back(Event::bus()->m_events.input.touch.down.listen(
        [](const ITouch::SDownEvent&, Event::SCallbackInfo& info) { cancel_event(info); }));
    callbackListeners.push_back(Event::bus()->m_events.input.touch.up.listen(
        [](const ITouch::SUpEvent&, Event::SCallbackInfo& info) { cancel_event(info); }));
    callbackListeners.push_back(Event::bus()->m_events.input.touch.motion.listen(
        [](const ITouch::SMotionEvent&, Event::SCallbackInfo& info) { cancel_event(info); }));

    callbackListeners.push_back(Event::bus()->m_events.gesture.swipe.begin.listen(on_swipe_begin));
    callbackListeners.push_back(
        Event::bus()->m_events.gesture.swipe.update.listen(on_swipe_update));
    callbackListeners.push_back(Event::bus()->m_events.gesture.swipe.end.listen(on_swipe_end));

    callbackListeners.push_back(Event::bus()->m_events.config.reloaded.listen(on_config_reloaded));
    callbackListeners.push_back(Event::bus()->m_events.monitor.added.listen(register_monitors));
    callbackListeners.push_back(Event::bus()->m_events.monitor.removed.listen(on_monitor_removed));
    callbackListeners.push_back(Event::bus()->m_events.monitor.layoutChanged.listen([] {
        if (ht_manager)
            ht_manager->cancel_interaction();
        register_monitors();
    }));

    // Synthetic slot IDs must not alias workspaces that appear on, or move to, other monitors.
    callbackListeners.push_back(Event::bus()->m_events.workspace.createdEarly.listen(
        [](PHLWORKSPACEREF) { mark_grid_caches_dirty(); }));
    callbackListeners.push_back(Event::bus()->m_events.workspace.removed.listen(
        [](PHLWORKSPACEREF) { mark_grid_caches_dirty(); }));
    callbackListeners.push_back(Event::bus()->m_events.workspace.moveToMonitor.listen(
        [](PHLWORKSPACE, PHLMONITOR) { mark_grid_caches_dirty(); }));
}

#define add_dispatcher(name)                                                                       \
    {                                                                                              \
        HyprlandAPI::addDispatcherV2(PHANDLE, "hyprtasking:" #name, dispatch_##name);              \
        HyprlandAPI::addLuaFunction(PHANDLE, "hyprtasking", #name, lua_##name);                    \
    }

static int lua_is_active(lua_State* L) {
    if (ht_manager == nullptr)
        return luaL_error(L, "%s", "ht_manager is null");
    std::optional<bool> active;
    if (const PHTVIEW cursor_view = ht_manager->get_view_from_cursor(); cursor_view != nullptr)
        active = cursor_view->active;
    if (!active.has_value())
        return luaL_error(L, "%s", "cursor_view is null");
    lua_pushboolean(L, *active);
    return 1;
}

static void add_dispatchers() {
    add_dispatcher(if_not_active);
    add_dispatcher(if_active);
    add_dispatcher(toggle);
    add_dispatcher(move);
    add_dispatcher(movewindow);
    add_dispatcher(killhovered);
    add_dispatcher(setlayer);
    add_dispatcher(setlayerwindow);
    HyprlandAPI::addLuaFunction(PHANDLE, "hyprtasking", "is_active", lua_is_active);
}

static void init_config() {
#define REGISTER_HT_SETTING(factory, valueType, accessor, key, description, initial, ...)          \
    do {                                                                                           \
        SP<Config::Values::IValue> ivalue = makeShared<Config::Values::factory>(                   \
            "plugin:hyprtasking:" key, (description), (initial)__VA_OPT__(, ) __VA_ARGS__);        \
        const auto RET = Config::mgr()->registerPluginValue(PHANDLE, ivalue);                      \
        if (!RET) {                                                                                \
            LOG(Log::ERR, "[Hyprtasking] could not register value \"{}\"", ivalue->name());        \
        }                                                                                          \
    } while (0);
    HT_SETTINGS(REGISTER_HT_SETTING)
#undef REGISTER_HT_SETTING
}

void initializeWorkspaceOverview() {
    ht_manager = std::make_unique<HTManager>();
    init_config();
    add_dispatchers();
    register_callbacks();
    init_functions();
    register_monitors();
}

void shutdownWorkspaceOverview() {
    callbackListeners.clear();
    closeWorkspaceOverviewImmediately();
    ht_manager.reset();
    HTPassElement::scaled_context = nullptr;
}

void closeWorkspaceOverviewImmediately() {
    if (ht_manager)
        ht_manager->dismiss_all();
}

bool handleWorkspaceKeyPress(const IKeyboard::SKeyEvent& event) {
    return ht_manager && ht_manager->on_key_press(event);
}

bool handleWorkspaceButtonPress(uint32_t button) {
    return ht_manager && ht_manager->press_button(button);
}

void releaseWorkspaceButton(uint32_t button, bool cancelled) {
    if (ht_manager)
        ht_manager->release_button(button, cancelled);
}
