#ifndef HYPRWINVIEW_OVERVIEW_FILTER_HPP
#define HYPRWINVIEW_OVERVIEW_FILTER_HPP

#include "../strings.hpp"
#include <algorithm>
#include <cstddef>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Winview {
    inline std::vector<std::string> queryTokens(const std::string& query) {
        std::vector<std::string> result;
        std::stringstream        stream(lowercase(query));
        std::string              token;
        while (stream >> token)
            result.push_back(token);
        return result;
    }

    inline bool matchesQuery(const std::string&              searchable,
                             const std::vector<std::string>& tokens) {
        return std::ranges::all_of(tokens, [&searchable](const std::string& token) {
            return searchable.find(token) != std::string::npos;
        });
    }

    // Byte range [start, end) within one line of a label.
    struct STextRange {
        size_t line                                = 0;
        size_t start                               = 0;
        size_t end                                 = 0;
        bool   operator==(const STextRange&) const = default;
    };

    // Appends every token occurrence in text as sorted ranges, merging overlapping and adjacent ones.
    inline void appendMatchRanges(std::vector<STextRange>& ranges, size_t line,
                                  std::string_view text, const std::vector<std::string>& tokens) {
        const auto              LOWER = lowercase(std::string(text));
        std::vector<STextRange> found;
        for (const auto& token : tokens) {
            if (token.empty())
                continue;
            for (auto pos = LOWER.find(token); pos != std::string::npos;
                 pos      = LOWER.find(token, pos + 1))
                found.push_back({line, pos, pos + token.size()});
        }
        std::ranges::sort(found, {}, &STextRange::start);

        const size_t FIRST = ranges.size();
        for (const auto& range : found) {
            if (ranges.size() > FIRST && range.start <= ranges.back().end)
                ranges.back().end = std::max(ranges.back().end, range.end);
            else
                ranges.push_back(range);
        }
    }

    struct SLineWidths {
        int max      = 0;
        int ellipsis = 0;
    };

    // Byte offset where a line that is too wide should start so that its matches stay visible, or 0
    // to keep its beginning. Text that also matches in a later line does not move this one.
    // position(byte) gives the x coordinate of a byte in the unshortened line.
    template <typename PositionT>
    size_t matchViewStart(std::span<const std::string_view> lines,
                          std::span<const STextRange> ranges, size_t line,
                          const SLineWidths& widths, const PositionT& position) {
        const auto TEXT = lines[line];
        if (position(TEXT.size()) <= widths.max)
            return 0;

        const auto matchedText = [&](const STextRange& range) {
            return lowercase(
                std::string(lines[range.line].substr(range.start, range.end - range.start)));
        };
        std::set<std::string> shownLater;
        for (const auto& range : ranges) {
            if (range.line > line)
                shownLater.insert(matchedText(range));
        }
        std::vector<std::pair<STextRange, std::string>> matches;
        for (const auto& range : ranges) {
            if (range.line != line)
                continue;
            if (auto matched = matchedText(range); !shownLater.contains(matched))
                matches.emplace_back(range, std::move(matched));
        }

        const auto widthBetween = [&](size_t start, size_t end) {
            return position(end) - position(start) + (start > 0 ? widths.ellipsis : 0) +
                (end < TEXT.size() ? widths.ellipsis : 0);
        };

        // Prefer the view showing the most distinct matches, then the earliest one.
        std::set<std::string> shown;
        for (const auto& [range, matched] : matches) {
            if (widthBetween(0, range.end) <= widths.max)
                shown.insert(matched);
        }
        size_t best      = shown.size();
        size_t viewStart = 0;
        size_t viewEnd   = 0;
        for (size_t first = 0; first < matches.size(); ++first) {
            const auto START = matches[first].first.start;
            size_t     end   = matches[first].first.end;
            shown            = {matches[first].second};
            for (size_t i = first + 1; i < matches.size(); ++i) {
                if (widthBetween(START, matches[i].first.end) > widths.max)
                    break;
                if (shown.insert(matches[i].second).second)
                    end = matches[i].first.end;
            }
            if (shown.size() > best) {
                best      = shown.size();
                viewStart = START;
                viewEnd   = end;
            }
        }
        if (viewStart == 0)
            return 0;

        // Split the spare width around the matches, or put it all in front when the rest fits.
        const int  SPARE  = std::max(0, widths.max - widthBetween(viewStart, viewEnd));
        const auto extend = [&](size_t end, int width) {
            size_t start = viewStart;
            for (size_t i = viewStart; i-- > 1;) {
                if ((static_cast<unsigned char>(TEXT[i]) & 0xC0) == 0x80)
                    continue;
                if (widthBetween(i, end) > width)
                    break;
                start = i;
            }
            return start;
        };
        if (widthBetween(viewStart, TEXT.size()) <= widths.max)
            return extend(TEXT.size(), widths.max);
        const auto CENTERED = extend(viewEnd, widths.max - SPARE / 2);
        return widthBetween(CENTERED, TEXT.size()) <= widths.max ? extend(TEXT.size(), widths.max) :
                                                                   CENTERED;
    }

    struct SWindowText {
        std::string_view title;
        std::string_view appName;
        std::string_view appId;
    };

    // Shows the app ID beside the app name when a token matches nothing else in the label.
    inline std::string appLabel(const SWindowText& window, const std::vector<std::string>& tokens) {
        if (window.appName.empty() || window.appName == window.appId)
            return std::string(window.appId);

        const auto  TITLE         = lowercase(std::string(window.title));
        const auto  NAME          = lowercase(std::string(window.appName));
        const auto  ID            = lowercase(std::string(window.appId));
        const bool  ID_ONLY_MATCH = std::ranges::any_of(tokens, [&](const std::string& token) {
            return ID.contains(token) && !TITLE.contains(token) && !NAME.contains(token);
        });

        std::string label(window.appName);
        if (ID_ONLY_MATCH)
            label.append(" (").append(window.appId).append(")");
        return label;
    }
}

#endif
