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
        for (const auto& range : key.highlightRanges) {
            hashCombine(seed, range.line);
            hashCombine(seed, range.start);
            hashCombine(seed, range.end);
        }
        hashCombine(seed, key.highlightStyle.colorRgba);
        hashCombine(seed, key.highlightStyle.backgroundRgba);
        hashCombine(seed, key.highlightStyle.underline);
        return seed;
    }

    template <typename LhsT, typename RhsT>
    bool equalLabelKeys(const LhsT& lhs, const RhsT& rhs) noexcept {
        if (lhs.fontSizePx != rhs.fontSizePx || lhs.maxWidthPx != rhs.maxWidthPx ||
            lhs.colorRgba != rhs.colorRgba || lhs.font != rhs.font ||
            lhs.lines.size() != rhs.lines.size() || lhs.highlightStyle != rhs.highlightStyle ||
            !std::ranges::equal(lhs.highlightRanges, rhs.highlightRanges))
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

    guint16 pangoChannel(double channel) noexcept {
        return static_cast<guint16>(std::lround(std::clamp(channel, 0.0, 1.0) * 65535.0));
    }

    constexpr std::string_view ELLIPSIS = "…";

    struct SShownText {
        std::vector<std::string>         lines;
        std::vector<Winview::STextRange> ranges;
    };

    // Drops the start of lines whose matches would otherwise be ellipsized away.
    SShownText showMatches(PangoLayout* layout, std::span<const std::string_view> lines,
                           std::span<const Winview::STextRange> ranges) {
        SShownText shown{.lines  = {lines.begin(), lines.end()},
                         .ranges = {ranges.begin(), ranges.end()}};
        if (ranges.empty())
            return shown;

        const int MAX_WIDTH = pango_layout_get_width(layout);
        pango_layout_set_width(layout, -1);
        pango_layout_set_attributes(layout, nullptr);
        setLayoutText(layout, ELLIPSIS);
        int ellipsisWidth = 0;
        pango_layout_get_size(layout, &ellipsisWidth, nullptr);

        for (size_t i = 0; i < lines.size(); ++i) {
            setLayoutText(layout, lines[i]);
            if (pango_layout_get_direction(layout, 0) == PANGO_DIRECTION_RTL)
                continue;

            const size_t START = Winview::matchViewStart(
                lines, ranges, i, {.max = MAX_WIDTH, .ellipsis = ellipsisWidth},
                [layout](size_t byte) {
                    PangoRectangle pos{};
                    pango_layout_index_to_pos(layout, static_cast<int>(byte), &pos);
                    return pos.x;
                });
            if (START == 0)
                continue;

            shown.lines[i] = std::string(ELLIPSIS).append(lines[i].substr(START));
            std::erase_if(shown.ranges,
                          [&](const auto& range) { return range.line == i && range.end <= START; });
            for (auto& range : shown.ranges) {
                if (range.line != i)
                    continue;
                range.start = std::max(range.start, START) - START + ELLIPSIS.size();
                range.end   = range.end - START + ELLIPSIS.size();
            }
        }

        pango_layout_set_width(layout, MAX_WIDTH);
        return shown;
    }

    void setLayoutHighlight(PangoLayout* layout, size_t line,
                            const COverviewLabels::SHighlight& highlight) {
        PangoAttrList* attrs = nullptr;
        for (const auto& range : highlight.ranges) {
            if (range.line != line)
                continue;
            if (!attrs)
                attrs = pango_attr_list_new();

            const auto ADD = [&](PangoAttribute* attr) {
                attr->start_index = static_cast<guint>(range.start);
                attr->end_index   = static_cast<guint>(range.end);
                pango_attr_list_insert(attrs, attr);
            };
            if (const auto& C = highlight.color; C.a > 0.0) {
                ADD(pango_attr_foreground_new(pangoChannel(C.r), pangoChannel(C.g),
                                              pangoChannel(C.b)));
                ADD(pango_attr_foreground_alpha_new(pangoChannel(C.a)));
            }
            if (const auto& C = highlight.background; C.a > 0.0) {
                ADD(pango_attr_background_new(pangoChannel(C.r), pangoChannel(C.g),
                                              pangoChannel(C.b)));
                ADD(pango_attr_background_alpha_new(pangoChannel(C.a)));
            }
            if (highlight.underline)
                ADD(pango_attr_underline_new(PANGO_UNDERLINE_SINGLE));
        }
        pango_layout_set_attributes(layout, attrs);
        if (attrs)
            pango_attr_list_unref(attrs);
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
                                 int maxWidthPx, const CHyprColor& color, std::string_view font,
                                 const SHighlight& highlight) {
    if (lines.empty() || fontSizePx <= 0 || maxWidthPx <= 0)
        return {};

    const auto          HIGHLIGHT_STYLE = highlight.ranges.empty() ?
                 SHighlightStyle{} :
                 SHighlightStyle{packColorRgba(highlight.color), packColorRgba(highlight.background),
                        highlight.underline};

    const SLabelKeyView KEY_VIEW{
        .font            = font,
        .fontSizePx      = fontSizePx,
        .maxWidthPx      = maxWidthPx,
        .colorRgba       = packColorRgba(color),
        .lines           = lines,
        .highlightRanges = highlight.ranges,
        .highlightStyle  = HIGHLIGHT_STYLE,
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

    const auto SHOWN          = showMatches(measure->layout, lines, highlight.ranges);
    auto       shownHighlight = highlight;
    shownHighlight.ranges     = SHOWN.ranges;

    std::vector<int> lineHeights;
    lineHeights.reserve(lines.size());
    int measuredWidth = 1;
    int totalHeight   = 0;

    for (size_t i = 0; i < lines.size(); ++i) {
        setLayoutText(measure->layout, SHOWN.lines[i]);
        setLayoutHighlight(measure->layout, i, shownHighlight);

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
        if (lines.size() > 1) {
            setLayoutText(measure->layout, SHOWN.lines[i]);
            setLayoutHighlight(measure->layout, i, shownHighlight);
        }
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
        .font            = std::string(font),
        .fontSizePx      = fontSizePx,
        .maxWidthPx      = maxWidthPx,
        .colorRgba       = KEY_VIEW.colorRgba,
        .lines           = {},
        .highlightRanges = {highlight.ranges.begin(), highlight.ranges.end()},
        .highlightStyle  = HIGHLIGHT_STYLE,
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
