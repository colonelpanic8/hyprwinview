#ifndef HYPRWINVIEW_CONFIG_HELPERS_HPP
#define HYPRWINVIEW_CONFIG_HELPERS_HPP

#include "strings.hpp"
#include <string>
#include <hyprland/src/config/RedirectableConfigValue.hpp>

namespace Winview {
    inline std::string configStringOr(const CRedirectableConfigValue<Config::STRING>& value,
                                      const std::string&                              fallback) {
        try {
            return *value;
        } catch (...) { return fallback; }
    }

}

#endif
