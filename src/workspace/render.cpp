#include "render.hpp"

#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/PassElement.hpp>
#include <hyprland/src/render/pass/RendererHintsPassElement.hpp>
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprutils/math/Vector2D.hpp>
#include <hyprutils/utils/ScopeGuard.hpp>

#include "globals.hpp"
#include "pass/pass_element.hpp"
#include "types.hpp"

using namespace Render;

// Window boxes are in global logical coordinates.
void render_window_at_box(CRenderContext& ctx, PHLWINDOW window, PHLMONITOR monitor,
                          const Time::steady_tp& time, CBox box, float alpha) {
    if (!window || !window->mapped() || !monitor || box.empty())
        return;

    const auto window_size = window->sizeAnimation()->value();
    if (window_size.x <= 0 || window_size.y <= 0)
        return;

    // renderWindow sends a window with active transformers (wobble, motion blur) through a
    // separate pass placed at the window's real position, ignoring ignorePosition and the
    // scale/translate below, so the clip drops it. A window dragged in the overview wobbles
    // continuously, which hid its preview. Drop the effects for windows drawn here.
    if (window->effects().hasActiveTransformers())
        window->effects().reset();

    box.x -= monitor->m_position.x;
    box.y -= monitor->m_position.y;

    // ignorePosition draws the window at the monitor origin, sidestepping the workspace
    // render offset that stays non-zero for slid-out workspaces.
    const auto     presentation = window->presentation().renderPresentation();
    const float    scale        = box.w / window_size.x;
    const Vector2D transform = (box.pos() / scale - presentation.floatingOffset) * monitor->m_scale;

    const CBox     clip = CBox{box.pos(), box.size()}.scale(monitor->m_scale).round();
    IHyprRenderer::addPassElement(ctx, makeUnique<HTPassElement>(true, clip, alpha));

    SRenderModifData data{};
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_TRANSLATE, transform});
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_SCALE, scale});
    IHyprRenderer::addPassElement(
        ctx, makeUnique<CRendererHintsPassElement>(CRendererHintsPassElement::SData{data}));

    ((render_window_t)render_window)(g_pHyprRenderer.get(), ctx, window, monitor, presentation,
                                     time, true, RENDER_PASS_MAIN, true, true);

    IHyprRenderer::addPassElement(ctx,
                                  makeUnique<CRendererHintsPassElement>(
                                      CRendererHintsPassElement::SData{SRenderModifData{}}));
    IHyprRenderer::addPassElement(ctx, makeUnique<HTPassElement>());
}

void render_drag_preview(CRenderContext& ctx, PHLMONITOR monitor, const Time::steady_tp& time) {
    const auto window = ht_manager->dragged_window();
    if (!window || !window->mapped() || !monitor || window->sizeAnimation()->value().x <= 0)
        return;
    const auto view = ht_manager->get_view_from_cursor();
    if (!view)
        return;

    const auto mouse = g_pInputManager->getMouseCoordsInternal();
    const auto preview_scale =
        ht_manager->drag_preview_scale(window, view->layout->drag_window_scale());
    CBox box =
        window->getWindowMainSurfaceBox().translate(-mouse).scale(preview_scale).translate(mouse);
    if (box.intersection(monitor->logicalBox()).empty())
        return;

    g_pHyprRenderer->damageWindow(window);
    render_window_at_box(ctx, window, monitor, time, box);
}

void HTLayoutBase::render_workspace_at_box(CRenderContext& ctx, PHLMONITOR monitor,
                                           PHLWORKSPACE workspace, const Time::steady_tp& time,
                                           CBox box) {
    if (!monitor || box.empty() || monitor->m_transformedSize.x <= 0)
        return;
    if (workspace && workspace->m_monitor != monitor)
        workspace.reset();

    // Hyprland 0.57 expects output-oriented pixels and scales after translating.
    const float ws_scale   = box.w / monitor->m_transformedSize.x;
    CBox        render_box = {box.pos() / ws_scale, box.size()};

    // Give renderWorkspace a stationary, visible tile. Never warp a live animation,
    // which would discard its target and run any pending completion callback.
    const auto original      = monitor->m_activeWorkspace;
    const bool visible       = workspace && workspace->visible();
    const bool forced        = workspace && workspace->m_forceRendering;
    const bool previous_tile = std::exchange(rendering_workspace_tile, true);
    if (workspace) {
        std::swap(workspace->m_renderOffset, preview_offset);
        std::swap(workspace->m_alpha, preview_alpha);
        workspace->m_forceRendering = false;
        workspace->setVisible(true);
        monitor->m_activeWorkspace = workspace;
    }
    Hyprutils::Utils::CScopeGuard restore([&] {
        if (workspace) {
            monitor->m_activeWorkspace = original;
            workspace->setVisible(visible);
            workspace->m_forceRendering = forced;
            std::swap(workspace->m_alpha, preview_alpha);
            std::swap(workspace->m_renderOffset, preview_offset);
        }
        rendering_workspace_tile = previous_tile;
    });

    IHyprRenderer::addPassElement(ctx, makeUnique<HTPassElement>(true));
    ((render_workspace_t)render_workspace_hook->m_original)(g_pHyprRenderer.get(), ctx, monitor,
                                                            workspace, time, render_box);
    IHyprRenderer::addPassElement(ctx, makeUnique<HTPassElement>());
}
