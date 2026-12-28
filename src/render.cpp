#include "render.hpp"

#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/animation/WorkspaceAnimationController.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/RendererHintsPassElement.hpp>
#include <hyprutils/math/Vector2D.hpp>

#include "globals.hpp"
#include "src/helpers/time/Time.hpp"
#include "types.hpp"

using namespace Render;

// The preview box is in global logical coordinates.
void render_window_at_box(
    CRenderContext& ctx,
    PHLWINDOW window,
    PHLMONITOR monitor,
    const Time::steady_tp& time,
    CBox box
) {
    if (!window || !window->mapped() || !monitor || box.empty()
        || window->sizeAnimation()->value().x <= 0)
        return;

    // renderWindow sends a window with active transformers (wobble, motion blur) through a
    // separate pass placed at the window's real position, ignoring ignorePosition and the
    // scale/translate below, so the clip drops it. A window dragged in the overview wobbles
    // continuously, which hid its preview. Drop the effects for windows drawn here.
    if (window->effects().hasActiveTransformers())
        window->effects().reset();

    box.x -= monitor->m_position.x;
    box.y -= monitor->m_position.y;

    const float scale = box.w / window->sizeAnimation()->value().x;
    // ignorePosition avoids inheriting the workspace's slide offset during a drag.
    const auto presentation = window->presentation().renderPresentation();
    const Vector2D transform = (box.pos() / scale - presentation.floatingOffset) * monitor->m_scale;

    SRenderModifData data {};
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_TRANSLATE, transform});
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_SCALE, scale});
    IHyprRenderer::addPassElement(
        ctx,
        makeUnique<CRendererHintsPassElement>(CRendererHintsPassElement::SData {data})
    );

    g_pHyprRenderer->damageWindow(window);
    ((render_window_t)render_window)(
        g_pHyprRenderer.get(),
        ctx,
        window,
        monitor,
        presentation,
        time,
        true,
        RENDER_PASS_MAIN,
        true,
        true
    );

    IHyprRenderer::addPassElement(
        ctx,
        makeUnique<CRendererHintsPassElement>(
            CRendererHintsPassElement::SData {SRenderModifData {}}
        )
    );
}

void render_workspace_at_box(
    CRenderContext& ctx,
    PHLMONITOR monitor,
    PHLWORKSPACE workspace,
    const Time::steady_tp& time,
    CBox box
) {
    if (!monitor || box.empty() || monitor->m_transformedSize.x <= 0)
        return;
    if (workspace && workspace->m_monitor != monitor)
        workspace.reset();

    // Hyprland 0.57 expects output-oriented pixels and scales after translating.
    const float ws_scale = box.w / monitor->m_transformedSize.x;
    CBox render_box = {box.pos() / ws_scale, box.size()};

    // Hyprland only fully renders the monitor's active workspace, so make this one
    // active+visible while we render it. The caller restores the original active ws.
    if (workspace != nullptr) {
        monitor->m_activeWorkspace = workspace;
        Animation::Workspace::startAnimation(
            workspace, Animation::Workspace::ANIMATION_TYPE_IN, false, true
        );
        workspace->setVisible(true);
    }

    ((render_workspace_t)(render_workspace_hook->m_original))(
        g_pHyprRenderer.get(),
        ctx,
        monitor,
        workspace,
        time,
        render_box
    );

    if (workspace != nullptr) {
        Animation::Workspace::startAnimation(
            workspace, Animation::Workspace::ANIMATION_TYPE_OUT, false, true
        );
        workspace->setVisible(false);
    }
}
