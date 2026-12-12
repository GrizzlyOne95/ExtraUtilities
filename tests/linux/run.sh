#!/usr/bin/env bash
#
# Host-side Linux checks for Extra Utilities. These do not build exu.dll.
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

pass() {
    echo "OK: $*"
}

test_python_tools() {
    python3 "$ROOT/tools/validate_hardening.py"
    python3 "$ROOT/tools/generate_bzr_build_profile.py" --check
    python3 "$ROOT/tools/generate_engine_addresses.py" --check
    python3 "$ROOT/tools/test_bzr_qualification.py"
    python3 "$ROOT/tools/test_engine_address_builds.py"
    pass "Python validation tools"
}

test_native_hud_trace() {
    python3 "$ROOT/tools/test_native_hud_trace.py"
    node --check "$ROOT/tools/native_hud_trace/capture.js"
    node "$ROOT/tools/native_hud_trace/test_capture.js"
    pass "native HUD qualification instrument host checks"
}

# The weather billboard textures are generated, not authored, so an edit to the
# generator that was never re-run would otherwise ship stale art silently.
test_weather_textures() {
    python3 "$ROOT/tools/generate_weather_textures.py" --check
    pass "weather textures are current"
}

# The ring gauge segment art is generated too; same staleness guard.
test_hud_textures() {
    python3 "$ROOT/tools/generate_hud_textures.py" --check
    pass "HUD textures are current"
}

# The scripted ring gauge reaches the game only through the exu table and
# stock Lua globals, so a fake of both checks its layout and fill logic.
test_ring_gauge() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/ring_gauge_test.lua)                 || fail "ring gauge checks failed"
            pass "ring gauge ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/ring_gauge_test.lua"
}

test_native_hud_controller() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/native_hud_controller_test.lua) \
                || fail "native HUD controller checks failed"
            pass "native HUD controller ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for native HUD controller checks"
}

# The weather controller talks to the game only through the global exu table,
# so a fake one exercises every decision it makes with no game present.
test_weather_controller() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/weather_controller_test.lua) \
                || fail "weather controller checks failed"
            pass "weather controller ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/weather_controller_test.lua"
}

# The AI gunnery module reaches the game only through the exu table and stock
# globals it is handed, so a fake of both plus a hovercraft model drives it.
test_exu_aim() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/aim_test.lua) \
                || fail "exu_aim checks failed"
            pass "AI gunnery module ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/aim_test.lua"
}

# The mocap recorder and the habit driver are checked the same way. The
# recorder's log goes through tools/mocap_profile.py and the profile it makes
# drives a tank again, so the three parts are checked end to end.
test_exu_mocap() {
    local lua tmp
    python3 "$ROOT/tools/test_mocap_profile.py" >/dev/null 2>&1 \
        || fail "tools/test_mocap_profile.py failed"
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            tmp="$(mktemp -d)"
            (cd "$ROOT" && EXU_MOCAP_LOG="$tmp/BZLogger.txt" "$lua" tests/host/mocap_habit_test.lua) \
                || fail "exu_mocap / exu_habit checks failed"
            python3 "$ROOT/tools/mocap_profile.py" "$tmp/BZLogger.txt" -o "$tmp/profile.lua" \
                || fail "mocap_profile.py could not read the recorder's log"
            (cd "$ROOT" && EXU_HABIT_PROFILE="$tmp/profile.lua" "$lua" tests/host/mocap_habit_test.lua) \
                || fail "a recorded profile did not drive the habit module"
            rm -rf "$tmp"
            pass "mocap recorder, profile tool and habit driver ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/mocap_habit_test.lua"
}

# exu_persist reaches the game only through the exu table and the stock
# IsNetGame / IsValid globals, so fakes of those cover its replay rules.
test_persist() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/persist_test.lua) \
                || fail "persist checks failed"
            pass "persist module ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/persist_test.lua"
}

# The in-game pilot FSM capture script only reaches the game through the exu
# table it is handed, so a fake one walks it through a whole session.
test_pilot_fsm_capture() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/pilot_fsm_capture_test.lua) \
                || fail "pilot FSM capture checks failed"
            pass "pilot FSM capture script ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/pilot_fsm_capture_test.lua"
}

# Ogre ParticleFX colours have already been converted to the render system's
# vertex format. Reusing Redux's native-sprite SM4 BGRA swizzle turns orange
# dust blue, so keep the weather materials on the dedicated no-swizzle path.
test_weather_particle_color_contract() {
    local shader="$ROOT/Workshop/exu_ogre_particle-sm4.hlsl"
    local program="$ROOT/Workshop/exu_ogre_particle.program"
    local material="$ROOT/Workshop/exu_weather.material"

    grep -Fq 'vColor = iColor * diffuseColor;' "$shader" \
        || fail "Ogre particle shader no longer preserves RGBA vertex colour"
    if grep -Eq 'iColor\s*\.\s*bgra' "$shader"; then
        fail "Ogre particle shader reintroduced the native-sprite BGRA swizzle"
    fi
    grep -Fq 'source exu_ogre_particle-sm4.hlsl' "$program" \
        || fail "Ogre particle program no longer references its SM4 source"
    grep -Fq 'material EXU_FX/Dust : EXU_FX/OgreParticleAlphaBlend' "$material" \
        || fail "weather dust no longer uses the Ogre particle colour path"
    pass "weather particle RGBA contract"
}

# Pure logic that has no Windows, Ogre, OpenShim or Lua dependency lives in its
# own headers precisely so it can be compiled and exercised here rather than
# only on a machine with the game installed.
test_host_cpp() {
    local cxx build src
    cxx="${CXX:-g++}"
    if ! command -v "$cxx" >/dev/null 2>&1; then
        fail "no C++ compiler found (set CXX)"
    fi

    build="$(mktemp -d)"
    for src in "$ROOT"/tests/host/*.cpp; do
        local name
        name="$(basename "$src" .cpp)"
        # native_chunk_* tests exercise the vendored sources in src/Gibs/NativeChunks.
        local extra=()
        case "$name" in native_chunk_*) extra=("$ROOT"/src/Gibs/NativeChunks/*.cpp) ;; esac
        "$cxx" -std=c++17 -Wall -Wextra -Werror -I "$ROOT/src" -o "$build/$name" "$src" ${extra[@]+"${extra[@]}"} \
            || { rm -rf "$build"; fail "compile failed: $src"; }
        "$build/$name" || { rm -rf "$build"; fail "test failed: $name"; }
    done
    rm -rf "$build"
    pass "host C++ checks"
}

test_console_registry() {
    local build
    command -v lua5.1 >/dev/null 2>&1 || fail "Lua 5.1 is required for native console registry checks"
    build="$(mktemp -d)"
    "${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -shared -fPIC -I "$ROOT/include" -I "$ROOT/src" \
        "$ROOT/src/Game/ConsoleRegistry.cpp" "$ROOT/tests/lua/console_registry_module.cpp" -o "$build/console_test.so" \
        || { rm -rf "$build"; fail "console registry module compile failed"; }
    LUA_CPATH="$build/?.so;;" lua5.1 tests/lua/console_registry_test.lua \
        || { rm -rf "$build"; fail "console registry Lua 5.1 checks failed"; }
    rm -rf "$build"
    pass "native console registry (Lua 5.1)"
}

# Both installers recognise an existing EXU by the string luaopen_exu prints
# on load; if the string changes they would refuse to update a real EXU.
test_installer_marker() {
    grep -Fq 'lua_pushstring(L, "exu.dll loaded");' "$ROOT/src/luaexport.cpp" \
        || fail "luaexport.cpp no longer prints the installer marker \"exu.dll loaded\""
    local script
    for script in "$ROOT/scripts/install_linux.sh" "$ROOT/scripts/deploy_linux_proton.sh"; do
        grep -Fq 'grep -a -q "exu.dll loaded"' "$script" \
            || fail "$(basename "$script") no longer checks the installer marker"
    done
    pass "installer marker matches exu.dll"
}

# Deploys keep only the newest three exu.dll backups.
test_backup_pruning() {
    local fake stamp
    fake="$(mktemp -d)"
    : >"$fake/exu.dll"
    for stamp in 20260101-000001 20260101-000002 20260101-000003 20260101-000004 20260101-000005; do
        : >"$fake/exu.dll.bak-$stamp"
    done
    : >"$fake/keep-me.txt"
    (
        # shellcheck disable=SC1090
        source <(sed -n '/^prune_exu_backups() {/,/^}/p' "$ROOT/scripts/install_linux.sh")
        prune_exu_backups "$fake/exu.dll"
    )
    local remaining
    remaining="$(cd "$fake" && ls -1 | tr '\n' ' ')"
    rm -rf "$fake"
    [[ "$remaining" == "exu.dll exu.dll.bak-20260101-000003 exu.dll.bak-20260101-000004 exu.dll.bak-20260101-000005 keep-me.txt " ]] \
        || fail "backup pruning left: $remaining"
    pass "installer backup pruning"
}

test_script_syntax() {
    local script
    for script in \
        "$ROOT/install_requirements.sh" \
        "$ROOT/scripts/steam_game_paths.sh" \
        "$ROOT/scripts/deploy_linux_proton.sh" \
        "$ROOT/scripts/install_linux.sh" \
        "$ROOT/tests/linux/run.sh"
    do
        bash -n "$script" || fail "bash -n failed: $script"
    done
    pass "installer and host scripts parse"
}

# The tests/runtime/ fixtures only run inside the game, so without this a syntax
# error in one would first show up during a live test. Lua 5.1 is what Redux runs.
test_runtime_lua_syntax() {
    command -v lua5.1 >/dev/null 2>&1 || fail "Lua 5.1 is required to syntax-check tests/runtime/*.lua"
    local scripts=("$ROOT"/tests/runtime/*.lua)
    [[ -e "${scripts[0]}" ]] || fail "no tests/runtime/*.lua scripts found"
    lua5.1 - "${scripts[@]}" <<'LUA' || fail "a tests/runtime/*.lua script does not compile under Lua 5.1"
local bad = 0
for i = 1, #arg do
    local chunk, err = loadfile(arg[i])
    if not chunk then
        io.stderr:write(err, "\n")
        bad = bad + 1
    end
end
os.exit(bad == 0 and 0 or 1)
LUA
    pass "runtime Lua fixtures compile (${#scripts[@]} scripts, Lua 5.1)"
}

test_steam_path_override() {
    # shellcheck source=scripts/steam_game_paths.sh
    source "$ROOT/scripts/steam_game_paths.sh"
    local fake
    fake="$(mktemp -d)"
    : >"$fake/battlezone98redux.exe"
    BZR_GAME_PATH="$fake"
    detect_bzr_game_paths
    local ok=0
    [[ ${#BZR_GAME_PATHS[@]} -eq 1 && "${BZR_GAME_PATHS[0]}" == "$fake" ]] && ok=1
    rm -rf "$fake"
    [[ "$ok" -eq 1 ]] || fail "BZR_GAME_PATH override was not honoured"
    pass "Steam path override"
}

test_help_exits_clean() {
    "$ROOT/scripts/install_linux.sh" --help >/dev/null
    "$ROOT/scripts/deploy_linux_proton.sh" --help >/dev/null
    pass "installer --help"
}

# Regression: an empty BZR_GAME_PATHS must report "no install found" rather
# than surviving the flavour filter as an empty path and deploying to /exu.dll.
test_no_install_found() {
    local sandbox installer out rc
    sandbox="$(mktemp -d)"
    installer="$ROOT/scripts/install_linux.sh"
    rc=0
    out="$(env -u STEAM_ROOT -u BZR_GAME_PATH -u EXU_DLL HOME="$sandbox" "$installer" --native 2>&1)" || rc=$?
    rm -rf "$sandbox"
    [[ "$rc" -eq 1 ]] || fail "expected exit 1 with no game installed, got $rc: $out"
    if ! grep -q "no Battlezone 98 Redux install found" <<<"$out"; then
        fail "expected the no-install message, got: $out"
    fi
    if grep -qi "exu.dll" <<<"$out"; then
        fail "installer touched a DLL with no game installed: $out"
    fi
    pass "no-install path reports cleanly"
}

test_bad_game_path_rejected() {
    local sandbox out rc
    sandbox="$(mktemp -d)"
    rc=0
    out="$("$ROOT/scripts/install_linux.sh" --game-path "$sandbox/missing" 2>&1)" || rc=$?
    rm -rf "$sandbox"
    [[ "$rc" -eq 1 ]] || fail "expected exit 1 for a missing --game-path, got $rc: $out"
    if ! grep -q "not a directory" <<<"$out"; then
        fail "expected a directory error, got: $out"
    fi
    pass "--game-path validation"
}

# The in-game self-test (tests/runtime/exu_selftest.lua) and the contract of
# the runtime checks it runs, against a fake exu.
test_exu_selftest() {
    local lua
    for lua in lua5.1 lua5.4 lua luajit; do
        if command -v "$lua" >/dev/null 2>&1; then
            (cd "$ROOT" && "$lua" tests/host/exu_selftest_test.lua) \
                || fail "exu self-test checks failed"
            pass "exu self-test runner ($lua)"
            return
        fi
    done
    fail "no Lua interpreter found for tests/host/exu_selftest_test.lua"
}

# The self-test must never ship: squish.py packages Workshop/, so nothing
# there may name or load it.
test_selftest_not_shipped() {
    local hits
    hits="$(grep -rIl 'exu_selftest' "$ROOT/Workshop" || true)"
    [[ -z "$hits" ]] || fail "Workshop/ references exu_selftest: $hits"
    pass "self-test stays out of Workshop/"
}

test_python_tools
test_native_hud_trace
test_weather_textures
test_hud_textures
test_host_cpp
test_console_registry
test_native_hud_controller
test_ring_gauge
test_weather_controller
test_exu_aim
test_exu_mocap
test_persist
test_pilot_fsm_capture
test_exu_selftest
test_selftest_not_shipped
test_weather_particle_color_contract
test_script_syntax
test_runtime_lua_syntax
test_installer_marker
test_backup_pruning
test_steam_path_override
test_help_exits_clean
test_no_install_found
test_bad_game_path_rejected

echo "All Linux host checks passed."
