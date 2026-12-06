# Extra Utilities Architecture

This document defines the dependency and ownership rules for Extra Utilities (EXU). It is intentionally small: the goal is to make future maintenance and BZR build updates predictable without forcing a large rewrite of working code.

## Dependency direction

```text
Battlezone 98 Redux / Ogre
          |
          v
Runtime integration
          |
          v
Feature logic
          |
          v
Lua / native bindings
```

Higher layers may depend on lower layers. Lower layers should not depend on Lua or other presentation APIs.

## Ownership

### BZR runtime knowledge

Version-specific executable knowledge belongs in the address catalog and build-profile tooling:

- `exu.json` is the source catalog for known BZR addresses, types, descriptions, and IDA-style signatures. Its `addresses` are the base build's (named by the top-level `build` block); other builds are `build_overlays` (see `tools/catalog_builds.py`). `tools/generate_engine_addresses.py` turns it into `src/Util/EngineAddresses.generated.h`: one address table per build, and `ExtraUtilities::EngineAddresses::<Group>::<Name>` as const references into the active table. Feature code uses those names, and `tools/validate_hardening.py` rejects engine-range literals anywhere else in `src/`.
- One exu.dll serves every build exu.json names. `src/Util/EngineBuildSelection.cpp` picks the table by the running executable's PE time-date stamp (Steam and GOG 2.2.301 share one) in the `lib` init segment, before any EXU static initializer. An unknown executable gets all zeros. A build whose table has any null entry is unsupported as a whole (the Init log, the generator and the port tool name the missing entries), because feature code calls and dereferences addresses directly; `BasicPatch` (and so `Hook`, `InlinePatch`, `EntryDetour32`) still refuses a 0 address and `EngineAddresses::AllPresent` remains for extra guards.
- The names are runtime values, not constants: code (including open PRs) that declares `constexpr uintptr_t x = EngineAddresses::...` must switch to `const uintptr_t& x = ...` (`inline` at namespace scope in headers).
- `profiles/` holds one profile per build (`bzr_<label>.json`): its stamps and the catalog entries that qualify it.
- `src/Util/BuildValidation.h` is the in-process fail-closed gate used before native patches activate (`IsSupportedBuild`: known stamp and that build's required anchors).
- `tools/qualify_bzr_build.py` is the offline/new-build qualification utility.

Do not add new raw BZR addresses or signatures inside feature code when they can be represented in the catalog/profile layer.

### Ogre runtime knowledge

Ogre-specific ABI and runtime assumptions belong under `src/Ogre/` or a future dedicated runtime layer. Feature code should consume those helpers rather than duplicating Ogre offsets or signatures.

**Any feature that hands Ogre a position, direction, or orientation must convert it through `src/Ogre/OgreRenderSpace.h` first.** Redux keeps simulation/Lua coordinates in one space but recentres the actual render world around a per-map origin and mirrors Z; every renderable the exe draws goes through that conversion before Ogre sees it. A feature that skips it builds without error, logs success, and is placed thousands of units outside the render world — invisible on every backend, with nothing in the log to say why. This shipped bug-for-bug in `StaticGeometry.cpp` for the feature's entire life (fixed in PR #29); the particle path (now `src/Game/ParticleRuntime.cpp`) had the conversion from the start. When adding a new Ogre-facing feature, call `OgreRenderSpace::SimPositionToRender`/`SimOrientationToRender` rather than re-deriving the transform, and add a host test in `tests/host/render_space_tests.cpp` alongside it if the new call site has its own edge cases.

### Features

Feature code implements EXU behavior. New feature logic should be written so it can be called independently of Lua when practical.

### Lua bindings

Lua bindings parse Lua arguments, call EXU feature/runtime operations, and translate results back to Lua. New code should avoid mixing substantial game-memory logic directly into Lua stack-manipulation functions when a reusable C++ operation is practical.

### Patches and hooks

Executable modification belongs in the patching layer (`BasicPatch`, `InlinePatch`, `Hook`, and `src/Patches/`). Patches must fail closed when their expected target/build assumptions are not satisfied.

## Lifetimes

EXU code should distinguish these lifetimes explicitly:

1. **Process lifetime** — the loaded EXU DLL and stable process-wide facilities.
2. **Runtime lifetime** — BZR/Ogre objects that may appear and disappear while the process remains alive.
3. **Lua-state lifetime** — callbacks/references owned by one `lua_State` generation.
4. **Mission lifetime** — state that is only valid for one mission/session.
5. **Temporary patch lifetime** — reversible changes used only around one operation.

Do not assume that module initialization, Lua initialization, mission loading, and process startup are equivalent events.

Two facts about how EXU is loaded shape every lifetime above:

- **`exu.dll` is reloaded per mission Lua state.** It is loaded by `require("exu")`, nothing pins it, and Lua 5.1's `loadlib` finalizer calls `FreeLibrary` when the mission state closes. Namespace-scope statics therefore live for one Lua state in practice, and static initializers run inside `DllMain` (loader lock) on every mission load. Code must not rely on the reload for cleanup: a C++ consumer that links `exu.lib` or holds the module pins it, and everything that is only reset by DLL unload then leaks into the next mission. Reset per-mission state explicitly from `HandleLuaStateClosing`/`Init`, and keep static initializers trivial (no signature scans, no file I/O).
- **Two Lua cores.** `exu.dll` statically links its own Lua 5.1.5 (`Lua5.1-BZR/`) and runs it against the game's `lua_State`. The single shared sentinel that matters, the table `dummynode`, is reconciled by pointing EXU's copy at the executable's static (`Lua5.1-BZR/src/ltable.c`); every other sentinel comparison stays inside the copy that produced the pointer. That address is build-specific like any other and belongs under the same qualification as the address catalog.

## Supported-build workflow

A new BZR executable is added next to the existing builds, not in place of them: Steam players get an update on release day while GOG players may stay on the old build, and EXU ships inside mods.

1. Run `python tools/port_exu_build.py <old-exe> <new-exe> --label <version> [--openshim <BZR-OpenShim checkout>]` (dry run). The old executable must be a build exu.json already names. It reuses `qualify_bzr_build.py`: an entry is carried only when its signature matches the old executable at its address and is unique in the new one; with `--openshim`, address-only and ambiguous entries are retried through OpenShim's `port_patches.py --addresses` and accepted only with its `OK` status. Everything else becomes null, and a build with any null entry stays unsupported. Use GOG or unpacked executables; Steam's is SteamStub-packed.
2. Review the report, then rerun with `--write` to store the overlay in `exu.json` `build_overlays` and write `profiles/bzr_<label>.json`. Anchors that could not be moved are `unported` and never match.
3. Reverse-engineer only entries and required anchors that were not carried (for example address-only `Lua.dummynode`, which the Lua core needs); never invent replacement signatures.
4. Regenerate the engine address header and the runtime profile header, run CI, and perform an in-game smoke test on the new build and on the old one.

A new executable stays unsupported until every catalog entry is carried and its required anchors match. Failing closed is preferable to applying a native patch to an unqualified build.
