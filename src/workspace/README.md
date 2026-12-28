# Workspace overview

Use [hyprwinview](../../README.md#hyprland-lua-config) for both overview modes.
The workspace functions live under `hl.plugin.hyprtasking` and the window
functions under `hl.plugin.hyprwinview`. Hyprland 0.57 uses Lua for both.

## Commands

| Lua call on `hl.plugin.hyprtasking` | Behavior |
| --- | --- |
| `toggle()` or `toggle("cursor")` | Open on the monitor under the pointer. If already open there, close all workspace views. |
| `toggle("current")` | Toggle only the monitor under the pointer. |
| `toggle("all")` | Close all open views, or open on all monitors when none are open. |
| `is_active()` | Return whether the pointer's monitor is showing the overview, including a close animation. |
| `move(direction)` | Follow `left`, `right`, `up` or `down`. In a grid, `in` and `out` change layers. |
| `movewindow(direction)` | Move the focused window and follow it. |
| `setlayer(layer)` | Keep the current row and column. Use a zero-based index or a signed offset such as `"+1"` or `"-1"`. Omitting the argument advances one layer. |
| `setlayerwindow(layer)` | Change layers with the focused window. |
| `killhovered()` | Close the window under the pointer in the overview, or the focused window when closed. |

Use `is_active()` for conditional bindings. The legacy `if_active` and
`if_not_active` calls cannot forward string dispatchers on Hyprland 0.57.

Grid slots represent numbered workspaces. Monitor bindings get numeric order,
resident workspaces keep available slots, and empty slots get distinct IDs
across outputs. A layout rule without a monitor binding leaves its ID available.
A workspace already on another monitor stays there. The linear strip lists
numbered workspaces in order and adds an empty tile for a new workspace.

## Settings

The tables use paths relative to `plugin.hyprtasking` in `hl.config`.
For example, `grid.animation.enabled` is nested as follows.

```lua
if hl.plugin and hl.plugin.hyprtasking then
    hl.config({
        plugin = {
            hyprtasking = {
                grid = { animation = { enabled = 1, speed = 3.5, bezier = "default" } },
                mouse_closes_all = false,
            },
        },
    })
end
```

### Interaction and appearance

| Setting | Default | Behavior |
| --- | --- | --- |
| `layout` | `"grid"` | Choose `"grid"` or `"linear"`. Changing layouts dismisses the old view. |
| `bg_color` | `0x000000FF` | Background in `0xAARRGGBB`. The grid is opaque. The strip uses alpha only for an explicitly configured color. |
| `gap_size` | `8` | Gap between tiles in logical pixels. |
| `border_size` | `4` | Tile border width. |
| `mouse_closes_all` | `true` | Selecting a tile closes all views. Set to `false` for just the pointer's monitor. |
| `exit_on_hovered` | `false` | Enter the hovered workspace when closing without an explicit target. |
| `warp_on_move_window` | `1` | Cursor warp mode for moving a window. Ordinary navigation follows Hyprland's `cursor.warp_on_change_workspace`. |
| `close_overview_on_reload` | `true` | Close on configuration reload when the layout stays the same. |
| `drag_button` | `0x110` | Start dragging with the left mouse button. |
| `select_button` | `0x111` | Select with the right mouse button. |
| `click_drag_enabled` | `false` | Use left click to select and left drag to move, overriding `drag_button`. |
| `click_drag_threshold` | `6` | Maximum travel in logical pixels for a click. Release on the same tile to select. |

### Keyboard and touchpad

Jump keys follow tile order from left to right, then top to bottom.
Use `1` through `9`, `0`, then `a` through `z` on the active keyboard layout.
Shift can produce a jump character. Ctrl, Alt, and Super remain available for
compositor bindings. Escape cancels a pending click or active drag.

| Setting | Default | Behavior |
| --- | --- | --- |
| `jump.enabled` | `false` | Display jump labels and enable key selection. |
| `jump.show_workspace_names` | `false` | Show workspace names where available. The key order stays the same. |
| `jump.label_size` | `32` | Label font size in logical pixels. |
| `jump.label_color` | `0xFFFFFFFF` | Text color. |
| `jump.label_background` | `0x000000CC` | Badge color. |
| `gestures.enabled` | `true` | Enable workspace swipes. |
| `gestures.move_fingers` | `3` | Fingers to move between grid cells while the overview is closed. |
| `gestures.move_distance` | `300` | Touchpad travel for one cell on either axis. |
| `gestures.open_fingers` | `4` | Fingers to open or close the overview. |
| `gestures.open_distance` | `300` | Touchpad travel for a full open or close. |
| `gestures.open_positive` | `true` | Swipe up to open. Set to `false` to reverse. |

### Grid

The grid consumes wheel events while open. Layer switching requires at least
two layers. Each dimension is limited to 1–32 for a maximum of 32,768 slots
per monitor.

| Setting | Default | Behavior |
| --- | --- | --- |
| `grid.rows` | `3` | Rows per layer. |
| `grid.cols` | `3` | Columns per layer. |
| `grid.layers` | `1` | Number of layers. |
| `grid.scroll_layers` | `false` | Change layers with vertical wheel or touchpad scrolling. |
| `grid.loop_layers` | `true` | Wrap between the first and last layers. |
| `grid.loop` | `false` | Wrap directional navigation at grid edges. |
| `grid.selection_outline` | `false` | Highlight the active tile using workspace gaps, reserved space, and rounding. |
| `grid.selection_color` | `0` | Use the active border color, or supply `0xAARRGGBB`. |
| `grid.gaps_use_aspect_ratio` | `false` | Scale vertical gaps with the monitor's aspect ratio. |
| `grid.animation.enabled` | `-1` | Inherit Hyprland's `workspaces` animation. Use `0` for instant transitions or `1` for custom speed and curve. |
| `grid.animation.speed` | `3.5` | Custom animation duration in units of 100 ms, with a minimum of `0.1`. |
| `grid.animation.bezier` | `"default"` | Name of a Hyprland bezier curve. |

### Linear strip

| Setting | Default | Behavior |
| --- | --- | --- |
| `linear.blur` | `true` | Blur the dimmed desktop behind the strip. |
| `linear.auto_fit` | `false` | Shrink thumbnails to fit the output. When they reach 48 logical pixels high, scroll to see more. |
| `linear.height` | `300` | Requested strip height in logical pixels. |
| `linear.scroll_speed` | `1` | Scroll multiplier. A negative value reverses direction. |
| `linear.top` | `false` | Place the strip at the top instead of the bottom. |

## Implementation and attribution

This module started with [Hyprtasking](https://github.com/raybbian/hyprtasking)
at `e53b9bd` and incorporates the [integrated fork at 8b6e211](https://github.com/colonelpanic8/hyprtasking/commit/8b6e211086e261b66b11565d6ddfc5db3993357d).
See the [BSD-3-Clause notice](../../licenses/HYPRTASKING-BSD-3-CLAUSE.txt).

The plugin owns one set of render hooks and routes keys and buttons through
[the shared input handlers](../overview/input.cpp). Both layouts use the
[same tile renderer](render.cpp). It temporarily supplies stationary animation
variables while queuing a thumbnail, then restores the live workspace and
monitor. Render-pass markers restrict clipping, opacity, rounding and blur
adjustments to the scaled content when Hyprland draws it.

Run `just test-workspace` to exercise the layout calculations, input handlers
and transitions with sanitizers. The handler fixture uses the production
functions with test doubles for compositor services.
