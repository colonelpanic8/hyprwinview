#include "app_icon_lookup.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using AppIconLookup::SConfig;

static void writeFile(const fs::path& path, const std::string& contents = "") {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << contents;
}

static void expectPath(const std::optional<std::string>& result, const fs::path& expected) {
    if (result != expected.string())
        throw std::runtime_error("expected " + expected.string() + ", got " +
                                 result.value_or("missing"));
}

static void expectMissing(const std::optional<std::string>& result) {
    if (result)
        throw std::runtime_error("expected missing icon, got " + *result);
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 2;
    const fs::path ROOT   = fs::absolute(argv[1]);
    const auto     DATA   = ROOT / "data";
    const auto     SYSTEM = ROOT / "system";
    const auto     CONFIG = ROOT / "config";
    setenv("HOME", ROOT.c_str(), 1);
    setenv("XDG_DATA_HOME", DATA.c_str(), 1);
    setenv("XDG_DATA_DIRS", SYSTEM.c_str(), 1);
    setenv("XDG_CONFIG_HOME", CONFIG.c_str(), 1);
    setenv("XDG_CURRENT_DESKTOP", "", 1);
    setenv("QT_QPA_PLATFORMTHEME", "", 1);

    AppIconLookup::CResolver resolver;
    const auto findAppIconPath = [&](const std::vector<std::string>& appIds, int sizePx,
                                     const SConfig& config) {
        return resolver.find(appIds, sizePx, config);
    };

    const std::string INDEX =
        "[Icon Theme]\nDirectories=16x16/apps,48x48/apps,96x96/apps,scalable/apps\n"
        "[16x16/apps]\nSize=16\nType=Fixed\n"
        "[48x48/apps]\nSize=48\nType=Fixed\n"
        "[96x96/apps]\nSize=96\nType=Fixed\n"
        "[scalable/apps]\nSize=48\nType=Scalable\nMinSize=16\nMaxSize=256\n";
    const auto THEME = DATA / "icons/test";
    writeFile(THEME / "index.theme", INDEX);
    writeFile(SYSTEM / "icons/test/index.theme", INDEX);
    writeFile(THEME / "16x16/apps/raster.png");
    writeFile(THEME / "96x96/apps/raster.png");
    writeFile(THEME / "48x48/apps/tie.png");
    writeFile(THEME / "48x48/apps/tie.svg");
    writeFile(SYSTEM / "icons/test/48x48/apps/tie.svg");
    writeFile(THEME / "scalable/apps/vector.svg");
    const SConfig THEMED{.theme = "test", .overrides = ""};
    expectPath(findAppIconPath({"raster"}, 48, THEMED), THEME / "96x96/apps/raster.png");
    expectPath(findAppIconPath({"tie"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    expectPath(findAppIconPath({"vector"}, 72, THEMED), THEME / "scalable/apps/vector.svg");

    writeFile(DATA / "icons/parent/index.theme", "[Icon Theme]\nInherits=child\n");
    writeFile(DATA / "icons/child/index.theme", INDEX + "\n[Icon Theme]\nInherits=parent\n");
    writeFile(DATA / "icons/child/48x48/apps/inherited.png");
    writeFile(DATA / "icons/hicolor/index.theme", INDEX);
    writeFile(DATA / "icons/hicolor/48x48/apps/standard.png");
    const SConfig INHERITED{.theme = "parent", .overrides = ""};
    expectPath(findAppIconPath({"inherited"}, 48, INHERITED),
               DATA / "icons/child/48x48/apps/inherited.png");
    expectPath(findAppIconPath({"standard"}, 48, INHERITED),
               DATA / "icons/hicolor/48x48/apps/standard.png");
    expectMissing(findAppIconPath({"missing"}, 48, INHERITED));

    const auto LEGACY = DATA / "icons/unindexed";
    writeFile(LEGACY / "32x32/apps/legacy.png");
    writeFile(LEGACY / "64x64/apps/legacy.png");
    writeFile(LEGACY / "48x48@2/apps/scaled.png");
    writeFile(DATA / "pixmaps/other.SVG");
    fs::create_symlink(DATA / "pixmaps/other.SVG", DATA / "pixmaps/linked.svg");
    const SConfig FALLBACK{.theme = "", .source = "legacy", .overrides = ""};
    resolver.clear();
    expectPath(findAppIconPath({"legacy"}, 32, FALLBACK), LEGACY / "32x32/apps/legacy.png");
    expectPath(findAppIconPath({"legacy.png"}, 48, FALLBACK), LEGACY / "64x64/apps/legacy.png");
    expectPath(findAppIconPath({"scaled"}, 96, FALLBACK), LEGACY / "48x48@2/apps/scaled.png");
    expectPath(findAppIconPath({"other"}, 48, FALLBACK), DATA / "pixmaps/other.SVG");
    expectPath(findAppIconPath({"linked"}, 48, FALLBACK), DATA / "pixmaps/linked.svg");
    expectMissing(findAppIconPath({"late"}, 48, FALLBACK));
    writeFile(DATA / "pixmaps/late.svg");
    expectMissing(findAppIconPath({"late"}, 48, FALLBACK));
    resolver.clear();
    expectPath(findAppIconPath({"late"}, 48, FALLBACK), DATA / "pixmaps/late.svg");

    writeFile(DATA / "applications/editor.desktop",
              "[Desktop Entry]\nName=Fancy Editor\nIcon=tie\nStartupWMClass=EditorClass\n"
              "[Desktop Action new]\nName=New Window\n");
    resolver.clear();
    expectPath(findAppIconPath({"editor"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    expectPath(findAppIconPath({"EditorClass"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    if (resolver.findName({"unknown", "EditorClass"}) != "Fancy Editor" ||
        resolver.findName({"unknown"}))
        throw std::runtime_error("app name did not come from the desktop entry");
    expectPath(findAppIconPath({"unknown", "editor"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    expectPath(findAppIconPath({"editor"}, 48, {.theme = "test", .overrides = "EDITOR = vector"}),
               THEME / "scalable/apps/vector.svg");
    expectPath(findAppIconPath(
                   {"editor"}, 48,
                   {.theme = "", .overrides = "editor=" + (DATA / "pixmaps/other.SVG").string()}),
               DATA / "pixmaps/other.SVG");

    writeFile(DATA / "applications/nested/scanned.desktop",
              "[Desktop Entry]\nIcon=late\nStartupWMClass=ScannedClass\n");
    resolver.clear();
    std::stop_source stopped;
    stopped.request_stop();
    expectMissing(resolver.find({"ScannedClass"}, 48, FALLBACK, stopped.get_token()));
    expectPath(findAppIconPath({"ScannedClass"}, 48, FALLBACK), DATA / "pixmaps/late.svg");

    writeFile(CONFIG / "gtk-3.0/settings.ini", "[Settings]\ngtk-icon-theme-name=test\n");
    resolver.clear();
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               THEME / "48x48/apps/tie.svg");
    writeFile(CONFIG / "gtk-3.0/settings.ini", "[Settings]\ngtk-icon-theme-name=child\n");
    writeFile(DATA / "icons/child/48x48/apps/tie.svg");
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               THEME / "48x48/apps/tie.svg");
    if (!resolver.refreshThemes() || resolver.refreshThemes())
        throw std::runtime_error("theme refresh did not report exactly one change");
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               DATA / "icons/child/48x48/apps/tie.svg");
    expectPath(findAppIconPath({"tie"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               DATA / "icons/child/48x48/apps/tie.svg");

    // Legacy fallback must skip indexed themes (directories containing index.theme) while still
    // finding unindexed icon trees and pixmaps.
    writeFile(THEME / "48x48/apps/indexed_only.png");
    resolver.clear();
    expectMissing(findAppIconPath({"indexed_only"}, 48, FALLBACK));
    expectPath(findAppIconPath({"legacy"}, 32, FALLBACK), LEGACY / "32x32/apps/legacy.png");
    expectPath(findAppIconPath({"other"}, 48, FALLBACK), DATA / "pixmaps/other.SVG");

    // Context=Applications directories take precedence over non-application contexts on a tie.
    const auto CTX_THEME = DATA / "icons/ctxtheme";
    writeFile(CTX_THEME / "index.theme",
              "[Icon Theme]\nDirectories=48x48/actions,48x48/apps\n"
              "[48x48/actions]\nSize=48\nType=Fixed\nContext=Actions\n"
              "[48x48/apps]\nSize=48\nType=Fixed\nContext=Applications\n");
    writeFile(CTX_THEME / "48x48/actions/dual.svg");
    writeFile(CTX_THEME / "48x48/apps/dual.svg");
    resolver.clear();
    expectPath(findAppIconPath({"dual"}, 48, {.theme = "ctxtheme", .overrides = ""}),
               CTX_THEME / "48x48/apps/dual.svg");

    // Same-length rapid rewrite of settings.ini must still be detected by refreshThemes().
    writeFile(DATA / "icons/abcd/index.theme", INDEX);
    writeFile(DATA / "icons/abcd/48x48/apps/tie.svg");
    writeFile(CONFIG / "gtk-3.0/settings.ini", "[Settings]\ngtk-icon-theme-name=test\n");
    resolver.clear();
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               THEME / "48x48/apps/tie.svg");
    writeFile(CONFIG / "gtk-3.0/settings.ini", "[Settings]\ngtk-icon-theme-name=abcd\n");
    if (!resolver.refreshThemes() || resolver.refreshThemes())
        throw std::runtime_error("same-length theme rewrite did not report exactly one change");
    expectPath(findAppIconPath({"tie"}, 48, {.theme = "", .source = "gtk", .overrides = ""}),
               DATA / "icons/abcd/48x48/apps/tie.svg");

    // SEnvironment snapshot isolation: mutating process env after constructing CResolver must not
    // affect it, while setEnvironment() explicitly switches snapshots.
    const auto               SNAPSHOT = AppIconLookup::SEnvironment::fromProcess();
    AppIconLookup::CResolver isolated(SNAPSHOT);
    const auto               ALT_DATA = ROOT / "alt_data";
    writeFile(ALT_DATA / "pixmaps/alt_only.svg");
    setenv("XDG_DATA_HOME", ALT_DATA.c_str(), 1);
    setenv("XDG_DATA_DIRS", ALT_DATA.c_str(), 1);
    setenv("XDG_CONFIG_HOME", (ROOT / "alt_config").c_str(), 1);
    isolated.clear();
    expectPath(isolated.find({"tie"}, 48, THEMED), THEME / "48x48/apps/tie.svg");
    expectMissing(isolated.find({"alt_only"}, 48, FALLBACK));
    isolated.setEnvironment(AppIconLookup::SEnvironment::fromProcess());
    expectPath(isolated.find({"alt_only"}, 48, FALLBACK), ALT_DATA / "pixmaps/alt_only.svg");
    expectMissing(isolated.find({"tie"}, 48, THEMED));

    std::cout << "Icon lookup tests passed\n";
}
