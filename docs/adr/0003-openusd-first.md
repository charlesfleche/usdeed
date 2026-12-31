# 0003. OpenUSD first, third-party libraries as needed

## Status

Accepted.

## Context

The runtime dependencies must be minimal. `README.md` asks for a simple UI framework, and for core dependencies that are vendored or come from the USD distribution.

## Decision

Use what OpenUSD provides (threading, plugins, notifications, and so on) as much as possible. Add a third-party library only when it is needed, and embed it.

For the UI: Dear ImGui, downloaded by CMake with a fixed version and hash (`extern/CMakeLists.txt`), and linked statically. Hydra and `usdImaging`, from OpenUSD, draw the stage.

## Consequences

- The application depends on an OpenUSD install.
- GLFW 3.4 and OpenGL are not embedded: they come from the system.
- `usdeedCore` is the only plugin that links ImGui. If more plugins need it, they need a way to share it (see the TODO in `extern/CMakeLists.txt`).
