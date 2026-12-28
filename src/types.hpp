#pragma once

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/shared/workspace/WorkspaceRule.hpp>
#include <hyprland/src/config/shared/workspace/WorkspaceRuleManager.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <charconv>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprutils/math/Box.hpp>

using namespace Render;

typedef void (*render_workspace_t)(
    void* thisptr,
    CRenderContext& ctx,
    PHLMONITOR pMonitor,
    PHLWORKSPACE pWorkspace,
    const Time::steady_tp& now,
    const CBox& geometry
);

typedef bool (*should_render_window_t)(void* thisptr, PHLWINDOW pWindow, PHLMONITOR pMonitor);
typedef void (*render_window_t)(
    void* thisptr,
    CRenderContext& ctx,
    PHLWINDOW pWindow,
    PHLMONITOR pMonitor,
    const SWindowRenderPresentation& presentation,
    const Time::steady_tp& time,
    bool decorate,
    eRenderPassMode mode,
    bool ignorePosition,
    bool standalone
);

typedef long VIEWID;

// Hyprland 0.57 replaced integer workspace IDs with a numbered/special variant.
// Hyprtasking only lays out numbered workspaces, so it keeps integer IDs and
// treats named and special workspaces as WORKSPACE_INVALID.
typedef int64_t WORKSPACEID;
inline constexpr WORKSPACEID WORKSPACE_INVALID = -1;

inline WORKSPACEID get_ws_id(const PHLWORKSPACE& workspace) {
    if (workspace == nullptr)
        return WORKSPACE_INVALID;
    const auto id = workspace->numberedID();
    return id.has_value() ? (WORKSPACEID)*id : WORKSPACE_INVALID;
}

inline PHLWORKSPACE find_workspace(WORKSPACEID id) {
    if (id <= 0 || id > UINT32_MAX)
        return nullptr;
    return State::workspaceState()
        ->query()
        .numbered(Workspace::SWorkspaceNumberedID((Workspace::WorkspaceIDContainer)id))
        .run();
}

inline PHLWORKSPACE workspace_for_monitor(WORKSPACEID id, PHLMONITOR monitor, bool create = false) {
    if (!monitor || id <= 0 || id > UINT32_MAX)
        return nullptr;

    auto workspace = find_workspace(id);
    if (!workspace && create) {
        // createNumbered honors monitor rules even when a different monitor is passed.
        const auto bound = Config::workspaceRuleMgr()->getBoundMonitorForWS(std::to_string(id));
        if (bound && bound != monitor)
            return nullptr;
        workspace = State::workspaceState()->createNumbered(
            Workspace::SWorkspaceNumberedID((Workspace::WorkspaceIDContainer)id),
            monitor
        );
    }
    return workspace && workspace->m_monitor == monitor ? workspace : nullptr;
}

inline WORKSPACEID rule_ws_id(const Config::CWorkspaceRule& rule) {
    // Workspace selectors and relative expressions are not numbered bindings.
    const auto& text = rule.m_workspaceString;
    uint32_t id = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
    if (error != std::errc {} || end != text.data() + text.size() || id == 0)
        return WORKSPACE_INVALID;
    return id;
}
