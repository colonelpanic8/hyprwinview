# hyprwinview

`hyprwinview` is an experimental Hyprland plugin providing both window and
workspace overviews from one loaded plugin.

The window overview shows open windows regardless of which workspace they are
on. The embedded workspace overview is derived from
[Hyprtasking](https://github.com/raybbian/hyprtasking) and renders live workspace
previews with grid and linear layouts. Keeping both modes in one binary gives
the rendering hooks, input capture, and overview lifecycle a single owner.

- Live previews of windows on active and inactive workspaces
- A grid sized for the number of windows and the monitor's aspect ratio
- Window navigation, filtering by title and class, and moving a selection to the current workspace
- A workspace grid or linear strip with keyboard jumps, gestures, and drag-and-drop

## Demo

[![hyprwinview type-to-filter demo](media/reddit/hyprwinview-real-incremental-filter-spo-select.png)](media/reddit/hyprwinview-real-incremental-filter-spo-select.png)

The demo opens the overview, narrows the window list by typing `spo`, and
selects the Spotify window. `Ctrl+b` can also bring a matching window from
another workspace into the current workspace.

## Build

```sh
nix build
```

The plugin is built at:

```sh
result/lib/libhyprwinview.so
```

For development:

```sh
direnv allow
```

## Install With hyprpm

```sh
hyprpm add https://github.com/colonelpanic8/hyprwinview
hyprpm enable hyprwinview
hyprpm reload
```

On Nix systems, hyprpm will use this repository's flake development shell by
default. Use `hyprpm --no-nix add ...` only when the system environment already
provides Hyprland headers and the build dependencies listed in
`CMakeLists.txt`.

Version 0.3.0 includes both overview modes and supports Hyprland v0.57.0,
v0.57.1, and v0.57.2. The `hyprpm` compatibility pins for Hyprland v0.56.0,
v0.56.1, and v0.56.2 select the 0.2.2 release. See [the changelog](CHANGELOG.md)
for release fixes.

Workspace grid rows, columns, and layers are each limited to 1–32, bounding
allocation to 32,768 slots per monitor.

## Hyprland Lua Config

Load the plugin:

```lua
hl.exec_once("hyprctl plugin load /path/to/libhyprwinview.so")
```

Do not also load `libhyprtasking.so`. The combined plugin retains the existing
`hl.plugin.hyprtasking.*` Lua functions and `plugin.hyprtasking` configuration
namespace for compatibility. Hyprland 0.57 removed plugin string dispatchers,
so the `hyprtasking:*` and `hyprwinview:*` dispatchers only work on Hyprland
0.56 and older.

## Workspace Overview

Load only `libhyprwinview.so`. Keep existing `hl.plugin.hyprtasking` bindings
and settings. You can bind workspace navigation and window search independently.
For example, use `Super+grave` for workspaces and `Super+Tab` for windows.

```lua
hl.bind("SUPER + grave", function() hl.plugin.hyprtasking.toggle("cursor") end)
hl.bind("SUPER + Left", function() hl.plugin.hyprtasking.move("left") end)
hl.bind("SUPER + Right", function() hl.plugin.hyprtasking.move("right") end)
```

By default, left-drag a window to move it and right-click a workspace to enter it.
Use `Escape` to cancel a drag. Opening either overview closes the other immediately.
A key or button held through a switch stays paired with its original press.

The following example enables left-click selection, jump labels, a selection
outline, and wheel navigation between two grid layers. Leave out the settings
you want to keep at their defaults.

```lua
if hl.plugin and hl.plugin.hyprtasking then
    hl.config({
        plugin = {
            hyprtasking = {
                click_drag_enabled = true,
                jump = { enabled = true },
                grid = { layers = 2, scroll_layers = true, selection_outline = true },
            },
        },
    })
end
```

For a horizontal strip, set `layout = "linear"` and `linear = { auto_fit = true }`
inside `hyprtasking`. To use only the window overview, omit workspace bindings and
set `gestures = { enabled = false }`. See the
[workspace commands and settings](src/workspace/README.md) for multi-monitor
controls, gestures, and animation options.

## Window Overview

```lua
hl.bind("SUPER + Tab", function() hl.plugin.hyprwinview.overview("toggle") end)
hl.bind("SUPER + SHIFT + Tab", function() hl.plugin.hyprwinview.overview("toggle other-workspaces") end)
hl.bind("SUPER + Return", function() hl.plugin.hyprwinview.overview("select") end)
hl.bind("SUPER + SHIFT + Return", function() hl.plugin.hyprwinview.overview("bring") end)
hl.bind("SUPER + Escape", function() hl.plugin.hyprwinview.overview("close") end)
```

Plugin options:

```lua
hl.config({
    plugin = {
        hyprwinview = {
            gap_size = 24,
            margin = 48,
            background = "rgba(10101499)",
            background_blur = 0,
            border_col = "rgba(ffffff33)",
            hover_border_col = "rgba(66ccffee)",
            border_size = 3,
            window_order = "natural",
            keys_default_action = "return,enter,space,g,f",
            keys_filter_toggle = "/",
            keys_filter_close = "escape,ctrl+g",
            keys_filter_bring = "ctrl+b",
            keys_filter_bring_replace = "ctrl+shift+b",
            keys_filter_left = "left,ctrl+a,super+a",
            keys_filter_right = "right,ctrl+d,super+d",
            keys_filter_up = "up,ctrl+p,ctrl+w,super+w",
            keys_filter_down = "down,ctrl+n,ctrl+s,super+s",
            show_app_icon = 1,
            app_icon_size = 48,
            app_icon_theme = "",
            app_icon_theme_source = "auto",
            app_icon_overrides = "",
            app_icon_position = "bottom right",
            app_icon_anchor_x = -1.0,
            app_icon_anchor_y = -1.0,
            app_icon_margin_x = 10,
            app_icon_margin_y = 10,
            app_icon_margin_relative_x = 0.0,
            app_icon_margin_relative_y = 0.0,
            app_icon_offset_x = 0,
            app_icon_offset_y = 0,
            app_icon_backplate_col = "rgba(00000066)",
            app_icon_backplate_padding = 6,
            show_window_text = 1,
            window_text_font = "Sans",
            window_text_size = 14,
            window_text_color = "rgba(ffffffff)",
            window_text_backplate_col = "rgba(00000099)",
            window_text_padding = 6,
            filter_animation_ms = 140,
            animation = "workspace_zoom",
            animation_in_ms = 180,
            animation_out_ms = 140,
            animation_scale = 0.94,
            animation_stagger_ms = 16,
            animation_stagger_max_ms = 120,
            animation_workspace_zoom_stage_ratio = 0.45,
            animation_workspace_zoom_gap = 18,
        },
    },
})

hl.plugin.hyprwinview.configure({
    keys = {
        left = { "a", "h", "left" },
        right = { "d", "l", "right" },
        up = { "w", "k", "up" },
        down = { "s", "j", "down" },
        default_action = { "return", "enter", "space", "g", "f" },
        bring = { "b", "shift+return", "shift+space" },
        bring_replace = { "shift + b" },
        close = { "escape", "q" },
        filter_toggle = { "/" },
        filter_close = { "escape", "ctrl+g" },
        filter_bring = { "ctrl+b" },
        filter_bring_replace = { "ctrl+shift+b" },
        filter_left = { "left" },
        filter_right = { "right" },
        filter_up = { "up", "ctrl+p" },
        filter_down = { "down", "ctrl+n" },
    },
})
```

Lua argument tables reject unknown fields, invalid types, and conflicting aliases.
Key overrides reset on a successful configuration reload; a syntax error keeps
the previous overrides. Unspecified key sets use their scalar `keys_*` settings.

Keyboard key sets are Lua arrays when configuring through
`hl.plugin.hyprwinview.configure`. Modifiers can be written with `+`, for
example `shift+return` or `shift + b`. Modifier matching is exact for Shift,
Ctrl, Alt, and Super, so `b` and `shift + b` can trigger different actions. The
scalar `keys_*` plugin options still work as a fallback for hyprlang-style
configuration. `go` and `keys_go` are still accepted as legacy aliases for the
default-action key set.

`keys_filter_toggle` enters and leaves filter input mode while the overview is
open. In filter mode, printable keys update the filter query and only windows
whose title, class, initial title, or initial class contain all query tokens
remain in the grid. The filter navigation key sets default to the arrow keys,
with `Ctrl+p` for up and `Ctrl+n` for down. `Backspace` and `Delete` delete one
character and repeat while held, `Ctrl+u` clears the query, `Escape` or
`Ctrl+g` closes the overview, `Ctrl+b` brings the current match,
`Ctrl+Shift+b` bring-replaces it, and Return selects it. Leaving filter mode
keeps the current narrowed set so normal navigation can continue over the
matches.

`show_window_text` controls the per-window title/class labels. The text is drawn
over each live window preview with a configurable font, size, color, backplate,
and padding. `filter_animation_ms` controls the short transition used when
filter matches narrow or expand the grid.

`background` controls the full-screen overview tint. Use a low alpha like
`rgba(10101466)` to leave the wallpaper visible, `rgba(10101400)` for no tint,
or `rgba(101014ff)` for an opaque backdrop. Set `background_blur = 1` to blur
the wallpaper behind the overview. The older `bg_col` option still works as a
legacy alias when `background` is left at its default value.

`window_order` accepts `natural` or `none` for the default Hyprland window order,
or `application` to keep windows from the same application grouped together
while preserving the first-seen group order and the within-application window
order. Aliases like `compositor`, `app`, `group_by_app`, and `grouped_by_app`
are also accepted.

`app_icon_position` accepts `left`, `right`, `top`, `bottom`, and `center`,
including combinations like `top left` or `bottom right`; single edges like
`top` or `right` center the other axis. Set `app_icon_anchor_x` or
`app_icon_anchor_y` to a value from `0.0` to `1.0` to override the token position
on an axis (`0.0` is left/top, `0.5` is center, `1.0` is right/bottom). Margins
are logical pixels plus optional relative tile fractions; offsets are final
logical-pixel nudges.

When app icons are enabled, the plugin eagerly resolves and decodes icons for
open windows on a background worker. It warms new applications and monitor
scales as they appear, and refreshes theme settings periodically. Ready icons
upload during normal rendering, at most one per render callback. If an icon is
still loading when the overview opens, the window preview appears immediately
and the icon fills in when ready.

App icons are resolved through freedesktop icon themes before falling back to a
plain filesystem search. The worker indexes fallback directories once, sharing
the index across applications and icon sizes. GTK/Qt theme settings are checked
at most once per second; explicit plugin theme changes queue new lookups
immediately. Cached lookup misses are cleared by `hyprctl reload`. Setting `show_app_icon = 0` stops queuing warmup work.

`app_icon_theme_source` accepts `auto`, `gtk`, `qt`,
`none`, or `legacy`; `auto` reads GTK settings and Qt/KDE settings, preferring
Qt first on KDE/LXQt sessions. Set `app_icon_theme` to force a specific icon
theme name, for example `Papirus-Dark`. Set `app_icon_overrides` to a
comma-separated list of `app_id=icon` pairs, where `icon` can be a themed icon
name or an absolute path.

`animation` accepts `fade_scale`, `staggered`, `workspace_zoom`, `fade`, or `none`.
`animation_scale` is the starting tile scale for scale-based modes; it is
clamped between `0.01` and `1.0`. `animation_stagger_ms` and
`animation_stagger_max_ms` control the per-tile delay for `staggered`.
`workspace_zoom` treats windows as living in a fixed workspace grid. Workspace
1 is placed in the first cell, workspace 2 in the second cell, and so on; nine
normal workspaces therefore produce a 3x3 plane. Other workspace counts use a
near-square grid sized from the highest normal workspace id Hyprland currently
knows about. The animation starts with the camera zoomed into the initially
focused workspace's fixed cell, zooms out to reveal the workspace plane, then
moves and resizes windows into the final overview grid.
`animation_workspace_zoom_stage_ratio` controls how much of the duration is
spent reaching the workspace-plane view before moving to the final grid, and
`animation_workspace_zoom_gap` controls the spacing between workspace cells in
that intermediate plane.

On Hyprland 0.54 and older hyprlang configs, the same options live under
`plugin { hyprwinview { ... } }`.

## Audio Badges (Experimental)

Audio badges are built when libsystemd and glaze are available. Without them,
or with `-DHYPRWINVIEW_AUDIO=OFF`, the plugin builds without the feature and
`hyprwinview.configure_audio` is not registered. `-DHYPRWINVIEW_AUDIO=ON` makes
missing dependencies a build error.

Set `show_audio_icon = 1` to badge each window overview tile whose window is
playing sound. `audio_icon_size` (default `32`) and `audio_icon_position`
(`"top left"`, `"top right"`, `"bottom left"`, or `"bottom right"`; default
`"top right"`) place the badge in a corner of the tile, using the
`app_icon_margin_x`/`app_icon_margin_y` margins. `audio_icon_color` (default
`rgba(4ade80ff)`) sets its accent.

A filled disc means the sound was traced to that window. Every 1.2 seconds,
the disc grows from its configured size, sends out a bright ring, and shrinks
back. An outlined badge with one wave pulses more gently when the sound could
only be traced to the application. Animation is on by default. Set
`audio_icon_animate = 0` to keep both badges still at their configured size.

The feature is off by default and runs nothing while off. Changing
`show_audio_icon` at runtime starts or stops it immediately, so a keybind can
toggle it:

```lua
hl.bind("SUPER + SHIFT + A", function()
    local on = hl.get_config("plugin.hyprwinview.show_audio_icon") ~= 0
    hl.config({ plugin = { hyprwinview = { show_audio_icon = on and 0 or 1 } } })
end)
```

The plugin gathers evidence without loading the audio stack into the
compositor:

1. A `pw-dump -m -N` child process reports PipeWire playback streams. A stream
   counts when it is running, not muted, and has a nonzero channel volume.
2. The stream's PID comes from `application.process.id` for PulseAudio clients
   and from the PipeWire client's `pipewire.sec.pid` for native ones.
3. The owner is the X11 window whose id the stream names, else the first process
   in the stream's parent-PID chain that owns windows, else windows whose class
   matches the stream's app id, binary, or application name.
4. When the owner has several windows, the titles of playing MPRIS players
   (from the session bus) pick the window whose title contains them. Only
   players whose PID is in the stream's process chain or owns a candidate window
   count, so `playerctld` is ignored. Titles shorter than 6 characters are
   ignored.

Chrome can keep a PipeWire stream running for several seconds after pausing.
When the matching media player reports a pause or stop and no other matching
player is playing, that stream no longer triggers badges on every window.
Resuming playback restores title matching. A stream that starts or becomes
audible again after the pause is evaluated independently.

Per-application rules are set with `configure_audio`, keyed by window class:

```lua
hl.plugin.hyprwinview.configure_audio({
    default = { disambiguate = { "media_session" }, ambiguous = "app" },
    apps = {
        ["google-chrome"] = { ambiguous = "none" },
        ["blueman-manager"] = { ignore = true },
    },
})
```

`ignore = true` drops the application's streams. `disambiguate` defaults to
`{ "media_session" }`. Set it to `{}` to ignore both media titles and playback
status. When the source window is unknown, `ambiguous = "app"` puts an outlined
badge on each of the application's windows. Use `ambiguous = "none"` to hide
those badges. An app rule overrides the `default` rule field by field.
When windows have several classes, the most common class with a rule decides. Each
call replaces all audio rules. Like key overrides, they reset on a successful
configuration reload that no longer sets them, and a syntax error keeps them.

Known gaps:

- A tab playing in the background of its window may not match any title, so
  by default every window of that browser gets the outlined badge.
- Chrome exports one MPRIS player, so with two tabs playing only one is matched.
- Picture-in-picture windows are not tied to their tab.
- PWAs share the browser's PID, so their windows join the browser's.
- Flatpak apps report PIDs from their own namespace, which do not match.

## Dispatchers

On Hyprland 0.57, pass these commands, without the `hyprwinview:overview`
prefix, to `hl.plugin.hyprwinview.overview`.

```hyprlang
hyprwinview:overview toggle
hyprwinview:overview toggle other-workspaces
hyprwinview:overview toggle filter
hyprwinview:overview toggle default-action=bring
hyprwinview:overview toggle-filter
hyprwinview:overview toggle exclude-current-workspace
hyprwinview:overview select
hyprwinview:overview bring
hyprwinview:overview bring-replace
hyprwinview:overview close
```

`toggle` with no filter keeps the default behavior and includes windows from all
workspaces. Add `other-workspaces`, `exclude-current-workspace`,
`without-current-workspace`, or `no-current-workspace` to omit windows on the
currently active workspace when opening the overview. `open`, `show`, and `on`
are also accepted when you want to open or replace the overview instead of
toggling it closed.

Add `filter`, `search`, `start-filter`, or `start-in-filter-mode` when opening
the overview to begin in filter input mode instead of normal navigation mode.
Use `toggle-filter`, `filter-toggle`, `toggle-search`, or `search-toggle` to
toggle filter input mode on the active overview, or to open directly into filter
input mode if the overview is not already open.

Add `default-action=select`, `default-action=bring`, or
`default-action=bring-replace` when opening the overview to choose what the
default-action key set and tile clicks do for that overview invocation. The
default is `select`.

The Lua function accepts the same string arguments, or a table:

```lua
hl.plugin.hyprwinview.overview({
    action = "toggle",
    include_current_workspace = false,
    filter_mode = true,
    default_action = "bring",
})
```

`select` focuses the selected window. If the selected window is minimized on a
`minimized` or `special:minimized` workspace, or hidden on `special:NSP` or a
`scratch-hidden-*` scratchpad workspace, `select` always restores it to the current
workspace like `bring` before focusing it. It never navigates to those storage
workspaces. `bring-replace` swaps the selected
window with the window that was focused when the overview opened, then focuses
the selected window. If that original focused window no longer exists, it falls
back to normal bring behavior.
