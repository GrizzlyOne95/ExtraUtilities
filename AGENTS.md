# ExtraUtilities (EXU)

EXU is the reusable Lua/native runtime library for Battlezone 98 Redux (`GrizzlyOne95/ExtraUtilities`). It does not own global engine-patch policy or campaign-specific content. Keep this root file concise and load task-specific references only when needed.

## Ownership and required context

- Reusable C++ runtime features and thin Lua bindings belong here. Route global stock-game fixes, dangerous patch policy, and low-level hooks to **OpenShim**; campaign content and integration to **CR**; file/update primitives to **bzfile**.
- Cross-repository reading is encouraged when it prevents duplicate APIs or reverse engineering. Verify a sibling's `origin` and branch, and read its `AGENTS.md` before editing it.
- Before changing Lua behavior or adding Lua-facing APIs, read `Docs/BZR_LUA_AGENT_REFERENCE.md`.
- Before changing loading, paths, filesystem/process behavior, discovery, installers, deployment, packaging, or updates, read `Docs/BZR_PLATFORM_COMPATIBILITY.md` and cover Windows/GOG, Windows/Steam, Proton, and Wine as applicable.
- The two shared BZR documents must remain byte-identical across EXU, OpenShim, CR, and bzfile; update all four in one workstream if either changes.
- Before changing dependency direction, runtime ownership, patch placement, object lifetimes, or supported-build behavior, read `ARCHITECTURE.md`.

## Architecture guardrails

- Keep build-specific BZR addresses and signatures in `exu.json`, `profiles/`, and qualification tooling rather than feature code.
- Keep Ogre ABI/runtime assumptions under `src/Ogre/` or another clearly owned runtime layer.
- Prefer reusable C++ operations with thin Lua bindings. Native hooks and patches must fail closed when build or target assumptions fail.
- Distinguish process, runtime/Ogre, Lua-state, mission, and temporary-patch lifetimes.
- Before writing a naked `__asm` hook or thunk at a game address, grep the sibling BZR-OpenShim repo (`%USERPROFILE%\Documents\GIT\BZR-OpenShim`, `src/patches`, `scripts/patches.json`) for the same address; it may already have a verified contract (example: EXU `TurboGateThunk.h` for 0x00601C92).
- Write the entry contract in a comment, verified against the bytes before the site: which registers and stack slots hold what. Never assume eax/ecx hold the object; a preceding call leaves them as garbage.
- Run the stolen instructions first, and check that nothing branches into the overwritten range.
- Shipped native binaries link the VC++ runtime statically (`/MT`, Debug `/MTd`), so players never need a redistributable. CI checks the projects and `exu.dll`; add each new shipped binary to that check. Never pass CRT objects (`FILE*`, `std::` types, memory one side frees) between our DLLs.
- Never overwrite a player's existing config values in an update, installer or migration; only the defaults of absent keys may change.
- EXU APIs have no network gates; scripts opt in.
- Current code and `ARCHITECTURE.md` take precedence over dated research under `Docs/Research/`.

## Work and validation

- Inspect `git status -sb` and the relevant diff before editing. Preserve unrelated work.
- Use one `agent/<short-description>` branch per workstream, normally from current `origin/main`; do not reuse finished branches or mix unrelated follow-ups.
- Start exploratory runtime or rendering work with the smallest testable API/prototype and targeted checks. Expand to full qualification, publication docs, or broad cleanup only after the direction is accepted or when explicitly requested.
- A normal Windows release build is `msbuild ExtraUtilities.sln /p:Configuration=Release /p:Platform=x86`. Host-side checks use `bash tests/linux/run.sh`; on Windows run them through WSL with `powershell -File tests/linux/run-wsl.ps1` (never report them as "can't run here"). The committed Ogre headers under `third_party/ogre-1.10.0-bzr/include/` are authoritative; `_work/` is generated scratch.
- For a new Redux executable/build, follow `ARCHITECTURE.md` and use `tools/`; do not invent replacement signatures for failed or ambiguous targets.
- `origin/main` is not always the newest code. Before cutting a branch, run `gh pr list --state open` and `git log --all --since="3 weeks ago" --oneline -- <files you will touch>`. If an open PR or recent branch changes those files, base on it as a stacked PR or ask the user.
- Live tests share one game install with other agents. Before deploying to it or launching the game, read the live-test entry ("Any game launch or harness work") in OpenShim's `AGENTS.md`: take `bzr_livetest.lock` in the game root, use `BZRHarness.ps1`, back up and hash-restore every file you replace, and stop only the game you started, by PID, never by image name.
- Before asking to merge a risky native change (hooks, D3D state, memory, threads, shutdown, multiplayer), get an independent review from an agent that sees only the diff and the touched files.
- Stage only task-owned files. Do not blanket-stage, clean, restore, force-push, or rewrite shared history. Agents may commit and push coherent checkpoints; merges, releases/tags, Workshop publication, and live deployment require explicit user instruction.
- Do not commit secrets, credentials, player/save state, transient logs, crash dumps, build output, or generated scratch.

## Documentation and release

- Use `Docs/`; put useful dated investigations under `Docs/Research/`. Do not create a lowercase `docs/` tree.
- The combined OpenShim + EXU backlog lives in OpenShim; do not create a divergent EXU tracker.
- For Workshop/release work, read `Docs/WORKSHOP_RELEASE.md`. Keep release declarations synchronized across `src/About.h`, `include/ExtraUtils.h`, and `Definitions/ExtraUtils.lua`, and review the publication source files before upload.
