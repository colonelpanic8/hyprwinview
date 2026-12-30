#include "app_icon_lookup.hpp"
#include "strings.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>
#include <string_view>
#include <sys/stat.h>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace AppIconLookup {
    using Winview::lowercase;
    using Winview::trim;

    namespace {
        namespace fs = std::filesystem;

        enum class EDirType : uint8_t {
            Fixed,
            Scalable,
            Threshold,
        };

        struct SDesktopEntry {
            std::string id;
            std::string name;
            std::string startupWMClass;
            std::string icon;
        };

        struct SDesktopIndex {
            std::vector<SDesktopEntry>              entries;
            std::unordered_map<std::string, size_t> byKey;
        };

        struct SIconThemeDirectory {
            std::string name;
            EDirType    type        = EDirType::Threshold;
            int         size        = 0;
            int         scale       = 1;
            int         minSize     = 0;
            int         maxSize     = 0;
            int         threshold   = 2;
            int         contextRank = 1;
        };

        struct SThemeDirEntry {
            fs::path            path;
            SIconThemeDirectory dir;
            size_t              rootIndex   = 0;
            size_t              dirIndex    = 0;
            int                 contextRank = 1;
        };

        struct SScoredDir {
            int    baseScore = 0;
            size_t entryIdx  = 0;
        };

        struct SIconTheme {
            std::vector<fs::path>                            roots;
            std::vector<std::string>                         inherits;
            std::vector<SThemeDirEntry>                      existingDirs;
            std::unordered_map<int, std::vector<SScoredDir>> dirsBySize;
        };

        struct SIconFileName {
            std::string name;
            bool        isSvg = false;
        };

        struct SFileStamp {
            bool   exists   = false;
            dev_t  dev      = 0;
            ino_t  ino      = 0;
            off_t  size     = 0;
            time_t mtimeSec = 0;
            long   mtimeNs  = 0;
            time_t ctimeSec = 0;
            long   ctimeNs  = 0;

            bool   operator==(const SFileStamp&) const = default;
        };

        using SIniData      = std::map<std::string, std::map<std::string, std::string>>;
        using SOverridesMap = std::unordered_map<std::string, std::string>;

        struct SResolverState {
            SEnvironment                                                          env;
            std::unordered_map<std::string, std::optional<SDesktopEntry>>         desktopEntryCache;
            std::unordered_map<std::string, std::optional<std::string>>           iconPathCache;
            std::unordered_map<std::string, std::optional<SIconTheme>>            iconThemeCache;
            std::optional<SDesktopIndex>                                          desktopIndex;
            std::optional<std::unordered_map<std::string, std::vector<fs::path>>> legacyIconIndex;
            std::map<std::pair<std::string, std::string>, std::vector<std::string>> themeNames;
            std::optional<std::vector<SFileStamp>>         themeConfigStamps;
            std::unordered_map<std::string, SOverridesMap> overridesCache;
        };

        // Prefer a larger raster over upscaling a smaller one whenever the theme
        // provides one; the rendered texture is still capped by app_icon_size.
        constexpr int UNDERSIZED_RASTER_PENALTY = 1'000'000;

        std::string   envString(const char* name) {
            const char* VALUE = std::getenv(name);
            return VALUE ? std::string(VALUE) : std::string{};
        }

        std::vector<std::string> splitList(const std::string& value, char delimiter) {
            std::vector<std::string> result;
            std::stringstream        stream(value);
            std::string              token;
            while (std::getline(stream, token, delimiter)) {
                token = trim(token);
                if (!token.empty())
                    result.push_back(token);
            }

            return result;
        }

        int parseInt(const std::string& value, int fallback = 0) {
            try {
                size_t    consumed = 0;
                const int result   = std::stoi(value, &consumed);
                return consumed == value.size() ? result : fallback;
            } catch (...) { return fallback; }
        }

        EDirType parseDirType(const std::string& value) {
            const auto LOWER = lowercase(value);
            if (LOWER == "scalable")
                return EDirType::Scalable;
            if (LOWER == "threshold")
                return EDirType::Threshold;
            return EDirType::Fixed;
        }

        std::vector<std::string> splitEnvPaths(std::string_view                value,
                                               const std::vector<std::string>& defaults) {
            if (value.empty())
                return defaults;

            std::vector<std::string> paths;
            size_t                   pos = 0;
            while (pos <= value.size()) {
                const auto NEXT = value.find(':', pos);
                auto       part = trim(value.substr(
                    pos, NEXT == std::string_view::npos ? std::string_view::npos : NEXT - pos));
                if (!part.empty())
                    paths.push_back(std::move(part));
                if (NEXT == std::string_view::npos)
                    break;
                pos = NEXT + 1;
            }

            return paths.empty() ? defaults : paths;
        }

        void appendUniquePath(std::vector<fs::path>& paths, fs::path candidate) {
            if (candidate.empty())
                return;
            if (std::ranges::find(paths, candidate) == paths.end())
                paths.push_back(std::move(candidate));
        }

        fs::path configHomePath(const SEnvironment& env) {
            if (!env.xdgConfigHome.empty())
                return env.xdgConfigHome;

            return !env.home.empty() ? fs::path(env.home) / ".config" : fs::path{};
        }

        std::vector<fs::path> dataDirs(const SEnvironment& env) {
            std::vector<fs::path> dirs;

            if (!env.xdgDataHome.empty())
                appendUniquePath(dirs, env.xdgDataHome);
            else if (!env.home.empty())
                appendUniquePath(dirs, fs::path(env.home) / ".local/share");

            for (const auto& path :
                 splitEnvPaths(env.xdgDataDirs, {"/usr/local/share", "/usr/share"}))
                appendUniquePath(dirs, path);

            return dirs;
        }

        std::vector<fs::path> iconThemeBaseDirs(const SEnvironment& env) {
            auto                  dirs = dataDirs(env);
            std::vector<fs::path> bases;

            if (!env.home.empty())
                appendUniquePath(bases, fs::path(env.home) / ".icons");

            for (const auto& dir : dirs)
                appendUniquePath(bases, dir / "icons");

            return bases;
        }

        bool hasImageExtension(const fs::path& path) {
            const auto EXT = lowercase(path.extension().string());
            return EXT == ".png" || EXT == ".svg";
        }

        SIniData parseIniFile(const fs::path& path) {
            std::ifstream file(path);
            if (!file)
                return {};

            SIniData    data;
            std::string section;
            std::string line;
            while (std::getline(file, line)) {
                line = trim(line);
                if (line.empty() || line.starts_with('#') || line.starts_with(';'))
                    continue;

                if (line.starts_with('[') && line.ends_with(']')) {
                    section = line.substr(1, line.size() - 2);
                    continue;
                }

                const auto EQUAL = line.find('=');
                if (EQUAL == std::string::npos)
                    continue;

                data[section][trim(line.substr(0, EQUAL))] = trim(line.substr(EQUAL + 1));
            }

            return data;
        }

        // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
        std::optional<std::string> iniValue(const fs::path& path, const std::string& section,
                                            const std::string& key) {
            const auto DATA    = parseIniFile(path);
            const auto SECTION = DATA.find(section);
            if (SECTION == DATA.end())
                return std::nullopt;

            const auto VALUE = SECTION->second.find(key);
            if (VALUE == SECTION->second.end() || VALUE->second.empty())
                return std::nullopt;

            return VALUE->second;
        }

        std::optional<std::string> xsettingsIconThemeName(const fs::path& path) {
            std::ifstream file(path);
            if (!file)
                return std::nullopt;

            std::string line;
            while (std::getline(file, line)) {
                line = trim(line);
                if (line.empty() || line.starts_with('#') || !line.starts_with("Net/IconThemeName"))
                    continue;

                auto value = trim(line.substr(std::string_view("Net/IconThemeName").size()));
                if (value.size() >= 2 &&
                    ((value.front() == '"' && value.back() == '"') ||
                     (value.front() == '\'' && value.back() == '\'')))
                    value = value.substr(1, value.size() - 2);

                if (!value.empty())
                    return value;
            }

            return std::nullopt;
        }

        SFileStamp statFileStamp(const fs::path& path) {
            struct stat st{};
            if (::stat(path.c_str(), &st) != 0)
                return {};

            return {
                .exists   = true,
                .dev      = st.st_dev,
                .ino      = st.st_ino,
                .size     = st.st_size,
                .mtimeSec = st.st_mtim.tv_sec,
                .mtimeNs  = st.st_mtim.tv_nsec,
                .ctimeSec = st.st_ctim.tv_sec,
                .ctimeNs  = st.st_ctim.tv_nsec,
            };
        }

        std::vector<fs::path> themeConfigPaths(const SEnvironment& env) {
            std::vector<fs::path> paths;
            const auto            CONFIG_HOME = configHomePath(env);
            if (CONFIG_HOME.empty())
                return paths;

            paths.push_back(CONFIG_HOME / "xsettingsd/xsettingsd.conf");
            if (!env.home.empty())
                paths.push_back(fs::path(env.home) / ".xsettingsd");
            paths.push_back(CONFIG_HOME / "gtk-4.0/settings.ini");
            paths.push_back(CONFIG_HOME / "gtk-3.0/settings.ini");
            paths.push_back(CONFIG_HOME / "kdeglobals");
            paths.push_back(CONFIG_HOME / "qt6ct/qt6ct.conf");
            paths.push_back(CONFIG_HOME / "qt5ct/qt5ct.conf");
            return paths;
        }

        std::vector<SFileStamp> captureThemeConfigStamps(const SEnvironment& env) {
            std::vector<SFileStamp> stamps;
            const auto              PATHS = themeConfigPaths(env);
            stamps.reserve(PATHS.size());
            for (const auto& path : PATHS)
                stamps.push_back(statFileStamp(path));
            return stamps;
        }

        bool isStampPotentiallyRacy(const SFileStamp& stamp, const timespec& now) {
            if (!stamp.exists)
                return false;
            const auto withinWindow = [&](time_t sec) {
                return sec >= now.tv_sec - 1 && sec <= now.tv_sec + 1;
            };
            return withinWindow(stamp.mtimeSec) || withinWindow(stamp.ctimeSec);
        }

        std::optional<SDesktopEntry> parseDesktopFile(const fs::path& path) {
            std::ifstream file(path);
            if (!file)
                return std::nullopt;

            SDesktopEntry entry;
            entry.id = path.stem().string();

            bool        inDesktopEntry = false;
            std::string line;
            while (std::getline(file, line)) {
                line = trim(line);
                if (line.empty() || line.starts_with('#'))
                    continue;

                if (line.starts_with('[') && line.ends_with(']')) {
                    inDesktopEntry = line == "[Desktop Entry]";
                    continue;
                }

                if (!inDesktopEntry)
                    continue;

                const auto EQUAL = line.find('=');
                if (EQUAL == std::string::npos)
                    continue;

                const auto KEY = line.substr(0, EQUAL);
                const auto VAL = trim(line.substr(EQUAL + 1));

                if (KEY == "Name")
                    entry.name = VAL;
                else if (KEY == "StartupWMClass")
                    entry.startupWMClass = VAL;
                else if (KEY == "Icon")
                    entry.icon = VAL;
            }

            if (entry.icon.empty())
                return std::nullopt;

            return entry;
        }

        const SDesktopIndex* desktopIndex(SResolverState& state, const std::stop_token& stop) {
            if (state.desktopIndex)
                return &*state.desktopIndex;

            SDesktopIndex index;

            for (const auto& dir : dataDirs(state.env)) {
                const auto      APPDIR = dir / "applications";
                std::error_code ec;
                if (!fs::exists(APPDIR, ec))
                    continue;

                for (fs::recursive_directory_iterator
                         it(APPDIR, fs::directory_options::skip_permission_denied, ec),
                     end;
                     it != end; it.increment(ec)) {
                    if (stop.stop_requested())
                        return nullptr;
                    if (ec) {
                        ec.clear();
                        continue;
                    }
                    std::error_code fileEc;
                    if (!it->is_regular_file(fileEc) || it->path().extension() != ".desktop")
                        continue;

                    if (auto entry = parseDesktopFile(it->path())) {
                        const size_t IDX = index.entries.size();
                        if (!entry->id.empty())
                            index.byKey.try_emplace(lowercase(entry->id), IDX);
                        if (!entry->startupWMClass.empty())
                            index.byKey.try_emplace(lowercase(entry->startupWMClass), IDX);
                        index.entries.push_back(std::move(*entry));
                    }
                }
            }

            state.desktopIndex = std::move(index);
            return &*state.desktopIndex;
        }

        std::optional<SDesktopEntry> findDesktopEntry(SResolverState&        state,
                                                      const std::string&     appId,
                                                      const std::stop_token& stop) {
            auto&      cache = state.desktopEntryCache;
            const auto KEY   = lowercase(appId);
            if (const auto IT = cache.find(KEY); IT != cache.end())
                return IT->second;

            for (const auto& dir : dataDirs(state.env)) {
                for (const auto& candidate : {appId, KEY}) {
                    const auto      PATH = dir / "applications" / (candidate + ".desktop");
                    std::error_code ec;
                    if (!fs::is_regular_file(PATH, ec))
                        continue;

                    auto entry = parseDesktopFile(PATH);
                    cache.emplace(KEY, entry);
                    return entry;
                }
            }

            const auto* index = desktopIndex(state, stop);
            if (!index)
                return std::nullopt;

            if (const auto IT = index->byKey.find(KEY); IT != index->byKey.end()) {
                const auto& ENTRY = index->entries[IT->second];
                cache.emplace(KEY, ENTRY);
                return ENTRY;
            }

            cache.emplace(KEY, std::nullopt);
            return std::nullopt;
        }

        std::string iconLookupName(const std::string& iconName) {
            const fs::path ICON(iconName);
            const auto     EXT = lowercase(ICON.extension().string());
            if (EXT != ".png" && EXT != ".svg")
                return iconName;

            auto withoutExtension = ICON;
            withoutExtension.replace_extension("");
            return withoutExtension.string();
        }

        std::vector<SIconFileName> iconFileNames(const std::string& iconName) {
            const fs::path ICON(iconName);
            const auto     EXT = lowercase(ICON.extension().string());
            if ((EXT == ".png" || EXT == ".svg") && ICON.filename() == ICON)
                return {{iconName, EXT == ".svg"}};

            return {{iconName + ".svg", true}, {iconName + ".png", false}};
        }

        int iconDirectoryDistance(const SIconThemeDirectory& dir, int sizePx) {
            const int SCALE     = std::max(1, dir.scale);
            const int SIZE      = dir.size * SCALE;
            const int MIN_SIZE  = dir.minSize * SCALE;
            const int MAX_SIZE  = dir.maxSize * SCALE;
            const int THRESHOLD = dir.threshold * SCALE;

            if (dir.type == EDirType::Scalable) {
                if (sizePx >= MIN_SIZE && sizePx <= MAX_SIZE)
                    return 0;
                return std::min(std::abs(sizePx - MIN_SIZE), std::abs(sizePx - MAX_SIZE));
            }

            if (dir.type == EDirType::Threshold) {
                if (std::abs(sizePx - SIZE) <= THRESHOLD)
                    return 0;
                return std::abs(sizePx - SIZE) - THRESHOLD;
            }

            return std::abs(sizePx - SIZE);
        }

        int iconDirectoryNominalSize(const SIconThemeDirectory& dir) {
            return dir.size * std::max(1, dir.scale);
        }

        int iconDirectoryBaseScore(const SIconThemeDirectory& dir, int sizePx) {
            const bool SCALABLE   = dir.type == EDirType::Scalable;
            const int  DISTANCE   = iconDirectoryDistance(dir, sizePx);
            const int  NOMINAL    = SCALABLE ? sizePx : iconDirectoryNominalSize(dir);
            const bool UNDERSIZED = !SCALABLE && NOMINAL > 0 && NOMINAL < sizePx;

            return DISTANCE * 1000 + (UNDERSIZED ? UNDERSIZED_RASTER_PENALTY : 0) +
                (NOMINAL >= sizePx ? 0 : 50);
        }

        int fallbackSizeFromPath(const fs::path& path) {
            const auto PARENT = path.parent_path();
            for (auto it = PARENT.end(); it != PARENT.begin();) {
                --it;
                const auto PART = it->string();
                const auto X    = PART.find('x');
                if (X != std::string::npos) {
                    const auto SCALE_MARKER = PART.find('@', X + 1);
                    const int  SIZE =
                        std::max(parseInt(PART.substr(0, X), 0),
                                 parseInt(PART.substr(X + 1,
                                                      SCALE_MARKER == std::string::npos ?
                                                          std::string::npos :
                                                          SCALE_MARKER - X - 1),
                                          0));
                    const int SCALE = SCALE_MARKER == std::string::npos ?
                        1 :
                        parseInt(PART.substr(SCALE_MARKER + 1), 1);
                    return SIZE * std::max(1, SCALE);
                }

                const auto SIZE = parseInt(PART, 0);
                if (SIZE > 0)
                    return SIZE;
            }

            return 0;
        }

        int iconFileTieBreakScore(const fs::path& path, int nominalSize, int sizePx,
                                  bool scalable) {
            const auto EXT        = lowercase(path.extension().string());
            const bool SVG        = EXT == ".svg";
            const bool UNDERSIZED = !scalable && nominalSize > 0 && nominalSize < sizePx;

            return (UNDERSIZED ? UNDERSIZED_RASTER_PENALTY : 0) + (SVG ? 0 : 10) +
                (nominalSize >= sizePx ? 0 : 50);
        }

        std::optional<SIconTheme>& loadIconTheme(SResolverState&    state,
                                                 const std::string& themeName) {
            auto&       cache     = state.iconThemeCache;
            const auto& CACHE_KEY = themeName;
            if (const auto IT = cache.find(CACHE_KEY); IT != cache.end())
                return IT->second;

            SIconTheme              theme;
            std::optional<fs::path> indexPath;

            for (const auto& base : iconThemeBaseDirs(state.env)) {
                const auto      ROOT = base / themeName;
                std::error_code ec;
                if (!fs::is_directory(ROOT, ec))
                    continue;

                theme.roots.push_back(ROOT);
                if (!indexPath && fs::is_regular_file(ROOT / "index.theme", ec))
                    indexPath = ROOT / "index.theme";
            }

            if (theme.roots.empty())
                return cache.emplace(CACHE_KEY, std::nullopt).first->second;

            if (indexPath) {
                const auto DATA = parseIniFile(*indexPath);
                if (const auto IT = DATA.find("Icon Theme"); IT != DATA.end()) {
                    if (const auto INHERITS = IT->second.find("Inherits");
                        INHERITS != IT->second.end())
                        theme.inherits = splitList(INHERITS->second, ',');

                    if (const auto DIRS = IT->second.find("Directories");
                        DIRS != IT->second.end()) {
                        size_t dirIndex = 0;
                        for (const auto& dirName : splitList(DIRS->second, ',')) {
                            const auto DIR_SECTION = DATA.find(dirName);
                            if (DIR_SECTION == DATA.end())
                                continue;

                            SIconThemeDirectory dir;
                            dir.name = dirName;
                            if (const auto SIZE = DIR_SECTION->second.find("Size");
                                SIZE != DIR_SECTION->second.end())
                                dir.size = parseInt(SIZE->second, 0);
                            if (const auto SCALE = DIR_SECTION->second.find("Scale");
                                SCALE != DIR_SECTION->second.end())
                                dir.scale = std::max(1, parseInt(SCALE->second, 1));
                            if (const auto TYPE = DIR_SECTION->second.find("Type");
                                TYPE != DIR_SECTION->second.end())
                                dir.type = parseDirType(TYPE->second);
                            if (const auto MIN = DIR_SECTION->second.find("MinSize");
                                MIN != DIR_SECTION->second.end())
                                dir.minSize = parseInt(MIN->second, dir.size);
                            else
                                dir.minSize = dir.size;
                            if (const auto MAX = DIR_SECTION->second.find("MaxSize");
                                MAX != DIR_SECTION->second.end())
                                dir.maxSize = parseInt(MAX->second, dir.size);
                            else
                                dir.maxSize = dir.size;
                            if (const auto THRESHOLD = DIR_SECTION->second.find("Threshold");
                                THRESHOLD != DIR_SECTION->second.end())
                                dir.threshold = parseInt(THRESHOLD->second, 2);
                            if (const auto CONTEXT = DIR_SECTION->second.find("Context");
                                CONTEXT != DIR_SECTION->second.end() &&
                                lowercase(CONTEXT->second) == "applications")
                                dir.contextRank = 0;

                            if (iconDirectoryNominalSize(dir) > 0 ||
                                dir.type == EDirType::Scalable) {
                                for (size_t rootIdx = 0; rootIdx < theme.roots.size(); ++rootIdx) {
                                    const auto      DIR_PATH = theme.roots[rootIdx] / dir.name;
                                    std::error_code ec;
                                    if (fs::is_directory(DIR_PATH, ec)) {
                                        theme.existingDirs.push_back(
                                            {DIR_PATH, dir, rootIdx, dirIndex, dir.contextRank});
                                    }
                                }
                                ++dirIndex;
                            }
                        }
                    }
                }
            }

            return cache.emplace(CACHE_KEY, std::move(theme)).first->second;
        }

        const std::vector<SScoredDir>& sortedThemeDirs(SIconTheme& theme, int sizePx) {
            if (const auto IT = theme.dirsBySize.find(sizePx); IT != theme.dirsBySize.end())
                return IT->second;

            std::vector<SScoredDir> scored;
            scored.reserve(theme.existingDirs.size());
            for (size_t i = 0; i < theme.existingDirs.size(); ++i) {
                scored.push_back({iconDirectoryBaseScore(theme.existingDirs[i].dir, sizePx), i});
            }

            std::ranges::sort(scored, [&](const SScoredDir& lhs, const SScoredDir& rhs) {
                const auto& A = theme.existingDirs[lhs.entryIdx];
                const auto& B = theme.existingDirs[rhs.entryIdx];
                return std::tie(lhs.baseScore, A.contextRank, A.rootIndex, A.dirIndex) <
                    std::tie(rhs.baseScore, B.contextRank, B.rootIndex, B.dirIndex);
            });

            return theme.dirsBySize.emplace(sizePx, std::move(scored)).first->second;
        }

        // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
        std::optional<fs::path> findIconInTheme(SResolverState& state, const std::string& iconName,
                                                const std::string& themeName, int sizePx,
                                                std::unordered_set<std::string>& visited) {
            const auto& VISIT_KEY = themeName;
            if (VISIT_KEY.empty() || visited.contains(VISIT_KEY))
                return std::nullopt;

            visited.insert(VISIT_KEY);

            auto& themeOpt = loadIconTheme(state, themeName);
            if (!themeOpt)
                return std::nullopt;

            auto&                   theme            = *themeOpt;
            const auto&             ORDERED_DIRS     = sortedThemeDirs(theme, sizePx);
            const auto              FILE_NAMES       = iconFileNames(iconName);
            const int               MIN_FILE_PENALTY = FILE_NAMES.front().isSvg ? 0 : 10;
            std::optional<fs::path> bestPath;
            int                     bestScore = std::numeric_limits<int>::max();

            for (const auto& [BASE_SCORE, ENTRY_IDX] : ORDERED_DIRS) {
                if (BASE_SCORE + MIN_FILE_PENALTY >= bestScore)
                    break;

                const auto& ENTRY = theme.existingDirs[ENTRY_IDX];
                for (const auto& file : FILE_NAMES) {
                    const int SCORE = BASE_SCORE + (file.isSvg ? 0 : 10);
                    if (SCORE >= bestScore)
                        continue;

                    const auto      PATH = ENTRY.path / file.name;
                    std::error_code ec;
                    if (!fs::is_regular_file(PATH, ec))
                        continue;

                    bestScore = SCORE;
                    bestPath  = PATH;
                    if (bestScore == 0)
                        return bestPath;
                }
            }

            if (bestPath)
                return bestPath;

            // Copy inherits in case recursive loadIconTheme() rehashes state.iconThemeCache.
            const auto INHERITS = theme.inherits;
            for (const auto& inherited : INHERITS) {
                if (auto path = findIconInTheme(state, iconName, inherited, sizePx, visited))
                    return path;
            }

            if (VISIT_KEY != "hicolor")
                return findIconInTheme(state, iconName, "hicolor", sizePx, visited);

            return std::nullopt;
        }

        std::optional<std::string> gtkIconThemeName(const SEnvironment& env) {
            const auto CONFIG_HOME = configHomePath(env);
            if (CONFIG_HOME.empty())
                return std::nullopt;

            if (auto value = xsettingsIconThemeName(CONFIG_HOME / "xsettingsd/xsettingsd.conf"))
                return value;

            if (!env.home.empty()) {
                if (auto value = xsettingsIconThemeName(fs::path(env.home) / ".xsettingsd"))
                    return value;
            }

            for (const auto& path :
                 {CONFIG_HOME / "gtk-4.0/settings.ini", CONFIG_HOME / "gtk-3.0/settings.ini"}) {
                if (auto value = iniValue(path, "Settings", "gtk-icon-theme-name"))
                    return value;
            }

            return std::nullopt;
        }

        std::optional<std::string> qtIconThemeName(const SEnvironment& env) {
            const auto CONFIG_HOME = configHomePath(env);
            if (CONFIG_HOME.empty())
                return std::nullopt;

            const std::string     PLATFORM_THEME = lowercase(env.qtPlatformTheme);
            std::vector<fs::path> paths;
            if (PLATFORM_THEME.contains("qt6ct"))
                paths = {CONFIG_HOME / "qt6ct/qt6ct.conf", CONFIG_HOME / "qt5ct/qt5ct.conf",
                         CONFIG_HOME / "kdeglobals"};
            else if (PLATFORM_THEME.contains("qt5ct"))
                paths = {CONFIG_HOME / "qt5ct/qt5ct.conf", CONFIG_HOME / "qt6ct/qt6ct.conf",
                         CONFIG_HOME / "kdeglobals"};
            else
                paths = {CONFIG_HOME / "kdeglobals", CONFIG_HOME / "qt6ct/qt6ct.conf",
                         CONFIG_HOME / "qt5ct/qt5ct.conf"};

            for (const auto& path : paths) {
                if (path.filename() == "kdeglobals") {
                    if (auto value = iniValue(path, "Icons", "Theme"))
                        return value;
                } else if (auto value = iniValue(path, "Appearance", "icon_theme"))
                    return value;
            }

            return std::nullopt;
        }

        void appendUnique(std::vector<std::string>&         values,
                          const std::optional<std::string>& value) {
            if (!value || value->empty())
                return;

            if (std::ranges::find_if(values, [&](const auto& existing) {
                    return lowercase(existing) == lowercase(*value);
                }) == values.end())
                values.push_back(*value);
        }

        bool themeLookupDisabled(const SConfig& config) {
            if (!config.theme.empty())
                return false;

            const std::string SOURCE = lowercase(config.source);
            return SOURCE == "none" || SOURCE == "legacy";
        }

        bool usesThemeConfigFiles(const SConfig& config) {
            return config.theme.empty() && !themeLookupDisabled(config);
        }

        std::vector<std::string> readConfiguredThemeNames(const SEnvironment& env,
                                                          const SConfig&      config) {
            std::vector<std::string> themes;

            appendUnique(themes, config.theme);
            if (!themes.empty())
                return themes;

            if (themeLookupDisabled(config))
                return themes;

            const std::string SOURCE = lowercase(config.source);
            if (SOURCE == "gtk") {
                appendUnique(themes, gtkIconThemeName(env));
                return themes;
            }

            if (SOURCE == "qt") {
                appendUnique(themes, qtIconThemeName(env));
                return themes;
            }

            const std::string CURRENT_DESKTOP = lowercase(env.xdgCurrentDesktop);
            const std::string PLATFORM_THEME  = lowercase(env.qtPlatformTheme);
            const bool        QT_FIRST        = CURRENT_DESKTOP.contains("kde") ||
                CURRENT_DESKTOP.contains("lxqt") || PLATFORM_THEME.contains("qt") ||
                PLATFORM_THEME.contains("kde");

            if (QT_FIRST) {
                appendUnique(themes, qtIconThemeName(env));
                appendUnique(themes, gtkIconThemeName(env));
            } else {
                appendUnique(themes, gtkIconThemeName(env));
                appendUnique(themes, qtIconThemeName(env));
            }

            return themes;
        }

        const std::vector<std::string>& configuredThemeNames(SResolverState& state,
                                                             const SConfig&  config) {
            const auto KEY = std::pair{config.theme, config.source};
            if (const auto IT = state.themeNames.find(KEY); IT != state.themeNames.end())
                return IT->second;
            if (!state.themeConfigStamps && usesThemeConfigFiles(config))
                state.themeConfigStamps = captureThemeConfigStamps(state.env);
            return state.themeNames.emplace(KEY, readConfiguredThemeNames(state.env, config))
                .first->second;
        }

        std::string themeCacheKeyPart(const std::vector<std::string>& themes) {
            std::string key;
            for (const auto& theme : themes) {
                if (!key.empty())
                    key += ",";
                key += theme;
            }

            return key;
        }

        std::optional<fs::path> findIconByTheme(SResolverState& state, const std::string& iconName,
                                                int sizePx, const std::vector<std::string>& themes,
                                                const std::stop_token& stop) {
            const auto LOOKUP_NAME = iconLookupName(iconName);
            for (const auto& themeName : themes) {
                if (stop.stop_requested())
                    return std::nullopt;
                std::unordered_set<std::string> visited;
                if (auto path = findIconInTheme(state, LOOKUP_NAME, themeName, sizePx, visited))
                    return path;
            }

            std::unordered_set<std::string> visited;
            return findIconInTheme(state, LOOKUP_NAME, "hicolor", sizePx, visited);
        }

        const std::unordered_map<std::string, std::vector<fs::path>>*
        legacyIconIndex(SResolverState& state, const std::stop_token& stop) {
            if (state.legacyIconIndex)
                return &*state.legacyIconIndex;

            std::unordered_map<std::string, std::vector<fs::path>> index;
            auto walkRoot = [&](const fs::path& root, bool skipIndexedThemes) -> bool {
                std::error_code rootEc;
                if (!fs::is_directory(root, rootEc))
                    return true;

                std::error_code ec;
                for (fs::recursive_directory_iterator
                         it(root, fs::directory_options::skip_permission_denied, ec),
                     end;
                     it != end; it.increment(ec)) {
                    if (stop.stop_requested())
                        return false;
                    if (ec) {
                        ec.clear();
                        continue;
                    }
                    if (skipIndexedThemes && it.depth() == 0) {
                        std::error_code dirEc;
                        if (it->is_directory(dirEc)) {
                            std::error_code indexEc;
                            if (fs::is_regular_file(it->path() / "index.theme", indexEc)) {
                                it.disable_recursion_pending();
                                continue;
                            }
                        }
                    }
                    std::error_code fileEc;
                    if (!hasImageExtension(it->path()) || !it->is_regular_file(fileEc))
                        continue;
                    index[it->path().stem().string()].push_back(it->path());
                }
                return true;
            };

            for (const auto& base : iconThemeBaseDirs(state.env)) {
                if (!walkRoot(base, true))
                    return nullptr;
            }
            for (const auto& dir : dataDirs(state.env)) {
                if (!walkRoot(dir / "pixmaps", false))
                    return nullptr;
            }

            state.legacyIconIndex = std::move(index);
            return &*state.legacyIconIndex;
        }

        std::optional<std::string> findIconByLegacySearch(SResolverState&    state,
                                                          const std::string& iconName, int sizePx,
                                                          const std::stop_token& stop) {
            const auto* index = legacyIconIndex(state, stop);
            if (!index)
                return std::nullopt;
            const auto MATCH = index->find(iconLookupName(iconName));
            if (MATCH == index->end())
                return std::nullopt;

            std::optional<fs::path> bestPath;
            int                     bestScore = std::numeric_limits<int>::max();
            for (const auto& path : MATCH->second) {
                const int NOMINAL  = fallbackSizeFromPath(path);
                const int DISTANCE = NOMINAL > 0 ? std::abs(NOMINAL - sizePx) : sizePx;
                const int SCORE    = DISTANCE * 1000 +
                    iconFileTieBreakScore(path, NOMINAL, sizePx,
                                          lowercase(path.extension().string()) == ".svg");
                if (SCORE < bestScore) {
                    bestScore = SCORE;
                    bestPath  = path;
                }
            }
            return bestPath ? std::optional<std::string>{bestPath->string()} : std::nullopt;
        }

        std::optional<std::string> findIconPath(SResolverState& state, const std::string& iconName,
                                                int sizePx, const SConfig& config,
                                                const std::stop_token& stop) {
            if (iconName.empty())
                return std::nullopt;

            auto&       cache     = state.iconPathCache;
            const auto& THEMES    = configuredThemeNames(state, config);
            const auto  CACHE_KEY = iconName + ":" + std::to_string(sizePx) + ":" + config.theme +
                ":" + config.source + ":" + themeCacheKeyPart(THEMES);
            if (const auto IT = cache.find(CACHE_KEY); IT != cache.end())
                return IT->second;

            const fs::path  ICON(iconName);
            std::error_code ec;
            if (ICON.is_absolute() && fs::is_regular_file(ICON, ec)) {
                cache.emplace(CACHE_KEY, ICON.string());
                return ICON.string();
            }

            const auto THEME_RESULT = themeLookupDisabled(config) ?
                std::optional<fs::path>{} :
                findIconByTheme(state, iconName, sizePx, THEMES, stop);
            auto       RESULT = THEME_RESULT ? std::optional<std::string>{THEME_RESULT->string()} :
                                               findIconByLegacySearch(state, iconName, sizePx, stop);
            if (stop.stop_requested())
                return std::nullopt;
            cache.emplace(CACHE_KEY, RESULT);
            return RESULT;
        }

        const SOverridesMap& parsedOverrides(SResolverState& state, const std::string& raw) {
            if (const auto IT = state.overridesCache.find(raw); IT != state.overridesCache.end())
                return IT->second;

            SOverridesMap parsed;
            for (const auto& entry : splitList(raw, ',')) {
                const auto EQUAL = entry.find('=');
                if (EQUAL == std::string::npos)
                    continue;

                auto key  = Winview::trimmedLower(entry.substr(0, EQUAL));
                auto icon = trim(entry.substr(EQUAL + 1));
                if (!key.empty() && !icon.empty())
                    parsed.try_emplace(std::move(key), std::move(icon));
            }

            return state.overridesCache.emplace(raw, std::move(parsed)).first->second;
        }

        std::optional<std::string> iconOverrideForAppId(SResolverState&    state,
                                                        const std::string& appId,
                                                        const SConfig&     config) {
            if (config.overrides.empty())
                return std::nullopt;

            const auto& OVERRIDES = parsedOverrides(state, config.overrides);
            if (const auto IT = OVERRIDES.find(lowercase(appId)); IT != OVERRIDES.end())
                return IT->second;

            return std::nullopt;
        }

    }

    SEnvironment SEnvironment::fromProcess() {
        return {
            .home              = envString("HOME"),
            .xdgConfigHome     = envString("XDG_CONFIG_HOME"),
            .xdgDataHome       = envString("XDG_DATA_HOME"),
            .xdgDataDirs       = envString("XDG_DATA_DIRS"),
            .xdgCurrentDesktop = envString("XDG_CURRENT_DESKTOP"),
            .qtPlatformTheme   = envString("QT_QPA_PLATFORMTHEME"),
        };
    }

    struct CResolver::SState : SResolverState {};

    CResolver::CResolver(SEnvironment environment) : m_state(std::make_unique<SState>()) {
        m_state->env = std::move(environment);
    }

    CResolver::~CResolver() = default;

    std::optional<std::string> CResolver::find(const std::vector<std::string>& appIds, int sizePx,
                                               const SConfig& config, const std::stop_token& stop) {
        auto& state = *m_state;
        for (const auto& appId : appIds) {
            if (auto overrideIcon = iconOverrideForAppId(state, appId, config)) {
                if (auto path = findIconPath(state, *overrideIcon, sizePx, config, stop))
                    return path;
            }

            if (auto entry = findDesktopEntry(state, appId, stop)) {
                if (auto path = findIconPath(state, entry->icon, sizePx, config, stop))
                    return path;
            }

            if (auto path = findIconPath(state, appId, sizePx, config, stop))
                return path;
            if (stop.stop_requested())
                return std::nullopt;
        }

        return std::nullopt;
    }

    std::optional<std::string> CResolver::findName(const std::vector<std::string>& appIds,
                                                   const std::stop_token&          stop) {
        for (const auto& appId : appIds) {
            if (const auto ENTRY = findDesktopEntry(*m_state, appId, stop);
                ENTRY && !ENTRY->name.empty())
                return ENTRY->name;
            if (stop.stop_requested())
                return std::nullopt;
        }
        return std::nullopt;
    }

    bool CResolver::refreshThemes() {
        auto& state = *m_state;
        if (state.themeNames.empty())
            return false;

        const bool ANY_CONFIG_BACKED = std::ranges::any_of(state.themeNames, [](const auto& item) {
            return usesThemeConfigFiles(
                {.theme = item.first.first, .source = item.first.second, .overrides = ""});
        });
        if (!ANY_CONFIG_BACKED)
            return false;

        auto     currentStamps = captureThemeConfigStamps(state.env);
        timespec now{};
        ::clock_gettime(CLOCK_REALTIME, &now);
        const bool RACY = std::ranges::any_of(currentStamps, [&](const SFileStamp& stamp) {
            return isStampPotentiallyRacy(stamp, now);
        });
        if (state.themeConfigStamps && *state.themeConfigStamps == currentStamps && !RACY)
            return false;

        state.themeConfigStamps = std::move(currentStamps);

        bool changed = false;
        for (auto& [key, names] : state.themeNames) {
            auto current = readConfiguredThemeNames(
                state.env, {.theme = key.first, .source = key.second, .overrides = ""});
            if (current != names) {
                names   = std::move(current);
                changed = true;
            }
        }
        if (changed)
            state.iconPathCache.clear();
        return changed;
    }

    void CResolver::setEnvironment(SEnvironment environment) {
        *m_state     = {};
        m_state->env = std::move(environment);
    }

    void CResolver::clear() {
        auto env     = std::move(m_state->env);
        *m_state     = {};
        m_state->env = std::move(env);
    }
}
