#ifndef HYPRWINVIEW_LUA_ARGS_HPP
#define HYPRWINVIEW_LUA_ARGS_HPP

#include <lua.hpp>

#include <array>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#if __has_include(<xkbcommon/xkbcommon.h>)
#include "overview/command.hpp"
#include "overview/keys.hpp"
#endif

namespace Winview {
    namespace Lua {
        // Raw Lua accessors only, so no metamethod can raise while C++ objects are live.
        inline std::optional<std::string_view> rawString(lua_State* L, int index) {
            if (lua_type(L, index) != LUA_TSTRING)
                return std::nullopt;
            std::size_t length = 0;
            const auto* data   = lua_tolstring(L, index, &length);
            return std::string_view(data, length);
        }

        inline std::optional<bool> rawBoolean(lua_State* L, int index) {
            if (lua_type(L, index) != LUA_TBOOLEAN)
                return std::nullopt;
            return lua_toboolean(L, index) != 0;
        }

        // A Lua sequence of strings with no other keys.
        inline std::optional<std::vector<std::string>> readStringArray(lua_State* L, int index) {
            index = lua_absindex(L, index);
            if (lua_type(L, index) != LUA_TTABLE)
                return std::nullopt;

            const auto               LENGTH = lua_rawlen(L, index);
            std::vector<std::string> values;
            values.reserve(LENGTH);
            for (lua_Unsigned i = 1; i <= LENGTH; ++i) {
                lua_rawgeti(L, index, static_cast<lua_Integer>(i));
                const auto VALUE = rawString(L, -1);
                if (!VALUE) {
                    lua_pop(L, 1);
                    return std::nullopt;
                }
                values.emplace_back(*VALUE);
                lua_pop(L, 1);
            }

            lua_Unsigned entries = 0;
            lua_pushnil(L);
            while (lua_next(L, index) != 0) {
                ++entries;
                lua_pop(L, 1);
            }
            if (entries != LENGTH)
                return std::nullopt;

            return values;
        }
    }

#if __has_include(<xkbcommon/xkbcommon.h>)
    // Readers use only raw Lua accessors, so no metamethod can raise while C++ objects are live.
    std::expected<SOverviewCommand, std::string> readOverviewCommand(lua_State* L, int index);
    std::expected<KeyOverrides, std::string>     readKeyOverrides(lua_State* L, int index);
#endif

    // Lua is built as C, so lua_error longjmps past C++ frames without running destructors.
    // Run `body` to completion first and raise its error from a frame that owns only trivially
    // destructible state.
    template <typename F>
    int luaBoundary(lua_State* L, F body) {
        static_assert(std::is_trivially_destructible_v<F>);
        std::array<char, 512> message{};
        std::size_t           length = 0;
        {
            const std::expected<void, std::string> RESULT = body(L);
            if (RESULT)
                return 0;
            length = RESULT.error().copy(message.data(), message.size());
        }
        static_assert(std::is_trivially_destructible_v<decltype(message)>);
        lua_pushlstring(L, message.data(), length);
        return lua_error(L);
    }
}

#endif
