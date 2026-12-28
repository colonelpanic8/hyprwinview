#include <algorithm>
#include <any>
#include <cmath>
#include <sstream>
#include <string_view>

#define private public
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/ClearPassElement.hpp>
#include <hyprland/src/state/WorkspaceState.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#undef private

#include <hyprland/src/animation/AnimationManager.hpp>
#include <hyprland/src/config/shared/animation/AnimationTree.hpp>
#include <hyprland/src/output/Monitor.hpp>

#include "../config.hpp"
#include "../globals.hpp"
#include "../pass/pass_element.hpp"
#include "../types.hpp"
#include "geometry.hpp"
#include "layout_base.hpp"

HTLayoutBase::HTLayoutBase(VIEWID new_view_id) : view_id(new_view_id) {
    const auto config = Config::animationTree()->getAnimationPropertyConfig("workspaces");
    Animation::mgr()->createAnimation(Vector2D {}, preview_offset, config, AVARDAMAGE_NONE);
    Animation::mgr()->createAnimation(1.f, preview_alpha, config, AVARDAMAGE_NONE);
}

void HTLayoutBase::on_move_swipe(Vector2D delta) {
    ;
}

WORKSPACEID HTLayoutBase::on_move_swipe_end() {
    return WORKSPACE_INVALID;
}

WORKSPACEID HTLayoutBase::get_ws_id_in_direction(int x, int y, std::string& direction) {
    if (direction == "up") {
        y--;
    } else if (direction == "down") {
        y++;
    } else if (direction == "right") {
        x++;
    } else if (direction == "left") {
        x--;
    } else {
        return WORKSPACE_INVALID;
    }
    return get_ws_id_from_xy(x, y);
}

bool HTLayoutBase::on_mouse_axis(double delta) {
    return false;
}

bool HTLayoutBase::should_manage_mouse() {
    return true;
}

float HTLayoutBase::drag_window_scale() {
    return 1.f;
}

void HTLayoutBase::init_position() {
    ;
}

void HTLayoutBase::build_overview_layout(HTViewStage stage) {
    ;
}

void HTLayoutBase::render(CRenderContext& ctx) {
    // Keep the overview out of the monitor's precomputed background-blur cache.
    //
    // Hyprland queues the precompute-blur pass from inside renderWorkspace
    // (`if (preBlurQueued(pMonitor)) m_renderPass.add(CPreBlurElement)`), and
    // preBlurForCurrentMonitor() blurs whatever the main framebuffer holds at that
    // point. render_workspace_at_box() calls the original renderWorkspace once per
    // tile, so left alone the cache ends up holding a blurred snapshot of the tiled
    // grid -- which every surface using decoration:blur:xray (or new_optimizations)
    // then samples, long after the overview is gone.
    //
    // Suppressing the queue for the duration of the overview render leaves the cache
    // holding the real desktop, so there is nothing to repair on close. If the cache
    // was already due for a refresh, the flag is restored in post_render() and
    // Hyprland recomputes it on an ordinary frame, through its normal preRender()
    // path -- forcing the recompute ourselves instead risks hitting
    // blurMainFramebuffer()'s "null fb texture (introspection off?!)" path, which
    // clears the cache to black for a frame.
    //
    // The overview's own blur is unaffected: hook_blur_optimizations() already forces
    // the live blur path while tiles are being rendered scaled.
    if (const PHLMONITOR monitor = get_monitor()) {
        saved_blur_fb_dirty = monitor->m_blurFBDirty;
        saved_blur_fb_should_render = monitor->m_blurFBShouldRender;
        monitor->m_blurFBDirty = false;
        monitor->m_blurFBShouldRender = false;
    }

    CClearPassElement::SClearData data;
    data.color = CHyprColor {0};
    IHyprRenderer::addPassElement(ctx, makeUnique<CClearPassElement>(data));
    first_preview_element = IHyprRenderer::currentPass(ctx).m_passElements.size();
}

std::vector<WORKSPACEID> HTLayoutBase::jump_targets() const {
    std::vector<std::pair<WORKSPACEID, HTWorkspace>> ordered;
    ordered.reserve(overview_layout.size());
    for (const auto& entry : overview_layout) {
        if (entry.first <= 0 || entry.second.box.empty())
            continue;
        ordered.push_back(entry);
    }

    std::sort(ordered.begin(), ordered.end(), [](const auto& lhs, const auto& rhs) {
        if (lhs.second.y != rhs.second.y)
            return lhs.second.y < rhs.second.y;
        if (lhs.second.x != rhs.second.x)
            return lhs.second.x < rhs.second.x;
        return lhs.first < rhs.first;
    });

    std::vector<WORKSPACEID> result;
    result.reserve(ordered.size());
    for (const auto& entry : ordered)
        result.push_back(entry.first);
    return result;
}

std::optional<WORKSPACEID> HTLayoutBase::jump_target(size_t index) const {
    const auto targets = jump_targets();
    if (index >= targets.size())
        return std::nullopt;
    return targets[index];
}

void HTLayoutBase::render_jump_labels(CRenderContext& ctx) {
    if (!HTConfig::value<Config::INTEGER>("jump:enabled"))
        return;

    const PHTVIEW view = ht_manager->get_view_from_id(view_id);
    const PHLMONITOR monitor = view == nullptr ? nullptr : view->get_monitor();
    if (view == nullptr || monitor == nullptr || !view->active || view->closing)
        return;

    static auto font = CConfigValue<std::string>("misc:font_family");
    if (label_font != *font) {
        label_font = *font;
        labels = {};
    }
    const bool show_names = HTConfig::value<Config::INTEGER>("jump:show_workspace_names");
    const auto targets = jump_targets();
    const size_t count = std::min(targets.size(), LABELS.size());

    const auto tile = calculate_ws_box(0, 0, HT_VIEW_OPENED);
    if (tile.empty())
        return;
    const int font_size = std::clamp<double>(
        HTConfig::value<Config::INTEGER>("jump:label_size") * monitor->m_scale,
        1.,
        std::max(1., tile.h / 2)
    );
    const float padding = std::max(4.f, font_size * 0.35f);
    const int max_width = std::max(1., tile.w - 2 * padding);
    const Config::INTEGER label_color_value = HTConfig::value<Config::INTEGER>("jump:label_color");
    const CHyprColor label_color {label_color_value};
    const CHyprColor background_color {HTConfig::value<Config::INTEGER>("jump:label_background")};
    const CBox monitor_box {{0, 0}, monitor->m_transformedSize};

    for (size_t i = 0; i < count; i++) {
        const auto layout_it = overview_layout.find(targets[i]);
        if (layout_it == overview_layout.end())
            continue;
        const CBox& workspace_box = layout_it->second.box;
        if (workspace_box.intersection(monitor_box).empty())
            continue;

        const auto workspace = show_names ? workspace_for_monitor(targets[i], monitor) : nullptr;
        const auto label = workspace && !workspace->displayName().empty()
            ? workspace->displayName()
            : std::string(1, LABELS[i]);

        // One entry per visible key bounds the cache even when workspaces are renamed.
        auto& cached = labels[i];
        if (!cached.texture || cached.text != label || cached.font_size != font_size
            || cached.width != max_width || cached.color != label_color_value) {
            cached = {
                label,
                font_size,
                max_width,
                label_color_value,
                g_pHyprRenderer
                    ->renderText(label, label_color, font_size, false, label_font, max_width, 700)
            };
        }
        const auto& texture = cached.texture;
        if (texture == nullptr)
            continue;

        const Vector2D badge_size = texture->m_size + Vector2D {padding * 2.f, padding};
        const Vector2D badge_pos = workspace_box.pos() + (workspace_box.size() - badge_size) / 2.f;
        const CBox badge_box {badge_pos, badge_size};

        CRectPassElement::SRectData badge;
        badge.box = badge_box;
        badge.color = background_color;
        badge.round = std::round(std::min(badge_size.x, badge_size.y) * 0.22f);
        IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(badge));

        CTexPassElement::SRenderData text;
        text.tex = texture;
        text.box = CBox {badge_pos + (badge_size - texture->m_size) / 2.f, texture->m_size};
        IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(text)));
    }
}

void HTLayoutBase::post_render(CRenderContext& ctx) {
    // Tile backgrounds may clear the framebuffer. Leave earlier passes alone.
    auto& elements = IHyprRenderer::currentPass(ctx).m_passElements;
    const auto first = elements.begin() + std::min(first_preview_element, elements.size());
    elements.erase(
        std::remove_if(
            first,
            elements.end(),
            [](const auto& entry) { return entry.element->type() == EK_CLEAR; }
        ),
        elements.end()
    );
    render_jump_labels(ctx);
    IHyprRenderer::addPassElement(ctx, makeUnique<HTPassElement>());

    // Hand the blur-FB state back exactly as render() found it, so a refresh that
    // fell due while the overview was open still happens once it closes.
    if (const PHLMONITOR monitor = get_monitor()) {
        monitor->m_blurFBDirty = saved_blur_fb_dirty;
        monitor->m_blurFBShouldRender = saved_blur_fb_should_render;
    }
}

PHLMONITOR HTLayoutBase::get_monitor() {
    const auto par_view = ht_manager->get_view_from_id(view_id);
    if (par_view == nullptr)
        return nullptr;
    return par_view->get_monitor();
}

WORKSPACEID HTLayoutBase::get_ws_id_from_global(Vector2D pos) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return WORKSPACE_INVALID;

    if (!monitor->logicalBox().containsPoint(pos))
        return WORKSPACE_INVALID;

    Vector2D relative_pos = (pos - monitor->m_position) * monitor->m_scale;
    for (const auto& [id, layout] : overview_layout)
        if (layout.box.containsPoint(relative_pos))
            return id;

    return WORKSPACE_INVALID;
}

WORKSPACEID HTLayoutBase::get_ws_id_from_xy(int x, int y) {
    for (const auto& [id, layout] : overview_layout)
        if (layout.x == x && layout.y == y)
            return id;

    return WORKSPACE_INVALID;
}

CBox HTLayoutBase::get_global_ws_box(WORKSPACEID workspace_id) {
    const auto monitor = get_monitor();
    const auto tile = overview_layout.find(workspace_id);
    if (!monitor || monitor->m_scale <= 0 || tile == overview_layout.end())
        return {};
    return HTGeometry::tile_to_global(tile->second.box, monitor->m_position, monitor->m_scale);
}

Vector2D HTLayoutBase::global_to_local_ws_unscaled(Vector2D pos, WORKSPACEID workspace_id) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return {};

    const auto tile = overview_layout.find(workspace_id);
    if (monitor->m_scale <= 0 || monitor->m_transformedSize.x <= 0 || tile == overview_layout.end()
        || tile->second.box.empty())
        return {};
    return HTGeometry::global_to_workspace(
        pos,
        tile->second.box,
        monitor->m_position,
        monitor->m_scale,
        monitor->m_transformedSize.x
    );
}

Vector2D HTLayoutBase::local_ws_unscaled_to_global(Vector2D pos, WORKSPACEID workspace_id) {
    const PHLMONITOR monitor = get_monitor();
    if (monitor == nullptr)
        return {};

    const auto tile = overview_layout.find(workspace_id);
    if (monitor->m_scale <= 0 || monitor->m_transformedSize.x <= 0 || tile == overview_layout.end()
        || tile->second.box.empty())
        return {};
    return HTGeometry::workspace_to_global(
        pos,
        tile->second.box,
        monitor->m_position,
        monitor->m_scale,
        monitor->m_transformedSize.x
    );
}
