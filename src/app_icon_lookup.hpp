#ifndef HYPRWINVIEW_APP_ICON_LOOKUP_HPP
#define HYPRWINVIEW_APP_ICON_LOOKUP_HPP

#include <compare>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace AppIconLookup {
    struct SEnvironment {
        std::string         home;
        std::string         xdgConfigHome;
        std::string         xdgDataHome;
        std::string         xdgDataDirs;
        std::string         xdgCurrentDesktop;
        std::string         qtPlatformTheme;

        static SEnvironment fromProcess();
        auto                operator<=>(const SEnvironment&) const = default;
    };

    struct SConfig {
        std::string theme;
        std::string source = "auto";
        std::string overrides;
        auto        operator<=>(const SConfig&) const = default;
    };

    // Caches lookups, including misses, until clear() or a theme change seen by refreshThemes().
    // A stopped lookup returns nothing and caches nothing derived from a partial scan.
    class CResolver {
      public:
        explicit CResolver(SEnvironment environment = SEnvironment::fromProcess());
        ~CResolver();

        std::optional<std::string> find(const std::vector<std::string>& appIds, int sizePx,
                                        const SConfig& config, const std::stop_token& stop = {});
        // The desktop entry name of the first app ID that has one.
        std::optional<std::string> findName(const std::vector<std::string>& appIds,
                                            const std::stop_token&          stop = {});
        // Re-reads GTK/Qt theme settings; true when a cached theme list changed.
        bool refreshThemes();
        void setEnvironment(SEnvironment environment);
        void clear();

      private:
        struct SState;
        std::unique_ptr<SState> m_state;
    };
}

#endif
