# 0004. Dear ImGui Test Engine is optional

## Status

Accepted.

## Context

The project must be possible to develop with FLOSS software only. The license of Dear ImGui Test Engine, which the UI tests use, is not an OSI license.

## Decision

Only the CMake option `ED_UI_TESTS` downloads and builds it. The option is off by default. The normal build does not download, compile, or link it.

## Consequences

- A user can build and run the application without it.
- The presets `clang` and `asan` turn the option on. So `tools/check.sh` and the `pre-push` hook need it.
