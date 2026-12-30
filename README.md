# hyprwinview

Window and workspace overviews for [Hyprland](https://hypr.land), in one plugin.

- **Window overview:** every open window from every workspace in one grid of live
  previews. Move with the keyboard, mouse, or scroll wheel, or type to filter, then jump
  to a window or bring it to your current workspace.
- **Workspace overview:** your workspaces as a live grid or horizontal strip, with jump
  keys, touchpad gestures, layers, and drag-and-drop window management. Derived from
  [Hyprtasking](https://github.com/raybbian/hyprtasking), keeping its Lua API and
  configuration.

![Opening the window overview, filtering it, bringing a window over, then jumping between workspaces](media/demo.webp)

- [Installation](#installation)
- [Quick start](#quick-start)
- [Window overview](#window-overview)
- [Workspace overview](#workspace-overview)
- [Window overview configuration](#window-overview-configuration)
- [Workspace overview configuration](#workspace-overview-configuration)
- [Audio badges (experimental)](#audio-badges-experimental)
- [Development](#development)

## Installation

> [!IMPORTANT]
> The current version supports Hyprland **0.57.0**, **0.57.1**, and **0.57.2**. On
> Hyprland 0.56, `hyprpm` selects the older 0.2.2 release, whose settings differ from
> this page.
>
> Do not load `libhyprtasking.so` alongside this plugin; `hyprwinview` includes the
> workspace overview and replaces it.

### hyprpm

```sh
hyprpm add https://github.com/colonelpanic8/hyprwinview
hyprpm enable hyprwinview
hyprpm reload
```

`hyprpm` uses this repository's Nix flake when Nix is available. Pass `--no-nix` to
build against your system's Hyprland headers and the libraries listed in
`CMakeLists.txt`.

<details>
<summary><b>NixOS / Nix Flakes</b></summary>

Add `hyprwinview` to your flake inputs:

```nix
{
  inputs = {
    hyprland.url = "github:hyprwm/Hyprland/v0.57.2";

    hyprwinview = {
      url = "github:colonelpanic8/hyprwinview";
      inputs.hyprland.follows = "hyprland";
    };
  };
}
```

Then include the package in your Home Manager or NixOS Hyprland plugin list:

```nix
wayland.windowManager.hyprland = {
  plugins = [
    inputs.hyprwinview.packages.${pkgs.system}.hyprwinview
  ];
};
```

Or build it directly with `nix build` and load the `.so` from your Hyprland Lua config:

```lua
hl.exec_once("hyprctl plugin load /path/to/result/lib/libhyprwinview.so")
```

</details>

<details>
<summary><b>Manual build (CMake)</b></summary>

With Hyprland headers matching your running compositor commit installed:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target hyprwinview
```

Then load the built library with an absolute path:

```sh
hyprctl plugin load "$(realpath build/libhyprwinview.so)"
```

</details>

## Quick start

```lua
-- Window overview: every window across all workspaces
hl.bind("SUPER + Tab", function() hl.plugin.hyprwinview.overview("toggle") end)

-- Window overview: start directly in type-to-filter mode
hl.bind("SUPER + slash", function() hl.plugin.hyprwinview.overview("toggle filter") end)

-- Window overview: pick a window from another workspace and bring it here
hl.bind("SUPER + B", function()
    hl.plugin.hyprwinview.overview("toggle other-workspaces default-action=bring")
end)

-- Workspace overview: open on the cursor's monitor, or close if already open
hl.bind("SUPER + grave", function() hl.plugin.hyprtasking.toggle("cursor") end)
hl.bind("SUPER + Left", function() hl.plugin.hyprtasking.move("left") end)
hl.bind("SUPER + Right", function() hl.plugin.hyprtasking.move("right") end)
```

Opening one overview automatically closes the other.

## Window overview

### Actions

| Action | What happens |
| --- | --- |
| **Select** | Go to the window: switch to its workspace and focus it. |
| **Bring** | Bring the window to you: move it to your current workspace and focus it. |
| **Bring-replace** | Swap the window with the one that was focused when the overview opened. |

Selecting a minimized or hidden scratchpad window always brings it to your current
workspace instead of switching into the special workspace.

### Controls

| Input | Action |
| --- | --- |
| `h` `j` `k` `l`, `w` `a` `s` `d`, arrow keys | Move the selection. Hold to repeat. |
| Scroll wheel / touchpad vertical scroll | Step selection to the next or previous window (wraps around). |
| Hover + click | Select the window under the pointer with the default action. |
| `Return`, `Space`, `g`, `f` | Run the default action (`select`, unless opened with another). |
| `b`, `Shift+Return`, `Shift+Space` | Bring the selected window to this workspace. |
| `Shift+b` | Bring-replace with the initially focused window. |
| `/` | Enter or leave filter mode. |
| `Escape`, `q` | Close without changing focus. |

Key repeat follows Hyprland's `input.repeat_rate` and `input.repeat_delay`. While the
overview is open, your normal Hyprland binds (including media keys) keep working, while
unhandled key presses and scrolling are kept from reaching the applications underneath.

### Filter mode

When many windows are open, press `/` (or bind `toggle filter`) and type any words from a
window's title, application name, or application class. Every word must match, in any order.
Press `/` again to leave filter mode while keeping the narrowed list.

Matching text is highlighted in the window labels, and long titles are shortened around the
match instead of at the end when it would be cut off; style or disable it with
[`filter_highlight`](#window-overview-configuration). When a word matches only the application
class, the label shows the class in parentheses after the application name.

| Key | Action |
| --- | --- |
| `Return` | Run the default action on the selected match. |
| `Ctrl+b` | Bring the selected match. |
| `Ctrl+Shift+b` | Bring-replace the selected match. |
| Arrows, `Ctrl+p` / `Ctrl+n`, `Ctrl` or `Super` + `w` `a` `s` `d` | Move the selection. Hold to repeat. |
| `Backspace`, `Delete` | Delete a character. Hold to repeat. |
| `Ctrl+u` | Clear the filter query. |
| `Escape`, `Ctrl+g` | Close the overview. |

### Commands

Pass a string or table to `hl.plugin.hyprwinview.overview(...)`:

| Command | Behavior |
| --- | --- |
| `toggle` | Open, or close if already open. (Default when called with no arguments.) |
| `open` | Open, replacing an overview that is already open. |
| `close` | Close without selecting. |
| `select`, `bring`, `bring-replace` | Act on the currently selected window. |
| `toggle-filter` | Toggle filter mode, opening the overview first if needed. |

`toggle` and `open` accept extra options after the command:

| Option | Behavior |
| --- | --- |
| `other-workspaces` | Hide windows that are already on the current workspace. |
| `filter` | Start directly in filter mode. |
| `default-action=select`, `bring`, or `bring-replace` | Choose what `Return` and clicks do for this invocation. |

The same call also accepts a Lua table:

```lua
hl.plugin.hyprwinview.overview({
    action = "toggle",
    include_current_workspace = false, -- or exclude_current_workspace = true
    filter_mode = true,                -- or start_in_filter_mode = true
    default_action = "bring",
})
```

## Workspace overview

The workspace overview provides both a 2D **grid** layout (with optional multi-layer
stacking) and a horizontal **linear** strip layout, supporting multiple monitors,
fractional scaling, touchpad swipes, keyboard jump labels, and drag-and-drop window
movement between workspaces.

### Interaction

- **Enter a workspace:** right-click a workspace tile (or left-click when
  `click_drag_enabled = true`), press a jump label key (`1`–`9`, `0`, then `a`–`z`) when
  `jump.enabled = true`, or navigate with `hl.plugin.hyprtasking.move(...)`.
- **Drag and drop windows:** left-drag any window tile onto another workspace (or onto
  the desktop outside a linear strip). Press `Escape` to cancel an in-progress drag.
- **Scroll:** in `linear` mode, scrolling pans the strip. In `grid` mode with
  `grid.layers > 1` and `grid.scroll_layers = true`, vertical scrolling switches layers.
  Scroll events never leak to windows underneath the grid.
- **Touchpad gestures:** swipe with `gestures.open_fingers` (default 4) to open or close
  the overview, or with `gestures.move_fingers` (default 3) to move between grid cells
  while the overview is closed.
- **Jump labels:** jump keys follow tile order left-to-right, top-to-bottom (`1`–`9`,
  `0`, `a`–`z` on the active keyboard layout). `Shift` is allowed for layouts that need
  it to type digits; `Ctrl`, `Alt`, and `Super` stay free for compositor binds.

Grid slots map to numbered workspaces: monitor-bound workspaces keep numeric order,
existing workspaces stay in available slots, and empty slots get distinct IDs across
monitors. The linear strip lists numbered workspaces in order and appends an empty tile
for creating a new workspace.

### Commands

All workspace overview functions live under `hl.plugin.hyprtasking`:

| Lua call | Behavior |
| --- | --- |
| `toggle()` or `toggle("cursor")` | Open on the monitor under the pointer, or close all open workspace overviews. |
| `toggle("current")` | Toggle only the monitor under the pointer. |
| `toggle("all")` | Close all open views, or open on every monitor when none are open. |
| `is_active()` | Return `true` if the pointer's monitor is showing the workspace overview (including while closing). |
| `move(direction)` | Move focus `left`, `right`, `up`, or `down` (and `in` / `out` to change grid layers). |
| `movewindow(direction)` | Move the focused window in that direction and follow it. |
| `setlayer(layer)` | Switch grid layers while keeping the current row and column. Accepts a 0-based index, `"+1"` / `"-1"`, or no argument to advance by one. |
| `setlayerwindow(layer)` | Move the focused window to another grid layer and follow it. |
| `killhovered()` | Close the window under the pointer in the overview, or the focused window when closed. |

Use `is_active()` for conditional bindings (Hyprland 0.57 removed legacy string
dispatcher forwarding, so `if_active` / `if_not_active` are replaced by Lua checks):

```lua
hl.bind("Escape", function()
    if hl.plugin.hyprtasking.is_active() then
        hl.plugin.hyprtasking.toggle("all")
    end
end)
```

## Window overview configuration

> [!TIP]
> Wrap plugin configuration in an `if hl.plugin and hl.plugin.hyprwinview then ... end`
> guard to avoid config errors if the plugin is not loaded.

Every setting is optional. The block below lists every `plugin.hyprwinview` option with
its default value so you can copy it into your config and tweak what you need:

```lua
if hl.plugin and hl.plugin.hyprwinview then
    hl.config({
        plugin = {
            hyprwinview = {
                -- space between window tiles, in logical pixels
                gap_size = 24,

                -- outer margin around the grid, in logical pixels
                margin = 48,

                -- tint drawn over the desktop (rgba hex; alpha 00 is clear, ff is opaque)
                background = "rgba(10101499)",

                -- blur the desktop behind the overview (0 = off, 1 = on)
                background_blur = 0,

                -- tile border width, in logical pixels
                border_size = 3,

                -- border color for unselected tiles
                border_col = "rgba(ffffff33)",

                -- border color for the currently selected / hovered tile
                hover_border_col = "rgba(66ccffee)",

                -- how tiles are ordered in the grid:
                --   "natural"     - preserve Hyprland window order
                --   "application" - group windows of the same application together
                window_order = "natural",

                animations = {
                    -- opening / closing animation style:
                    --   "fade_scale"     - fade tiles in while scaling gently into place
                    --   "fade"           - simple opacity fade
                    --   "staggered"      - fade and scale tiles in one after another
                    --   "workspace_zoom" - zoom out from all workspaces, then fly tiles into the grid
                    --   "none"           - instant open and close
                    style = "fade_scale",

                    -- opening animation duration, in milliseconds
                    in_ms = 280,

                    -- closing animation duration, in milliseconds
                    out_ms = 220,

                    -- duration for tiles rearranging while typing a filter, in milliseconds
                    filter_ms = 140,

                    -- speed multiplier applied to opening and closing animations
                    speed = 1.0,

                    -- starting tile scale for "fade_scale" and "staggered"
                    scale = 0.94,

                    -- delay between consecutive tiles for "staggered", in milliseconds
                    stagger_ms = 16,

                    -- maximum total stagger delay for "staggered", in milliseconds
                    stagger_max_ms = 120,

                    -- fraction of "workspace_zoom" spent zooming out before flying into the grid
                    workspace_zoom_stage_ratio = 0.45,

                    -- gap between workspace panels during "workspace_zoom", in logical pixels
                    workspace_zoom_gap = 18,
                },

                window_text = {
                    -- show window title and application labels on each tile (0 = off, 1 = on)
                    enabled = 1,

                    -- show and filter by the application's desktop entry name, such as "Google Chrome"
                    -- (0 = always show the raw application class); apps without one show their class
                    app_name = 1,

                    -- label font family
                    font = "Sans",

                    -- label font size
                    size = 14,

                    -- label text color
                    color = "rgba(ffffffff)",

                    -- background color behind the label text
                    backplate_col = "rgba(00000099)",

                    -- padding around the label text, in logical pixels
                    padding = 6,
                },

                filter_highlight = {
                    -- highlight matching text in window labels while a filter is active (0 = off, 1 = on)
                    enabled = 1,

                    -- matching text color; fully transparent keeps the label text color
                    color = "rgba(ffd166ff)",

                    -- color behind matching text; fully transparent draws none
                    background_col = "rgba(ffd16640)",

                    -- underline matching text (0 = off, 1 = on)
                    underline = 0,
                },

                app_icon = {
                    -- show application icon badges on each tile (0 = off, 1 = on)
                    -- icons load asynchronously, so new ones may appear shortly after their tile
                    enabled = 0,

                    -- icon size, in logical pixels
                    size = 48,

                    -- force a specific icon theme name (e.g. "Papirus-Dark"), or "" for auto
                    theme = "",

                    -- where to look up the active icon theme:
                    --   "auto", "gtk", "qt", "none", or "legacy"
                    theme_source = "auto",

                    -- comma-separated app_id=icon overrides (theme icon name or absolute path)
                    overrides = "",

                    -- corner or edge placement:
                    --   "left", "right", "top", "bottom", "center", or pairs like "top left"
                    position = "bottom right",

                    -- exact normalized anchor overrides from 0.0 to 1.0 (-1.0 uses `position`)
                    anchor_x = -1.0,
                    anchor_y = -1.0,

                    -- distance from the tile edge, in logical pixels
                    margin_x = 10,
                    margin_y = 10,

                    -- extra margin as a fraction of the tile's width / height
                    margin_relative_x = 0.0,
                    margin_relative_y = 0.0,

                    -- final pixel offset applied after anchor and margins
                    offset_x = 0,
                    offset_y = 0,

                    -- background color behind the icon
                    backplate_col = "rgba(00000066)",

                    -- padding around the icon inside its backplate, in logical pixels
                    backplate_padding = 6,
                },

                audio_icon = {
                    -- show experimental audio-playing badges (0 = off, 1 = on)
                    -- nothing runs in the background while disabled
                    enabled = 0,

                    -- badge size, in logical pixels
                    size = 32,

                    -- corner placement (uses app_icon margins)
                    position = "top right",

                    -- accent color for the badge
                    color = "rgba(4ade80ff)",

                    -- pulse the badge when matched to a specific window (0 = static, 1 = pulsing)
                    animate = 1,
                },

                -- each key set is a comma-separated list of keys/chords (combine modifiers with `+`)
                -- setting a key set replaces its defaults
                keys = {
                    left = "a,h,left",
                    right = "d,l,right",
                    up = "w,k,up",
                    down = "s,j,down",
                    default_action = "return,enter,space,g,f",
                    bring = "b,shift+return,shift+space",
                    bring_replace = "shift+b",
                    close = "escape,q",
                    filter_toggle = "/",
                    filter_close = "escape,ctrl+g",
                    filter_bring = "ctrl+b",
                    filter_bring_replace = "ctrl+shift+b",
                    filter_left = "left,ctrl+a,super+a",
                    filter_right = "right,ctrl+d,super+d",
                    filter_up = "up,ctrl+p,ctrl+w,super+w",
                    filter_down = "down,ctrl+n,ctrl+s,super+s",
                },
            },
        },
    })
end
```

If you prefer Lua arrays for key bindings instead of comma-separated strings, call
`hl.plugin.hyprwinview.configure(...)`. Values set there take priority over `hl.config`
and reset automatically on a clean config reload that no longer calls `configure`:

```lua
hl.plugin.hyprwinview.configure({
    keys = {
        left = { "h", "left" },
        bring = { "b", "shift+return" },
        close = { "escape", "q" },
    },
})
```

## Workspace overview configuration

> [!TIP]
> Wrap workspace overview settings in `if hl.plugin and hl.plugin.hyprtasking then ... end`.

Every setting is optional. The block below lists every `plugin.hyprtasking` option with
its default value:

```lua
if hl.plugin and hl.plugin.hyprtasking then
    hl.config({
        plugin = {
            hyprtasking = {
                -- workspace overview layout:
                --   "grid"   - 2D grid of workspaces (with optional layers)
                --   "linear" - horizontal scrollable strip of workspaces
                layout = "grid",

                -- background color in 0xAARRGGBB
                -- the grid layout is always opaque; the linear strip honors alpha when explicitly set
                bg_color = 0x000000FF,

                -- gap between workspace tiles, in logical pixels
                gap_size = 8,

                -- border width around each workspace tile, in logical pixels
                border_size = 4,

                -- selecting a tile closes overviews on all monitors (false = only the cursor's monitor)
                mouse_closes_all = true,

                -- when closing without picking a target, switch to the workspace under the pointer
                exit_on_hovered = false,

                -- cursor warp behavior when moving a window (ordinary navigation follows Hyprland's cursor.warp_on_change_workspace)
                warp_on_move_window = 1,

                -- close the overview automatically on config reload when the layout stays the same
                close_overview_on_reload = true,

                -- linux input event code for dragging windows (0x110 = BTN_LEFT)
                drag_button = 0x110,

                -- linux input event code for selecting a workspace (0x111 = BTN_RIGHT)
                select_button = 0x111,

                -- use left-click to select a workspace and left-drag to move a window (overrides drag_button)
                click_drag_enabled = false,

                -- maximum pointer movement in logical pixels to count as a click when click_drag_enabled is true
                click_drag_threshold = 6,

                jump = {
                    -- show keyboard jump labels (1-9, 0, a-z) on workspace tiles and enable jump-key selection
                    enabled = false,

                    -- show workspace names (e.g. "A1") on badges instead of key characters; key order stays unchanged
                    show_workspace_names = false,

                    -- label font size, in logical pixels
                    label_size = 32,

                    -- label text color in 0xAARRGGBB
                    label_color = 0xFFFFFFFF,

                    -- label badge background color in 0xAARRGGBB
                    label_background = 0x000000CC,
                },

                gestures = {
                    -- enable touchpad swipe gestures
                    enabled = true,

                    -- number of fingers to swipe between grid cells while the overview is closed
                    move_fingers = 3,

                    -- touchpad swipe distance for one grid cell on either axis
                    move_distance = 300.0,

                    -- number of fingers to swipe open or close the overview
                    open_fingers = 4,

                    -- touchpad swipe distance to open or close the overview
                    open_distance = 300.0,

                    -- swipe direction to open (true = swipe up, false = swipe down)
                    open_positive = true,
                },

                grid = {
                    -- grid dimensions per layer (1-32 each; up to 32,768 total slots per monitor)
                    rows = 3,
                    cols = 3,

                    -- number of stacked workspace layers (1-32)
                    layers = 1,

                    -- vertical mouse wheel / touchpad scrolling switches between grid layers (when layers > 1)
                    scroll_layers = false,

                    -- wrap around between the first and last layer
                    loop_layers = true,

                    -- wrap directional keyboard navigation at grid edges
                    loop = false,

                    -- draw a highlight outline around the active workspace tile
                    selection_outline = false,

                    -- outline color in 0xAARRGGBB (0 inherits Hyprland's active border color)
                    selection_color = 0,

                    -- scale vertical gaps with the monitor's aspect ratio
                    gaps_use_aspect_ratio = false,

                    animation = {
                        -- custom grid animation override:
                        --   -1 - inherit Hyprland's `workspaces` animation
                        --    0 - instant transitions
                        --    1 - use custom `speed` and `bezier` below
                        enabled = -1,

                        -- custom animation duration in units of 100 ms (minimum 0.1)
                        speed = 3.5,

                        -- name of a Hyprland bezier curve
                        bezier = "default",
                    },
                },

                linear = {
                    -- blur the dimmed desktop behind the strip
                    blur = true,

                    -- shrink thumbnails to fit the monitor width (scrolls again once they reach 48 px tall)
                    auto_fit = false,

                    -- strip height, in logical pixels
                    height = 300,

                    -- scroll speed multiplier (negative values reverse scroll direction)
                    scroll_speed = 1.0,

                    -- place the strip at the top edge instead of the bottom
                    top = false,
                },
            },
        },
    })
end
```

## Audio badges (experimental)

Set `audio_icon.enabled = 1` to mark windows that are actively playing sound. A filled,
pulsing disc means playback was traced to that specific window; an outlined badge means
it could only be traced to the application.

The setting takes effect immediately, so you can toggle it from a keybind:

```lua
hl.bind("SUPER + SHIFT + A", function()
    local on = hl.get_config("plugin.hyprwinview.audio_icon.enabled") ~= 0
    hl.config({ plugin = { hyprwinview = { audio_icon = { enabled = on and 0 or 1 } } } })
end)
```

Audio badges are built automatically when `libsystemd` and `glaze` are available. Pass
`-DHYPRWINVIEW_AUDIO=OFF` to CMake to exclude them, or `-DHYPRWINVIEW_AUDIO=ON` to
require them.

### How sound is matched to a window

The plugin gathers playback metadata without loading the audio stack into the compositor:

1. A `pw-dump -m -N` child process watches PipeWire playback streams (running, unmuted,
   nonzero volume).
2. Stream PIDs come from `application.process.id` (PulseAudio clients) or
   `pipewire.sec.pid` (native PipeWire clients).
3. Ownership is resolved by X11 window ID if present, then the stream's parent-PID chain,
   then matching window classes against the stream's app ID, binary, or name.
4. When one application owns multiple windows, playing MPRIS media sessions on the
   session bus disambiguate by matching titles (filtered by PID chain so `playerctld` is
   ignored; titles under 6 characters are skipped). Pausing a matching player suppresses
   stale streams (such as Chrome keeping a PipeWire stream open briefly after pause).

Per-application rules can be configured with `configure_audio`, keyed by window class:

```lua
hl.plugin.hyprwinview.configure_audio({
    default = { disambiguate = { "media_session" }, ambiguous = "app" },
    apps = {
        ["google-chrome"] = { ambiguous = "none" },
        ["blueman-manager"] = { ignore = true },
    },
})
```

- `ignore = true` drops all streams for that application.
- `disambiguate` defaults to `{ "media_session" }`; set `{}` to disable MPRIS title and
  playback-status matching.
- `ambiguous = "app"` puts an outlined badge on every window of the app when the exact
  window is unknown; `ambiguous = "none"` hides ambiguous badges.
- Each `configure_audio` call replaces previous rules, resets on a clean config reload
  that omits it, and is preserved if a reload fails with a syntax error.

Known gaps: background browser tabs may not match a visible window title, Chrome exposes
one MPRIS player even with multiple playing tabs, picture-in-picture windows are not tied
to their tab, PWAs share the browser PID, and Flatpak apps report namespaced PIDs.

## Development

`direnv allow` or `nix develop` provides the toolchain. `just check` runs everything CI
does, and `just --list` shows the individual checks (`format-check`, `lint`, `build`,
`test-icons`, `test-overview`, `test-workspace`).

See [src/workspace/README.md](src/workspace/README.md) for workspace-module architecture
notes and Hyprtasking attribution.

## License

[BSD-3-Clause](LICENSE). The workspace overview includes code from Hyprtasking under
[its own BSD-3-Clause notice](licenses/HYPRTASKING-BSD-3-CLAUSE.txt).
