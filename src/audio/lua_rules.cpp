#include "lua_rules.hpp"

#include <format>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "../lua_args.hpp"
#include "../strings.hpp"

namespace Audio {
    namespace {
        std::expected<SRule, std::string> readRule(lua_State* L, int table,
                                                   const std::string& path) {
            if (lua_type(L, table) != LUA_TTABLE)
                return std::unexpected(std::format("field \"{}\" must be a table", path));

            SRule rule;
            lua_pushnil(L);
            while (lua_next(L, table) != 0) {
                const auto KEY = Winview::Lua::rawString(L, -2);
                if (!KEY)
                    return std::unexpected("table keys must be strings");

                const auto FIELD = *KEY;
                if (FIELD == "ignore") {
                    const auto VALUE = Winview::Lua::rawBoolean(L, -1);
                    if (!VALUE)
                        return std::unexpected(
                            std::format("field \"{}.ignore\" must be a boolean", path));
                    rule.ignore = VALUE;
                } else if (FIELD == "disambiguate") {
                    const auto NAMES = Winview::Lua::readStringArray(L, -1);
                    if (!NAMES)
                        return std::unexpected(std::format(
                            "field \"{}.disambiguate\" must be an array of strings", path));
                    auto& list = rule.disambiguate.emplace();
                    for (const auto& name : *NAMES) {
                        const auto DISAMBIGUATOR = parseDisambiguator(name);
                        if (!DISAMBIGUATOR)
                            return std::unexpected(std::format(
                                "unknown disambiguator \"{}\" in \"{}.disambiguate\"", name, path));
                        list.push_back(*DISAMBIGUATOR);
                    }
                } else if (FIELD == "ambiguous") {
                    const auto VALUE = Winview::Lua::rawString(L, -1);
                    rule.ambiguous   = VALUE ? parseAmbiguous(*VALUE) : std::nullopt;
                    if (!rule.ambiguous)
                        return std::unexpected(std::format(
                            "field \"{}.ambiguous\" must be \"app\" or \"none\"", path));
                } else
                    return std::unexpected(std::format("unknown field \"{}.{}\"", path, FIELD));

                lua_pop(L, 1);
            }
            return rule;
        }

        std::expected<void, std::string> readApps(lua_State* L, int table, SRules& rules) {
            if (lua_type(L, table) != LUA_TTABLE)
                return std::unexpected("field \"apps\" must be a table");

            lua_pushnil(L);
            while (lua_next(L, table) != 0) {
                const auto KEY = Winview::Lua::rawString(L, -2);
                if (!KEY)
                    return std::unexpected("field \"apps\" keys must be window classes");

                auto app = Winview::lowercase(std::string(*KEY));
                if (rules.apps.contains(app))
                    return std::unexpected(std::format("app \"{}\" is set more than once", app));
                auto rule = readRule(L, lua_absindex(L, -1), "apps." + app);
                if (!rule)
                    return std::unexpected(std::move(rule.error()));
                rules.apps.emplace(std::move(app), std::move(*rule));
                lua_pop(L, 1);
            }
            return {};
        }
    }

    std::expected<SRules, std::string> readRules(lua_State* L, int index) {
        const int TABLE = lua_absindex(L, index);
        if (lua_type(L, TABLE) != LUA_TTABLE)
            return std::unexpected("argument must be a table");

        SRules rules;
        lua_pushnil(L);
        while (lua_next(L, TABLE) != 0) {
            const auto KEY = Winview::Lua::rawString(L, -2);
            if (!KEY)
                return std::unexpected("table keys must be strings");

            const auto FIELD = *KEY;
            const int  VALUE = lua_absindex(L, -1);
            if (FIELD == "default") {
                auto rule = readRule(L, VALUE, "default");
                if (!rule)
                    return std::unexpected(std::move(rule.error()));
                rules.fallback = std::move(*rule);
            } else if (FIELD == "apps") {
                if (auto result = readApps(L, VALUE, rules); !result)
                    return std::unexpected(std::move(result.error()));
            } else
                return std::unexpected(std::format("unknown field \"{}\"", FIELD));

            lua_pop(L, 1);
        }
        return rules;
    }
}
