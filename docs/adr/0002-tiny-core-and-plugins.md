# 0002. A tiny core, and plugins loaded on demand

## Status

Accepted, partly done.

## Context

The application must be fast to open and easy to extend. So a feature must have a loading cost only when it is explicitly needed. A non-interactive session must load no UI library. A session without network must load nothing related to networks.

## Decision

The application is a tiny core and plugins:

- `usdeed/base` (`usdeed_base`): the extension points and their registries. It links only `tf` and `plug`.
- `usdeed/bin` (`usdeed`): the executable. It links only `usdeed_base`.
- `usdeed/core` (`usdeedCore`): a plugin with the default features. It links the UI and rendering libraries.

A plugin is loaded the first time that a session needs one of its types.

## Consequences

The core links no UI library. But the application does not load on demand yet:

- `usdeed/bin/main.cpp` always registers and loads `usdeedCore`. It has no arguments, and no non-interactive mode.
- Loading `usdeedCore` registers the UI system, which opens a window. So the application needs a display.
- `usdeedCore` holds both the UI and code that needs no UI (the context states and the actions). To use one state loads ImGui and Hydra.
- The `PanelRegistry` creates every declared panel on its first use, in the first frame. So it loads every plugin that declares a panel.
- `main.cpp` loads only the plugin that it registers itself. A system in another plugin is not loaded.
