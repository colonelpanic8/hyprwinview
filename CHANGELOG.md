# Changelog

## Unreleased

- Highlight the text matching the current filter in window labels, and keep it visible when a long title is shortened. Customize it with the `filter_highlight` settings.
- Show and filter by application names from desktop entries, such as "Google Chrome", instead of raw application classes. Set `window_text = { app_name = 0 }` for the old labels.
- Keep key presses and scrolling in the window overview away from the application behind it, and use vertical scrolling to step through windows. Hyprland binds, including media keys, now also work while filtering.
- Repeat selection movement while a key is held, using the keyboard's configured repeat rate and delay.
- Group window overview settings into `animations`, `window_text`, `app_icon`, `audio_icon`, and `keys` tables, dropping the legacy flat setting names (`bg_col`, `keys_go`, `show_*`, etc.).
- Change the default window overview animation from `workspace_zoom` to `fade_scale`. Set `animations = { style = "workspace_zoom" }` to keep the old one.
- Fix opaque windows fading through solid black when the window overview opens, closes, or filters.
- Draw window overview borders as frames, so their color no longer shows through translucent windows.
- Expand the README with inline-commented configuration for both window and workspace overviews and a 60 fps demo.
- Integrate Hyprtasking's grid and linear layouts while keeping both Lua APIs and configuration namespaces.
- Keep key and button releases paired across mode switches. Cancel overview drags safely on Escape, reload, monitor removal, or session lock.
- Preserve workspace animations, desktop blur, and monitor ownership when drawing previews. Fix scaling, rotation, and swipe handling.
- Add optional left-click selection, workspace name labels, layer scrolling, selection outlines, custom grid animations, linear auto-fit, and per-monitor closing.
- Improve window label rendering, icon lookup, audio badge updates, and Lua argument handling.

## 0.3.0

- Support Hyprland 0.57: follow its window, workspace, keybind, logging, and render-context APIs. Hyprland 0.56 is supported by the 0.2.2 release.
- Hyprland 0.57 removed plugin string dispatchers. Use the `hl.plugin.hyprwinview.*` and `hl.plugin.hyprtasking.*` Lua functions instead of `hyprctl dispatch`; `hyprtasking.if_active` and `hyprtasking.if_not_active` can no longer forward to another dispatcher.
- The linear workspace overview lists numbered workspaces only, since Hyprland 0.57 named workspaces no longer have numeric IDs.

## 0.2.2

- Skip completed opening-animation calculations while retaining live filter transitions.
- Resolve shared icon, text, and border drawing settings once per frame.
- Tokenize each filter query once per preview rebuild instead of once per window.

## 0.2.1

- Fix plugin unload/reload lifetime, and explicitly remove event listeners and GPU caches at shutdown.
- Keep window previews current as windows open, close, change title, or move between workspaces.
- Fix cross-monitor selection, fullscreen overview visibility, rotated-monitor backgrounds, and monitor-removal cleanup.
- Preserve UTF-8 characters when deleting filter text and shortening window titles.
- Reuse label textures during animations and discard stale textures instead of retaining them indefinitely.
- Preserve global shortcuts in filter mode without leaking unhandled keys to applications, balance key and button releases after closing, and allow reopening during close animations.
- Hit-test the current cursor position when selecting after window metadata changes.
- Validate Lua arguments without jumping across C++ destructors. Reset Lua key overrides on successful reload, preserve them on syntax errors, and retain unspecified scalar key settings.
- Invalidate icon lookup caches on configuration reload and cancel outstanding lookup work during shutdown.
- Refresh workspace grids when workspaces change, prevent rendering another monitor's workspace, and reject malformed layer commands safely.
- Prevent stale close callbacks from closing a reopened overview, and clamp invalid grid and gesture settings in both configuration formats.
- Centralize configuration defaults and version metadata, extract animation/text/input helpers, and expand regression and static-analysis checks.
