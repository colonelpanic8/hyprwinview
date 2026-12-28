#include "labels.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <hyprland/src/render/Renderer.hpp>
#include <limits>
#include <memory>
#include <pango/pangocairo.h>

namespace {
    std::unique_ptr<COverviewLabels> g_overviewLabels;

    uint32_t                         packColorRgba(const CHyprColor& color) noexcept {
        const auto quantize = [](double channel) noexcept -> uint32_t {
            return static_cast<uint32_t>(std::lround(std::clamp(channel, 0.0, 1.0) * 255.0));
        };
        return (quantize(color.r) << 24) | (quantize(color.g) << 16) | (quantize(color.b) << 8) |
            quantize(color.a);
    }

    void hashCombine(size_t& seed, size_t value) noexcept {
        seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2);
    }

    template <typename KeyT>
    size_t hashLabelKey(const KeyT& key) noexcept {
        size_t seed = std::hash<std::string_view>{}(key.font);
        hashCombine(seed, std::hash<int>{}(key.fontSizePx));
        hashCombine(seed, std::hash<int>{}(key.maxWidthPx));
        hashCombine(seed, std::hash<uint32_t>{}(key.colorRgba));
        hashCombine(seed, std::hash<size_t>{}(key.lines.size()));
        for (const auto& line : key.lines)
            hashCombine(seed, std::hash<std::string_view>{}(line));
        return seed;
    }

    template <typename LhsT, typename RhsT>
    bool equalLabelKeys(const LhsT& lhs, const RhsT& rhs) noexcept {
        if (lhs.fontSizePx != rhs.fontSizePx || lhs.maxWidthPx != rhs.maxWidthPx ||
            lhs.colorRgba != rhs.colorRgba || lhs.font != rhs.font ||
            lhs.lines.size() != rhs.lines.size())
            return false;

        for (size_t i = 0; i < lhs.lines.size(); ++i) {
            if (std::string_view{lhs.lines[i]} != std::string_view{rhs.lines[i]})
                return false;
        }
        return true;
    }

    void setLayoutText(PangoLayout* layout, std::string_view line) {
        const int BYTE_LEN =
            static_cast<int>(std::min<size_t>(line.size(), std::numeric_limits<int>::max()));
        // Pango reads exactly BYTE_LEN bytes when length >= 0, so null termination is not required.
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
        pango_layout_set_text(layout, line.data(), BYTE_LEN);
    }
}

struct COverviewLabels::SMeasureResources {
    cairo_surface_t* surface = nullptr;
    cairo_t*         cr      = nullptr;
    PangoLayout*     layout  = nullptr;

    ~SMeasureResources() {
        if (layout)
            g_object_unref(layout);
        if (cr)
            cairo_destroy(cr);
        if (surface)
            cairo_surface_destroy(surface);
    }
};

size_t COverviewLabels::SLabelKeyHash::operator()(const SLabelKey& key) const noexcept {
    return hashLabelKey(key);
}

size_t COverviewLabels::SLabelKeyHash::operator()(const SLabelKeyView& key) const noexcept {
    return hashLabelKey(key);
}

bool COverviewLabels::SLabelKeyEqual::operator()(const SLabelKey& lhs,
                                                 const SLabelKey& rhs) const noexcept {
    return equalLabelKeys(lhs, rhs);
}

bool COverviewLabels::SLabelKeyEqual::operator()(const SLabelKey&     lhs,
                                                 const SLabelKeyView& rhs) const noexcept {
    return equalLabelKeys(lhs, rhs);
}

bool COverviewLabels::SLabelKeyEqual::operator()(const SLabelKeyView& lhs,
                                                 const SLabelKey&     rhs) const noexcept {
    return equalLabelKeys(lhs, rhs);
}

bool COverviewLabels::SLabelKeyEqual::operator()(const SLabelKeyView& lhs,
                                                 const SLabelKeyView& rhs) const noexcept {
    return equalLabelKeys(lhs, rhs);
}

COverviewLabels::~COverviewLabels() {
    clear();
}

void COverviewLabels::clear() {
    lruOrder.clear();
    cache.clear();
}

bool COverviewLabels::ensureMeasureResources() {
    if (measure && measure->surface && measure->cr && measure->layout)
        return true;

    if (!measure)
        measure = std::make_unique<SMeasureResources>();

    if (!measure->surface) {
        measure->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
        if (!measure->surface || cairo_surface_status(measure->surface) != CAIRO_STATUS_SUCCESS) {
            if (measure->surface) {
                cairo_surface_destroy(measure->surface);
                measure->surface = nullptr;
            }
            return false;
        }
    }

    if (!measure->cr) {
        measure->cr = cairo_create(measure->surface);
        if (!measure->cr || cairo_status(measure->cr) != CAIRO_STATUS_SUCCESS) {
            if (measure->cr) {
                cairo_destroy(measure->cr);
                measure->cr = nullptr;
            }
            return false;
        }
    }

    if (!measure->layout) {
        measure->layout = pango_cairo_create_layout(measure->cr);
        if (!measure->layout)
            return false;
    }

    return true;
}

COverviewLabels::STextTexture
COverviewLabels::textureForLines(std::span<const std::string_view> lines, int fontSizePx,
                                 int maxWidthPx, const CHyprColor& color, std::string_view font) {
    if (lines.empty() || fontSizePx <= 0 || maxWidthPx <= 0)
        return {};

    const SLabelKeyView KEY_VIEW{
        .font       = font,
        .fontSizePx = fontSizePx,
        .maxWidthPx = maxWidthPx,
        .colorRgba  = packColorRgba(color),
        .lines      = lines,
    };

    if (const auto IT = cache.find(KEY_VIEW); IT != cache.end()) {
        lruOrder.splice(lruOrder.begin(), lruOrder, IT->second.lruIt);
        return IT->second.text;
    }

    if (!g_pHyprRenderer || !ensureMeasureResources())
        return {};

    const int CLAMPED_MAX_WIDTH =
        std::min(maxWidthPx, std::numeric_limits<int>::max() / PANGO_SCALE);
    const std::string     FONT_NAME(font.empty() ? std::string_view{"Sans"} : font);

    PangoFontDescription* fontDesc = pango_font_description_from_string(FONT_NAME.c_str());
    pango_font_description_set_weight(fontDesc, PANGO_WEIGHT_BOLD);
    pango_font_description_set_absolute_size(fontDesc,
                                             static_cast<double>(fontSizePx) * PANGO_SCALE);

    pango_cairo_update_layout(measure->cr, measure->layout);
    pango_layout_set_font_description(measure->layout, fontDesc);
    pango_layout_set_width(measure->layout, CLAMPED_MAX_WIDTH * PANGO_SCALE);
    pango_layout_set_ellipsize(measure->layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_single_paragraph_mode(measure->layout, TRUE);
    pango_layout_set_height(measure->layout, 0);
    pango_font_description_free(fontDesc);

    std::vector<int> lineHeights;
    lineHeights.reserve(lines.size());
    int measuredWidth = 1;
    int totalHeight   = 0;

    for (const auto line : lines) {
        setLayoutText(measure->layout, line);

        PangoRectangle inkRect{};
        PangoRectangle logicalRect{};
        pango_layout_get_pixel_extents(measure->layout, &inkRect, &logicalRect);

        const int lineWidth  = std::max({1, logicalRect.width, inkRect.x + inkRect.width});
        const int lineHeight = std::max(1, logicalRect.height);
        measuredWidth        = std::max(measuredWidth, lineWidth);
        totalHeight += lineHeight;
        lineHeights.push_back(lineHeight);
    }

    const int        textureWidth  = std::max(1, std::min(measuredWidth, CLAMPED_MAX_WIDTH));
    const int        textureHeight = std::max(1, totalHeight);

    cairo_surface_t* surface =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, textureWidth, textureHeight);
    if (!surface || cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        if (surface)
            cairo_surface_destroy(surface);
        return {};
    }

    cairo_t* cr = cairo_create(surface);
    if (!cr || cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
        if (cr)
            cairo_destroy(cr);
        cairo_surface_destroy(surface);
        return {};
    }

    cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);

    pango_cairo_update_layout(cr, measure->layout);
    double yOffset = 0.0;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines.size() > 1)
            setLayoutText(measure->layout, lines[i]);
        cairo_move_to(cr, 0.0, yOffset);
        pango_cairo_show_layout(cr, measure->layout);
        yOffset += static_cast<double>(lineHeights[i]);
    }

    cairo_destroy(cr);
    cairo_surface_flush(surface);

    auto texture = g_pHyprRenderer->createTexture(surface);
    cairo_surface_destroy(surface);

    if (!texture)
        return {};

    while (cache.size() >= MAX_CACHE_ENTRIES && !lruOrder.empty()) {
        const auto* oldestKey = lruOrder.back();
        const auto  evictIt   = cache.find(*oldestKey);
        lruOrder.pop_back();
        if (evictIt != cache.end())
            cache.erase(evictIt);
    }

    SLabelKey ownedKey{
        .font       = std::string(font),
        .fontSizePx = fontSizePx,
        .maxWidthPx = maxWidthPx,
        .colorRgba  = KEY_VIEW.colorRgba,
        .lines      = {},
    };
    ownedKey.lines.reserve(lines.size());
    for (const auto line : lines)
        ownedKey.lines.emplace_back(line);

    const STextTexture RESULT{
        .texture = texture,
        .size    = {static_cast<double>(textureWidth), static_cast<double>(textureHeight)}};
    auto [it, inserted] = cache.emplace(std::move(ownedKey), SCacheEntry{.text = RESULT});
    if (inserted) {
        lruOrder.push_front(&it->first);
        it->second.lruIt = lruOrder.begin();
    } else {
        it->second.text = RESULT;
        lruOrder.splice(lruOrder.begin(), lruOrder, it->second.lruIt);
    }
    return RESULT;
}

COverviewLabels& overviewLabels() {
    if (!g_overviewLabels)
        g_overviewLabels = std::make_unique<COverviewLabels>();
    return *g_overviewLabels;
}

void clearOverviewLabelCache() {
    g_overviewLabels.reset();
}
