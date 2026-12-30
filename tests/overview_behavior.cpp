#include "overview/text.hpp"
#include "overview/filter.hpp"
#include "overview/grouping.hpp"
#include "overview/scroll.hpp"
#include "workspace/layer.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

static void expect(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

static void testFilterMatching() {
    const auto tokens = Winview::queryTokens("  TERminal\tBuild\n");
    expect(tokens == std::vector<std::string>{"terminal", "build"}, "filter normalization changed");
    expect(Winview::matchesQuery("build log terminal", tokens), "token order changed matching");
    expect(Winview::matchesQuery("terminal rebuild", tokens), "substring matching changed");
    expect(!Winview::matchesQuery("terminal", tokens), "missing query token matched");
    expect(!Winview::matchesQuery("browser build", tokens), "reused query matched a missing token");
    expect(Winview::matchesQuery("", Winview::queryTokens(" \t\n")),
           "blank query excluded a window");
    expect(Winview::matchesQuery("résumé 😀", Winview::queryTokens("résumé 😀")),
           "UTF-8 query changed");
}

static void testMatchRanges() {
    const auto rangesFor = [](std::string_view text, const std::string& query) {
        std::vector<Winview::STextRange> ranges;
        Winview::appendMatchRanges(ranges, 1, text, Winview::queryTokens(query));
        return ranges;
    };
    using Ranges = std::vector<Winview::STextRange>;
    expect(rangesFor("Fire and fire", "FIRE") == Ranges{{1, 0, 4}, {1, 9, 13}},
           "case-insensitive occurrences were missed");
    expect(rangesFor("Firefox Nightly", "refo night fire") == Ranges{{1, 0, 6}, {1, 8, 13}},
           "overlapping tokens were not merged in order");
    expect(rangesFor("aaaa", "aa") == Ranges{{1, 0, 4}}, "self-overlapping match was truncated");
    expect(rangesFor("Le résumé 😀", "résumé") == Ranges{{1, 3, 11}}, "UTF-8 match range changed");
    expect(rangesFor("Terminal", "browser").empty() && rangesFor("Terminal", " ").empty(),
           "unmatched text was highlighted");
}

// Renders a title in a monospace label, as labels.cpp does.
static std::string shownTitle(std::string_view title, std::string_view app,
                              const std::string& query, int width) {
    const auto                       TOKENS = Winview::queryTokens(query);
    const std::string_view           lines[]{title, app};
    std::vector<Winview::STextRange> ranges;
    Winview::appendMatchRanges(ranges, 0, title, TOKENS);
    Winview::appendMatchRanges(ranges, 1, app, TOKENS);
    const auto position = [&](size_t byte) {
        return static_cast<int>(std::ranges::count_if(
            title.substr(0, byte), [](unsigned char c) { return (c & 0xC0) != 0x80; }));
    };
    const auto START =
        Winview::matchViewStart(lines, ranges, 0, {.max = width, .ellipsis = 1}, position);
    return (START > 0 ? "<" : "") + std::string(title.substr(START));
}

static void testMatchView() {
    const std::string TITLE = "the first words, a needle in the middle, then the last words";
    expect(shownTitle(TITLE, "App", "needle", 100) == TITLE, "title that fits was moved");
    expect(shownTitle(TITLE, "App", "first", 20) == TITLE, "visible match moved the title");
    expect(shownTitle(TITLE, "Needle", "needle", 20) == TITLE,
           "match shown in the app name moved the title");
    expect(shownTitle(TITLE, "App", "missing", 20) == TITLE, "unmatched title was moved");

    const auto MIDDLE = shownTitle(TITLE, "App", "needle", 20);
    expect(MIDDLE.starts_with("<") && MIDDLE.find("needle") > 1 && MIDDLE.find("needle") + 6 < 19,
           "middle match was not shown with context on both sides");
    expect(shownTitle(TITLE, "App", "last", 20) == "<" + TITLE.substr(TITLE.size() - 19),
           "match near the end did not fill the label");
    const auto BOTH = shownTitle(TITLE, "App", "the needle", 20).substr(0, 19);
    expect(BOTH.contains("the") && BOTH.contains("needle"),
           "a view showing every matched word was not preferred");
    expect(shownTitle("ééééééééééneedle", "App", "needle", 10) == "<éééneedle",
           "title was cut inside a UTF-8 character");
    expect(shownTitle(TITLE, "App", "needle", 3).starts_with("<needle"),
           "match wider than the label was not shown from its start");
}

static void testAppLabel() {
    const auto label = [](std::string_view title, std::string_view name, const char* query) {
        return Winview::appLabel({title, name, "codex-desktop"}, Winview::queryTokens(query));
    };
    expect(label("Chat", "ChatGPT", "") == "ChatGPT", "app name was not shown");
    expect(label("Chat", "", "chat") == "codex-desktop", "missing app name hid the app ID");
    expect(label("Chat", "ChatGPT", "codex") == "ChatGPT (codex-desktop)",
           "match on a hidden app ID was not shown");
    expect(label("codex notes", "ChatGPT", "codex") == "ChatGPT",
           "app ID was shown for a visible match");
}

static void testFilterDeletion() {
    std::string query = "aé中😀";
    for (const auto* expected : {"aé中", "aé", "a", ""}) {
        expect(Winview::eraseLastCodepoint(query), "nonempty query did not change");
        expect(query == expected, "backspace split a UTF-8 codepoint");
    }
    expect(!Winview::eraseLastCodepoint(query), "backspace changed an empty query");
}

static size_t nextCodepointBoundary(const std::string& text, size_t offset) {
    if (offset >= text.size())
        return text.size();
    ++offset;
    while (offset < text.size() && (static_cast<unsigned char>(text[offset]) & 0xC0) == 0x80)
        ++offset;
    return offset;
}

static void expectOptimalElision(cairo_t* cr, const std::string& title, double width) {
    const auto text = Winview::elideTextToWidth(cr, title, width);
    expect(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "elision produced invalid UTF-8");
    expect(Winview::cairoTextWidth(cr, text) <= width || text.empty(),
           "elided title exceeds its width");

    if (title.empty() || Winview::cairoTextWidth(cr, title) <= width) {
        expect(text == title, "fitting title was modified by elision");
        return;
    }

    if (Winview::cairoTextWidth(cr, "...") > width) {
        expect(text.empty(), "tiny width did not produce empty string");
        return;
    }

    expect(text.size() >= 3 && text.ends_with("..."), "elided title missing ellipsis");
    const std::string prefix = text.substr(0, text.size() - 3);
    expect(title.starts_with(prefix), "elided prefix does not match title start");
    if (prefix.size() < title.size()) {
        const size_t nextEnd = nextCodepointBoundary(title, prefix.size());
        expect(Winview::cairoTextWidth(cr, title.substr(0, nextEnd) + "...") > width,
               "elision did not choose the longest fitting prefix");
    }
}

static void testTitleElision() {
    auto* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    auto* cr      = cairo_create(surface);
    cairo_set_font_size(cr, 16);

    expectOptimalElision(cr, "", 0.0);
    expectOptimalElision(cr, "", 100.0);

    const double ellipsisWidth = Winview::cairoTextWidth(cr, "...");
    for (const std::string title : {
             "ASCII window title with spaces and 1234567890",
             "日本語の長いウィンドウタイトル",
             "Résumé 😀 terminal title",
             "aé中😀",
         }) {
        const double fullWidth = Winview::cairoTextWidth(cr, title);
        // Tiny widths, exact ellipsis width, exact full width, and just-under full width.
        for (const double width : {-10.0, 0.0, 0.5, ellipsisWidth - 0.1, ellipsisWidth,
                                   fullWidth - 0.01, fullWidth, fullWidth + 10.0}) {
            expectOptimalElision(cr, title, width);
        }
        for (int width = 1; width < 180; ++width)
            expectOptimalElision(cr, title, width);
    }

    // Long ASCII and multi-byte UTF-8 strings (exercise binary search path).
    std::string longAscii;
    std::string longUtf8;
    for (int i = 0; i < 400; ++i) {
        longAscii += "window-title-segment-";
        longUtf8 += "日本語😀é";
    }
    for (const double width : {0.0, ellipsisWidth, 40.0, 120.0, 500.0, 2000.0, 50000.0}) {
        expectOptimalElision(cr, longAscii, width);
        expectOptimalElision(cr, longUtf8, width);
    }

    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

static void testLayerArguments() {
    expect(HT::targetLayer("2", 0, 3, false) == 2, "absolute layer selection failed");
    expect(HT::targetLayer("+1", 1, 3, false) == 2, "relative forward selection failed");
    expect(HT::targetLayer("-1", 1, 3, false) == 0, "relative backward selection failed");
    expect(HT::targetLayer(" +1 ", 0, 3, false) == 1, "whitespace was not trimmed");
    expect(HT::targetLayer("+1", 2, 3, true) == 0, "forward wrap failed");
    expect(HT::targetLayer("-1", 0, 3, true) == 2, "backward wrap failed");
    expect(HT::targetLayer("+1", 2, 3, false) == 3, "nonwrapping boundary wrapped");
    expect(HT::targetLayer("-4", 0, 3, true) == 2, "multiple-layer wrap failed");
    expect(HT::targetLayer("+2147483647", 2, 3, true) == 0, "relative sum overflowed");
    expect(HT::targetLayer(std::to_string(std::numeric_limits<int>::min()), 0, 3, true) == 1,
           "minimum integer wrap failed");
    for (const auto* invalid :
         {"", " ", "+", "-", "+-1", "++1", "abc", "1junk", "1 2", "2147483648", "-2147483649"})
        expect(!HT::targetLayer(invalid, 0, 3, true), "invalid layer argument accepted");
    expect(!HT::targetLayer("+1", 0, 0, true), "zero layers accepted");
    expect(!HT::targetLayer("+1", 0, -1, true), "negative layers accepted");
}

static void testScrollSelection() {
    using namespace std::chrono_literals;
    Winview::CScrollStepper stepper;
    const auto              t0 = Winview::CScrollStepper::Clock::now();

    expect(stepper.step(15.0, t0) == 1, "single wheel notch did not step forward");
    expect(stepper.step(-15.0, t0 + 10ms) == -1, "single wheel notch did not step backward");
    expect(stepper.step(45.0, t0 + 20ms) == 3, "multi-notch scroll did not emit multiple steps");

    // Fractional touchpad deltas accumulate across events and preserve remainders.
    expect(stepper.step(6.0, t0 + 30ms) == 0, "small scroll stepped prematurely");
    expect(stepper.step(6.0, t0 + 40ms) == 0, "sub-threshold scroll stepped prematurely");
    expect(stepper.step(6.0, t0 + 50ms) == 1, "accumulated scroll did not step");
    // 3.0 remainder carries over; 12.0 more reaches 15.0.
    expect(stepper.step(12.0, t0 + 60ms) == 1, "scroll remainder was not preserved");

    // Reversing direction clears the previous remainder.
    expect(stepper.step(10.0, t0 + 70ms) == 0, "partial forward scroll stepped");
    expect(stepper.step(-10.0, t0 + 80ms) == 0, "partial reverse scroll stepped");
    expect(stepper.step(-5.0, t0 + 90ms) == -1, "reversed scroll did not accumulate cleanly");

    // Inactivity timeout clears stale remainder.
    expect(stepper.step(10.0, t0 + 100ms) == 0, "partial scroll before pause stepped");
    expect(stepper.step(10.0, t0 + 500ms) == 0, "stale scroll remainder survived pause");
    expect(stepper.step(5.0, t0 + 510ms) == 1, "fresh scroll after pause did not step");

    // Non-finite and zero inputs are ignored.
    expect(stepper.step(0.0, t0 + 520ms) == 0, "zero delta stepped");
    expect(stepper.step(std::numeric_limits<double>::quiet_NaN(), t0 + 530ms) == 0,
           "NaN delta stepped");
    expect(stepper.step(std::numeric_limits<double>::infinity(), t0 + 540ms) == 0,
           "infinite delta stepped");

    expect(Winview::wrapIndex(0, 1, 4) == 1, "forward wrap failed");
    expect(Winview::wrapIndex(3, 1, 4) == 0, "end wrap failed");
    expect(Winview::wrapIndex(0, -1, 4) == 3, "backward wrap failed");
    expect(Winview::wrapIndex(-1, 1, 4) == 1, "uninitialized selection wrap failed");
    expect(Winview::wrapIndex(0, 1, 0) == -1, "empty list wrap did not return -1");
}

int main() {
    testFilterMatching();
    testMatchRanges();
    testMatchView();
    testAppLabel();
    testFilterDeletion();
    testTitleElision();
    testScrollSelection();
    expect(Winview::stableGroupOrder({}).empty(), "empty grouping is not empty");
    expect(Winview::stableGroupOrder({"B", "A", "B", "C", "A"}) ==
               std::vector<size_t>{0, 2, 1, 4, 3},
           "grouping changed first-seen group or within-group order");
    testLayerArguments();
    std::cout << "Overview behavior tests passed\n";
}
