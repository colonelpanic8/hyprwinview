#include "app_icon.hpp"

#define private   public
#define protected public
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/render/Renderer.hpp>
#undef private
#undef protected

#include <cairo/cairo.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "app_icon_loader.hpp"
#include "settings.hpp"

namespace {
    struct STextureCacheEntry {
        std::weak_ptr<const AppIconLoader::SLoadedIcon> icon;
        SP<Render::ITexture>                            texture;
    };

    struct SWindowIconCacheEntry {
        std::string          appId;
        std::string          initialAppId;
        int                  sizePx     = 0;
        uint64_t             generation = 0;
        SP<Render::ITexture> texture;
    };

    struct SWindowNameCacheEntry {
        std::string appId;
        std::string initialAppId;
        uint64_t    generation = 0;
        std::string name;
    };

    std::unordered_map<const AppIconLoader::SLoadedIcon*, STextureCacheEntry> g_textureCache;
    std::unordered_map<uintptr_t, SWindowIconCacheEntry>                      g_windowCache;
    std::unordered_map<uintptr_t, SWindowNameCacheEntry>                      g_nameCache;
    std::unique_ptr<AppIconLoader::CLoader>                                   g_loader;
    UP<SEventLoopDoLaterLock>                                                 g_initialWarm;
    std::vector<CHyprSignalListener>                                          g_warmListeners;

    AppIconLookup::SConfig                                                    iconConfig() {
        using namespace WinviewConfig;
        return {*PAPPICONTHEME(), *PAPPICONTHEMESOURCE(), *PAPPICONOVERRIDES()};
    }

    bool iconsEnabled() {
        return *WinviewConfig::PSHOWAPPICON() != 0;
    }

    bool namesEnabled() {
        return *WinviewConfig::PWINDOWTEXTAPPNAME() != 0;
    }

    AppIconLoader::CLoader& loader() {
        if (!g_loader)
            g_loader = std::make_unique<AppIconLoader::CLoader>(
                AppIconLoader::makeFileSource(AppIconLookup::SEnvironment::fromProcess()));
        return *g_loader;
    }

    SP<Render::ITexture> textureForIcon(const AppIconLoader::Icon& icon) {
        if (!icon)
            return nullptr;
        if (const auto IT = g_textureCache.find(icon.get());
            IT != g_textureCache.end() && IT->second.icon.lock() == icon)
            return IT->second.texture;

        std::erase_if(g_textureCache,
                      [](const auto& entry) { return entry.second.icon.expired(); });
        auto texture = g_pHyprRenderer->createTexture(icon->surface.get());
        g_textureCache.insert_or_assign(icon.get(), STextureCacheEntry{icon, texture});
        return texture;
    }

    std::vector<std::string> appIdsForWindow(const PHLWINDOW& window) {
        std::vector<std::string> ids;
        if (!window)
            return ids;

        for (const auto& candidate :
             {window->metadata().appID(), window->metadata().initialAppID()}) {
            if (!candidate.empty() && std::ranges::find(ids, candidate) == ids.end())
                ids.push_back(candidate);
        }

        return ids;
    }

    void dropWindowCache(const PHLWINDOW& window) {
        if (!window)
            return;
        g_windowCache.erase(reinterpret_cast<uintptr_t>(window.get()));
        g_nameCache.erase(reinterpret_cast<uintptr_t>(window.get()));
    }

    void warmWindow(const PHLWINDOW& window) {
        if (!window || !window->mapped() || (!iconsEnabled() && !namesEnabled()))
            return;
        const auto IDS = appIdsForWindow(window);
        if (IDS.empty())
            return;
        if (namesEnabled())
            loader().requestName(IDS);
        if (!iconsEnabled())
            return;
        const auto CONFIG = iconConfig();
        for (const auto& monitor : State::monitorState()->monitors())
            loader().request({IDS, appIconPixelSize(monitor->m_scale), CONFIG});
    }

    void warmWindows() {
        if (!iconsEnabled() && !namesEnabled())
            return;
        for (const auto& window : Desktop::windowState()->windows())
            warmWindow(window);
    }
}

int appIconPixelSize(double monitorScale) {
    const auto SIZE = std::max<Config::INTEGER>(1, *WinviewConfig::PAPPICONSIZE());
    return std::max(1, (int)std::round(static_cast<double>(SIZE) * monitorScale));
}

void initializeAppIconCache() {
    g_warmListeners.push_back(
        Event::bus()->m_events.window.open.listen([](const PHLWINDOW& window) {
            dropWindowCache(window);
            warmWindow(window);
        }));
    g_warmListeners.push_back(Event::bus()->m_events.window.close.listen(dropWindowCache));
    g_warmListeners.push_back(
        Event::bus()->m_events.window.class_.listen([](const PHLWINDOW& window) {
            dropWindowCache(window);
            warmWindow(window);
        }));
    g_warmListeners.push_back(Event::bus()->m_events.monitor.layoutChanged.listen(warmWindows));
    g_warmListeners.push_back(Event::bus()->m_events.config.props_refreshed.listen(
        [](const bool) { g_windowCache.clear(); }));
    g_initialWarm = g_pEventLoopManager->doLaterLock(warmWindows);
}

void uploadReadyAppIcons() {
    if (!g_loader || !iconsEnabled() || !g_loader->hasReady())
        return;

    constexpr int MAX_UPLOADS_PER_FRAME = 4;
    for (int i = 0; i < MAX_UPLOADS_PER_FRAME; ++i) {
        auto icon = g_loader->takeReady();
        if (!icon)
            break;
        textureForIcon(icon);
    }
}

SP<Render::ITexture> appIconTextureForWindow(const PHLWINDOW& window, int sizePx) {
    if (!window || sizePx <= 0)
        return nullptr;

    const auto&    APP_ID         = window->metadata().appID();
    const auto&    INITIAL_APP_ID = window->metadata().initialAppID();
    const auto     KEY            = reinterpret_cast<uintptr_t>(window.get());
    const uint64_t GEN            = g_loader ? g_loader->completedGeneration() : 0;

    if (g_loader) {
        if (const auto IT = g_windowCache.find(KEY); IT != g_windowCache.end()) {
            const auto& ENTRY = IT->second;
            if (ENTRY.sizePx == sizePx && ENTRY.generation == GEN && ENTRY.appId == APP_ID &&
                ENTRY.initialAppId == INITIAL_APP_ID)
                return ENTRY.texture;
        }
    }

    auto&          activeLoader = loader();
    const uint64_t BEFORE_GEN   = activeLoader.completedGeneration();
    const auto     RESULT  = activeLoader.request({appIdsForWindow(window), sizePx, iconConfig()});
    auto           texture = RESULT ? textureForIcon(*RESULT) : nullptr;
    g_windowCache.insert_or_assign(
        KEY, SWindowIconCacheEntry{APP_ID, INITIAL_APP_ID, sizePx, BEFORE_GEN, texture});
    return texture;
}

const std::string& appNameForWindow(const PHLWINDOW& window) {
    static const std::string NONE;
    if (!window || !namesEnabled())
        return NONE;

    const auto&    APP_ID         = window->metadata().appID();
    const auto&    INITIAL_APP_ID = window->metadata().initialAppID();
    const auto     KEY            = reinterpret_cast<uintptr_t>(window.get());
    const uint64_t GEN            = loader().nameGeneration();

    if (const auto IT = g_nameCache.find(KEY); IT != g_nameCache.end()) {
        const auto& ENTRY = IT->second;
        if (ENTRY.generation == GEN && ENTRY.appId == APP_ID &&
            ENTRY.initialAppId == INITIAL_APP_ID)
            return ENTRY.name;
    }

    auto name = loader().requestName(appIdsForWindow(window)).value_or("");
    return g_nameCache
        .insert_or_assign(KEY, SWindowNameCacheEntry{APP_ID, INITIAL_APP_ID, GEN, std::move(name)})
        .first->second.name;
}

uint64_t appNameGeneration() {
    return g_loader ? g_loader->nameGeneration() : 0;
}

void invalidateAppIconCache() {
    g_windowCache.clear();
    g_nameCache.clear();
    if (g_loader)
        g_loader->invalidate(AppIconLookup::SEnvironment::fromProcess());
    warmWindows();
}

void clearAppIconCache() {
    g_warmListeners.clear();
    g_initialWarm.reset();
    g_windowCache.clear();
    g_nameCache.clear();
    g_loader.reset();
    g_textureCache.clear();
}
