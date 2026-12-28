#ifndef HYPRWINVIEW_OVERVIEW_LABELS_HPP
#define HYPRWINVIEW_OVERVIEW_LABELS_HPP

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

    COverviewLabels() = default;
    ~COverviewLabels();

    COverviewLabels(const COverviewLabels&)            = delete;
    COverviewLabels& operator=(const COverviewLabels&) = delete;
    COverviewLabels(COverviewLabels&&)                 = delete;
    COverviewLabels& operator=(COverviewLabels&&)      = delete;

    void             clear();
    STextTexture     textureForLines(std::span<const std::string_view> lines, int fontSizePx,
                                     int maxWidthPx, const CHyprColor& color, std::string_view font);

  private:
    static constexpr size_t MAX_CACHE_ENTRIES = 256;

    struct SLabelKey {
        std::string              font;
        int                      fontSizePx = 0;
        int                      maxWidthPx = 0;
        uint32_t                 colorRgba  = 0;
        std::vector<std::string> lines;
    };

    struct SLabelKeyView {
        std::string_view                  font;
        int                               fontSizePx = 0;
        int                               maxWidthPx = 0;
        uint32_t                          colorRgba  = 0;
        std::span<const std::string_view> lines;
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
