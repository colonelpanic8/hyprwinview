# hyprwinview

Window and workspace overviews for [Hyprland](https://hypr.land), in one plugin.

- **Window overview:** every open window from every workspace in one grid of live
  previews. Move with the keyboard or mouse, or type to filter, then go to a window
  or bring it to you.
- **Workspace overview:** your workspaces as a live grid or strip, with jump keys,
  gestures and drag-and-drop. It is derived from
  [Hyprtasking](https://github.com/raybbian/hyprtasking) and keeps its Lua functions
  and settings.

![Opening the window overview, filtering it, bringing a window over, then jumping between workspaces](media/demo.webp)

## Install

The current version supports Hyprland 0.57.0, 0.57.1 and 0.57.2. On 0.56, `hyprpm`
selects the older 0.2.2 release, whose settings differ from this page.

```sh
hyprpm add https://github.com/colonelpanic8/hyprwinview
hyprpm enable hyprwinview
hyprpm reload
```

`hyprpm` uses this repository's Nix flake when Nix is available. Pass `--no-nix` to
build with your system's Hyprland headers and the libraries listed in
`CMakeLists.txt`.

To build it yourself, run `nix build` and load the result:

```lua
hl.exec_once("hyprctl plugin load /path/to/result/lib/libhyprwinview.so")
```

Do not load `libhyprtasking.so` as well; this plugin replaces it.

## Quick start

```lua
-- All windows
hl.bind("SUPER + Tab", function() hl.plugin.hyprwinview.overview("toggle") end)
-- All windows, starting in the filter
hl.bind("SUPER + slash", function() hl.plugin.hyprwinview.overview("toggle filter") end)
-- Pick a window from another workspace and bring it here
hl.bind("SUPER + B", function()
    hl.plugin.hyprwinview.overview("toggle other-workspaces default-action=bring")
end)
-- All workspaces
hl.bind("SUPER + grave", function() hl.plugin.hyprtasking.toggle("cursor") end)
```

Opening one overview closes the other.

## Window overview

### What you can do with a window

| Action | What happens |
| --- | --- |
| **Select** | Go to the window: switch to its workspace and focus it. |
| **Bring** | The window comes to you: move it to your current workspace and focus it. |
| **Bring-replace** | Swap the window with the one you had focused when the overview opened. |

Selecting a minimized or hidden scratchpad window always brings it, because its
workspace is not somewhere you want to end up.

### Keys

| Key | Action |
| --- | --- |
| `h` `j` `k` `l`, `w` `a` `s` `d`, arrows | Move the selection. Hold to repeat. |
| `Return`, `Space`, `g`, `f`, or click | Default action (select, unless you opened with another) |
| `b`, `Shift+Return`, `Shift+Space` | Bring |
| `Shift+b` | Bring-replace |
| `/` | Start or stop typing a filter |
| `Escape`, `q` | Close |

Repeat follows your `input.repeat_rate` and `input.repeat_delay`. While the overview is
open your Hyprland binds keep working, but no other key press or scrolling reaches the
applications behind it.

### Filter

With many windows open, press `/` and type part of a title or application name. Every
word has to match, in any order. Press `/` again to keep the matches and return to the
normal keys.

| Key | Action |
| --- | --- |
| `Return` | Default action on the selected match |
| `Ctrl+b` | Bring |
| `Ctrl+Shift+b` | Bring-replace |
| Arrows, `Ctrl+p` / `Ctrl+n`, `Ctrl` or `Super` + `w` `a` `s` `d` | Move the selection |
| `Backspace`, `Delete` | Delete a character. Hold to repeat. |
| `Ctrl+u` | Clear the filter |
| `Escape`, `Ctrl+g` | Close |

### Commands

Pass these to `hl.plugin.hyprwinview.overview(...)`:

| Command | Behavior |
| --- | --- |
| `toggle` | Open, or close if open |
| `open` | Open, replacing an overview that is already open |
| `close` | Close without selecting |
| `select`, `bring`, `bring-replace` | Act on the window under the pointer or selection |
| `toggle-filter` | Start or stop filtering, opening the overview if needed |

`toggle` and `open` accept options after the command:

| Option | Behavior |
| --- | --- |
| `other-workspaces` | Leave out windows on the current workspace |
| `filter` | Start in the filter |
| `default-action=select`, `bring` or `bring-replace` | Choose what `Return` and clicks do this time |

The same call also takes a table:

```lua
hl.plugin.hyprwinview.overview({
    action = "toggle",
    include_current_workspace = false,
    filter_mode = true,
    default_action = "bring",
})
```

## Workspace overview

```lua
hl.bind("SUPER + grave", function() hl.plugin.hyprtasking.toggle("cursor") end)
hl.bind("SUPER + Left", function() hl.plugin.hyprtasking.move("left") end)
hl.bind("SUPER + Right", function() hl.plugin.hyprtasking.move("right") end)

if hl.plugin and hl.plugin.hyprtasking then
    hl.config({
        plugin = {
            hyprtasking = {
                click_drag_enabled = true,
                jump = { enabled = true },
                grid = { rows = 3, cols = 3, selection_outline = true },
            },
        },
    })
end
```

By default, left-drag moves a window and right-click enters a workspace. With
`click_drag_enabled`, left-click enters a workspace as well. For a horizontal strip,
set `layout = "linear"`.

See the [workspace overview reference](src/workspace/README.md) for every command and
setting, including layers, gestures and multiple monitors.

## Window overview settings

Every setting is optional. This example shows the defaults:

```lua
if hl.plugin and hl.plugin.hyprwinview then
    hl.config({
        plugin = {
            hyprwinview = {
                gap_size = 24,
                margin = 48,
                background = "rgba(10101499)",
                background_blur = 0,
                border_size = 3,
                border_col = "rgba(ffffff33)",
                hover_border_col = "rgba(66ccffee)",
                window_order = "natural",

                animations = { style = "fade_scale", in_ms = 280, out_ms = 220, filter_ms = 140 },
                window_text = { enabled = 1, font = "Sans", size = 14 },
                app_icon = { enabled = 0, size = 48, position = "bottom right" },
                audio_icon = { enabled = 0, size = 32, position = "top right" },
            },
        },
    })
end
```

### Appearance

| Setting | Default | Behavior |
| --- | --- | --- |
| `gap_size`, `margin` | `24`, `48` | Space between tiles, and around the grid |
| `background` | `rgba(10101499)` | Tint over the desktop. Alpha `00` is clear and `ff` is opaque. |
| `background_blur` | `0` | Set to `1` to blur the desktop behind the overview |
| `border_size` | `3` | Tile border width |
| `border_col`, `hover_border_col` | `rgba(ffffff33)`, `rgba(66ccffee)` | Border of a normal and of the selected tile |
| `window_order` | `natural` | `application` keeps windows of the same application together |

### `animations`

| Setting | Default | Behavior |
| --- | --- | --- |
| `style` | `fade_scale` | `fade_scale`, `fade`, `staggered`, `workspace_zoom` or `none` |
| `in_ms`, `out_ms` | `280`, `220` | Opening and closing time |
| `filter_ms` | `140` | Time to rearrange tiles while filtering |
| `speed` | `1.0` | Speed multiplier for opening and closing |
| `scale` | `0.94` | Starting tile size for `fade_scale` and `staggered` |
| `stagger_ms`, `stagger_max_ms` | `16`, `120` | Delay between tiles, and its limit, for `staggered` |
| `workspace_zoom_stage_ratio` | `0.45` | Share of `workspace_zoom` spent zooming out |
| `workspace_zoom_gap` | `18` | Gap between workspaces during `workspace_zoom` |

`workspace_zoom` zooms out from the current workspace to a map of all workspaces, then
moves each window into the grid. It shows where windows come from, but gets busy when
many are open.

### `window_text`

| Setting | Default | Behavior |
| --- | --- | --- |
| `enabled` | `1` | Show the title and application on each tile |
| `font`, `size` | `Sans`, `14` | Label font |
| `color`, `backplate_col` | `rgba(ffffffff)`, `rgba(00000099)` | Text and background color |
| `padding` | `6` | Space around the text |

### `app_icon`

| Setting | Default | Behavior |
| --- | --- | --- |
| `enabled` | `0` | Show application icons |
| `size` | `48` | Icon size |
| `position` | `bottom right` | `left`, `right`, `top`, `bottom`, `center`, or a pair such as `top left` |
| `theme` | empty | Force an icon theme, such as `Papirus-Dark` |
| `theme_source` | `auto` | Where to find the theme: `auto`, `gtk`, `qt`, `none` or `legacy` |
| `overrides` | empty | Comma-separated `app_id=icon` pairs. An icon is a theme icon name or an absolute path. |
| `backplate_col`, `backplate_padding` | `rgba(00000066)`, `6` | Background behind the icon |
| `margin_x`, `margin_y` | `10`, `10` | Distance from the tile edge |
| `margin_relative_x`, `margin_relative_y` | `0.0`, `0.0` | Extra margin as a fraction of the tile |
| `anchor_x`, `anchor_y` | `-1.0`, `-1.0` | Exact position from `0.0` (left or top) to `1.0`, replacing `position` on that axis |
| `offset_x`, `offset_y` | `0`, `0` | Final adjustment in pixels |

Icons load in the background, so a new one can appear shortly after its tile.

### `keys`

Each key set is a comma-separated list. Combine modifiers with `+`. Setting a key set
replaces its defaults.

```lua
keys = {
    left = "h,left",
    bring = "b,shift+return",
    close = "escape,q",
}
```

The names are `left`, `right`, `up`, `down`, `default_action`, `bring`, `bring_replace`,
`close`, `filter_toggle`, `filter_close`, `filter_bring`, `filter_bring_replace`,
`filter_left`, `filter_right`, `filter_up` and `filter_down`.

To use Lua arrays instead, call `configure`. It takes priority over `hl.config`:

```lua
hl.plugin.hyprwinview.configure({ keys = { left = { "h", "left" }, close = { "escape", "q" } } })
```

### Older setting names

Settings used to be flat. The old names still work, and the nested name wins if you set
both.

| Old | New |
| --- | --- |
| `show_app_icon`, `app_icon_*` | `app_icon.enabled`, `app_icon.*` |
| `show_audio_icon`, `audio_icon_*` | `audio_icon.enabled`, `audio_icon.*` |
| `show_window_text`, `window_text_*` | `window_text.enabled`, `window_text.*` |
| `animation`, `animation_*` | `animations.style`, `animations.*` |
| `filter_animation_ms` | `animations.filter_ms` |
| `keys_*` | `keys.*` |

## Audio badges (experimental)

Set `audio_icon.enabled = 1` to mark windows that are playing sound. A filled, pulsing
disc means the sound was traced to that window. An outlined badge means it could only be
traced to the application.

| Setting | Default | Behavior |
| --- | --- | --- |
| `enabled` | `0` | Show the badges. Nothing runs while this is off. |
| `size` | `32` | Badge size |
| `position` | `top right` | Corner of the tile. Uses the `app_icon` margins. |
| `color` | `rgba(4ade80ff)` | Accent color |
| `animate` | `1` | Set to `0` to keep the badges still |

The setting applies immediately, so a bind can toggle it:

```lua
hl.bind("SUPER + SHIFT + A", function()
    local on = hl.get_config("plugin.hyprwinview.audio_icon.enabled") ~= 0
    hl.config({ plugin = { hyprwinview = { audio_icon = { enabled = on and 0 or 1 } } } })
end)
```

Badges are built when libsystemd and glaze are available. Configure CMake with
`-DHYPRWINVIEW_AUDIO=OFF` to leave them out, or `ON` to require them.

### How sound is matched to a window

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

## Development

`direnv allow` or `nix develop` provides the toolchain. `just check` runs everything CI
does, and `just --list` shows the individual checks.

## License

[BSD-3-Clause](LICENSE). The workspace overview includes code from Hyprtasking under
[its own BSD-3-Clause notice](licenses/HYPRTASKING-BSD-3-CLAUSE.txt).
