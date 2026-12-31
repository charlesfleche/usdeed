# 0001. Plugins use only OpenUSD Plug and TfType

## Status

Accepted.

## Context

Developers must be able to customize the application, with USD concepts as much as possible. A feature must be loaded only when it is needed. OpenUSD already has a plugin system.

## Decision

The plugin system uses only OpenUSD `Plug` and `TfType`. Each extension type is a `TfType` with a factory, defined in a `TF_REGISTRY_FUNCTION`. The `plugInfo.json` of the plugin declares the same type.

## Consequences

- The application can list the declared types, and read their metadata (such as `displayName`), without loading the library. `TfType::GetFactory` loads it.
- A type must be written in two places: the C++ code and `plugInfo.json`.
- A plugin uses the C++ API of `usdeed_base`. The symbols that the library exports are listed in `usdeed/base/symbols.txt`.
