# Workspace overview architecture and attribution

For installation, commands, gestures, jump keys, and full `plugin.hyprtasking`
configuration, see the [main README](../../README.md#workspace-overview).

## Attribution

This module started with [Hyprtasking](https://github.com/raybbian/hyprtasking)
at `e53b9bd` and incorporates the
[integrated fork at 8b6e211](https://github.com/colonelpanic8/hyprtasking/commit/8b6e211086e261b66b11565d6ddfc5db3993357d).
See the [BSD-3-Clause notice](../../licenses/HYPRTASKING-BSD-3-CLAUSE.txt).

## Implementation notes

The plugin owns one set of render hooks and routes keys and buttons through
[the shared input handlers](../overview/input.cpp). Both layouts use the
[same tile renderer](render.cpp). It temporarily supplies stationary animation
variables while queuing a thumbnail, then restores the live workspace and
monitor. Render-pass markers restrict clipping, opacity, rounding and blur
adjustments to the scaled content when Hyprland draws it.

Run `just test-workspace` to exercise the layout calculations, input handlers
and transitions with sanitizers. The handler fixture uses the production
functions with test doubles for compositor services.
