#ifndef HYPRWINVIEW_OVERVIEW_LABELS_HPP
#define HYPRWINVIEW_OVERVIEW_LABELS_HPP

#include "filter.hpp"

#include <cstddef>
#include <cstdint>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/Color.hpp>
#include <hyprland/src/render/Texture.hpp>
#include <list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class COverviewLabels {
  public:
    struct STextTexture {
        SP<Render::ITexture> texture;
        Vector2D             size;
    };

    struct SHighlight {
        std::span<const Winview::STextRange> ranges;
        // A fully transparent color leaves the text color alone.
        CHyprColor color;
        CHyprColor background;
        bool       underline = false;
    };

    COverviewLabels() = default;
    ~COverviewLabels();

    COverviewLabels(const COverviewLabels&)            = delete;
    COverviewLabels& operator=(const COverviewLabels&) = delete;
    COverviewLabels(COverviewLabels&&)                 = delete;
    COverviewLabels& operator=(COverviewLabels&&)      = delete;

    void             clear();
    STextTexture     textureForLines(std::span<const std::string_view> lines, int fontSizePx,
                                     int maxWidthPx, const CHyprColor& color, std::string_view font,
                                     const SHighlight& highlight);

  private:
    static constexpr size_t MAX_CACHE_ENTRIES = 256;

    struct SHighlightStyle {
        uint32_t colorRgba                                = 0;
        uint32_t backgroundRgba                           = 0;
        bool     underline                                = false;
        bool     operator==(const SHighlightStyle&) const = default;
    };

    struct SLabelKey {
        std::string                      font;
        int                              fontSizePx = 0;
        int                              maxWidthPx = 0;
        uint32_t                         colorRgba  = 0;
        std::vector<std::string>         lines;
        std::vector<Winview::STextRange> highlightRanges;
        SHighlightStyle                  highlightStyle;
    };

    struct SLabelKeyView {
        std::string_view                     font;
        int                                  fontSizePx = 0;
        int                                  maxWidthPx = 0;
        uint32_t                             colorRgba  = 0;
        std::span<const std::string_view>    lines;
        std::span<const Winview::STextRange> highlightRanges;
        SHighlightStyle                      highlightStyle;
    };

    struct SLabelKeyHash {
        using is_transparent = void;
        size_t operator()(const SLabelKey& key) const noexcept;
        size_t operator()(const SLabelKeyView& key) const noexcept;
    };

    struct SLabelKeyEqual {
        using is_transparent = void;
        bool operator()(const SLabelKey& lhs, const SLabelKey& rhs) const noexcept;
        bool operator()(const SLabelKey& lhs, const SLabelKeyView& rhs) const noexcept;
        bool operator()(const SLabelKeyView& lhs, const SLabelKey& rhs) const noexcept;
        bool operator()(const SLabelKeyView& lhs, const SLabelKeyView& rhs) const noexcept;
    };

    using LruList = std::list<const SLabelKey*>;

    struct SCacheEntry {
        STextTexture      text;
        LruList::iterator lruIt;
    };

    struct SMeasureResources;

    bool ensureMeasureResources();

    std::unordered_map<SLabelKey, SCacheEntry, SLabelKeyHash, SLabelKeyEqual> cache;
    LruList                                                                   lruOrder;
    std::unique_ptr<SMeasureResources>                                        measure;
};

COverviewLabels& overviewLabels();
void             clearOverviewLabelCache();

#endif
