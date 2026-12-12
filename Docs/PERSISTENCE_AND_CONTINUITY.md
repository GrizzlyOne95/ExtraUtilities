# EXU Persistent Storage and Mission Continuity

EXU now provides two complementary APIs:

- `exu.storage`: sandboxed, typed persistence for careers, statistics, settings, unlocks, mission results, and other mod-owned state.
- `exu.continuity`: portable world snapshots that can carry selected Battlezone objects from one mission into another.

The systems are deliberately separate. `exu.storage` knows nothing about Battlezone object pointers; `exu.continuity` produces ordinary Lua tables that can be saved by `exu.storage` or manipulated by the mission before saving.

## BZR Lua API authority

The continuity layer targets **Battlezone 98 Redux Lua semantics**, using UltraKen's Battlezone Lua Script Utility Functions reference at `battlezone.videoventure.org/lua_script_utilities.html` as the public API authority. It does not use the Battlezone II: Combat Commander Lua wiki as the contract for BZR calls.

Important Redux details reflected in the implementation:

- `AllObjects()` returns an **iterator** for Lua generic `for`, not a table.
- `GetOdf`, `GetTeamNum`, `GetTransform`, `GetHealth`, `GetAmmo`, `GetClassLabel`, `GetClassSig`, `IsPerson`, `GetTime`, `GetPlayerHandle`, `IsNetGame`, and `IsHosting` are documented BZR calls.
- `BuildObject(odf, team, matrix)` is a documented BZR overload.
- `SetMatrix` takes components in **right, up, front, position** order.
- BZR does not document an `IsPlayer(handle)` helper. EXU identifies player objects by comparing handles with the documented `GetPlayerHandle()` variants.
- `GetHealth` and `GetAmmo` return fractional values from 0 to 1; restoration converts those ratios back through `GetMaxHealth`/`SetCurHealth` and `GetMaxAmmo`/`SetCurAmmo`.

## Persistent profiles and statistics

```lua
local profile, meta = exu.storage.Load("campaign_reimagined")
if not profile then
    error("Could not load career data: " .. tostring(meta.primaryError))
end

profile.schema = profile.schema or 1
profile.stats = profile.stats or {
    missions = 0,
    kills = 0,
    deaths = 0,
    playSeconds = 0,
}
profile.unlocks = profile.unlocks or {}

-- Update these from normal mission callbacks/events.
profile.stats.kills = profile.stats.kills + 1
profile.unlocks.advancedTank = true

local ok, err = exu.storage.Save("campaign_reimagined", profile, 1)
if not ok then
    print("Career save failed: " .. tostring(err))
end
```

The store accepts nil, booleans, finite numbers, strings, and nested tables. Table keys may be strings or finite numbers. It rejects handles/userdata, functions, threads, lightuserdata, cyclic tables, non-finite numbers, more than 32 levels of nested tables, and oversized files rather than serializing values that cannot be safely reconstructed in a later process.

### Duration

Mission time can be accumulated explicitly:

```lua
local missionStart = GetTime()

local function CommitMissionDuration(profile)
    profile.stats = profile.stats or {}
    profile.stats.playSeconds = (profile.stats.playSeconds or 0)
        + math.max(0, GetTime() - missionStart)
end
```

A continuity snapshot also records `durationSeconds = GetTime()` at capture time.

## Storage safety

Namespaces are file names, not paths. They must start with an alphanumeric character and may contain only letters, digits, `.`, `_`, and `-`. Mods cannot use this API to write arbitrary paths.

Storage lives beneath:

```text
%LOCALAPPDATA%\Battlezone 98 Redux\ExtraUtilities\Storage
```

Each namespace uses:

```text
campaign_reimagined.exudata
campaign_reimagined.exudata.bak
campaign_reimagined.exudata.tmp
```

The on-disk format contains:

- an EXU format magic/version;
- an application-controlled schema version;
- an explicit payload length;
- a CRC32 payload checksum;
- a non-executable typed value stream.

Writes go to `.tmp`, are flushed, preserve the current primary as `.bak`, and then atomically replace the primary. `Load` validates the format/length/checksum and automatically tries the backup when the primary is damaged.

A missing namespace returns an empty table plus metadata with `exists=false`. A corrupt primary and corrupt/missing backup returns `nil` rather than silently replacing progression with an empty career.

## Carrying a base into a sequel mission

### End of mission A

Capture the player's team when the campaign reaches a committed ending state:

```lua
local snapshot, err = exu.continuity.CaptureWorld({
    team = 1,
    includePlayers = false,
    maxObjects = 4096,
})

if not snapshot then
    error(err)
end

local profile = exu.storage.Load("my_campaign")
profile.mission01 = profile.mission01 or {}
profile.mission01.endingWorld = snapshot
profile.mission01.completed = true

local ok, saveErr = exu.storage.Save("my_campaign", profile, 2)
assert(ok, saveErr)
```

`CaptureWorld` consumes BZR's documented `AllObjects()` iterator exactly like normal Lua code would:

```lua
for h in AllObjects() do
    -- inspect h
end
```

EXU then describes each selected object through the public Lua getters rather than reading BZR object-list memory.

Each captured object currently contains reconstruction-safe state:

```lua
{
    odf = "avfact.odf",
    team = 1,
    transform = {
        right_x = ..., right_y = ..., right_z = ...,
        up_x = ...,    up_y = ...,    up_z = ...,
        front_x = ..., front_y = ..., front_z = ...,
        posit_x = ..., posit_y = ..., posit_z = ...,
    },
    health = 0.73,
    ammo = 0.50,
    classLabel = "factory",
    classSig = "...",
    isPlayer = false,
    isPerson = false,
}
```

`health` and `ammo` are ratios. Restore applies the ratio to the newly built object's current maximum, so a deliberate ODF substitution does not blindly copy the previous ODF's absolute hit-point/ammo values.

### Start of mission B

If mission B shares compatible world coordinates, restore directly:

```lua
local profile, meta = exu.storage.Load("my_campaign")
local oldWorld = profile.mission01 and profile.mission01.endingWorld

if oldWorld then
    local handles, report = exu.continuity.Restore(oldWorld)
    print("Restored objects:", report.restored, "skipped:", report.skipped)
end
```

If the sequel map uses a different base area, translate the entire saved layout:

```lua
local handles, report = exu.continuity.Restore(oldWorld, {
    offset = { x = 1800, y = 0, z = -650 },
})
```

This preserves the relative base layout and orientations while moving it to another part of the new map.

ODFs can also be remapped during a sequel/tech transition:

```lua
local handles, report = exu.continuity.Restore(oldWorld, {
    offset = { x = 1800, y = 0, z = -650 },
    odfMap = {
        avfact = "cvfact",
        avrecy = "cvrecy",
    },
})
```

Use the exact ODF string stored by the snapshot as the mapping key.

## Explicit carry lists

A full team snapshot is convenient, but many campaigns should decide exactly what survives. `CaptureObjects` accepts a table of handles so ordinary BZR Lua can implement the campaign policy:

```lua
local carry = {}

for h in AllObjects() do
    if GetTeamNum(h) == 1 then
        local classLabel = GetClassLabel(h)

        -- Example policy: structures and utility units carry forward,
        -- disposable combat units do not.
        if classLabel == "recycler"
            or classLabel == "factory"
            or classLabel == "armory"
            or classLabel == "turrettank"
            or classLabel == "constructionrig" then
            carry[#carry + 1] = h
        end
    end
end

local snapshot = exu.continuity.CaptureObjects(carry)
```

This is also the recommended way to encode story consequences: the campaign decides what constitutes persistent infrastructure instead of EXU guessing from undocumented engine internals.

## Multiplayer

Capture is read-only. Restore creates GameObjects and therefore has network authority implications. In a network game, `exu.continuity.Restore` uses the documented `IsNetGame()` and `IsHosting()` calls and refuses to proceed unless the current machine is the host.

The mission should restore once from host-owned mission logic, not independently on every client.

Player-object classification uses the local `GetPlayerHandle()` plus the documented team-specific `GetPlayerHandle(team)` lookup. Because continuity is primarily intended for campaign/host state transfer, callers that need unusually strict multiplayer player filtering should prefer an explicit carry list rather than depending on automatic whole-world filtering.

## Deliberately not persisted in snapshot format 1

Format 1 does not claim to reproduce:

- AI command/task stacks;
- target handles;
- group/formation internals;
- pointer identity or sequence handles;
- current weapon firing state;
- particle/audio state;
- renderer pointers;
- physics solver internals;
- arbitrary script userdata;
- the local player object by default.

Those are either transient, pointer-based, multiplayer-sensitive, or not yet backed by a sufficiently stable public/runtime API.

A sequel mission can restore gameplay intent after reconstruction—for example, assign restored units to groups, issue Defend/Goto/Patrol commands, or relabel key structures.

## Settings after a saved game loads

Most EXU setters are not saved by the game: a load puts back the map's own fog, light and sky, and a mission has to set its EXU changes again from `Load()`. Two Workshop modules do that for you:

- `exu_weather`: `Weather.Save()` returns the controller's state as plain values for the mission's `Save()`, and `Weather.Load(saved)` rebuilds the weather at the strength it was saved at, with no fade-in. It takes the loaded map's fog as its baseline.
- `exu_persist`: `Persist.Record(setter, key, ...)` calls `exu.<setter>(...)` and remembers it; `Persist.Save()` and `Persist.Load(saved)` carry the calls through a save. It accepts only setters on its lists: local visuals (fog, ambient and sun light, sky) are replayed anywhere, and the few gameplay setters it knows (`SetPortable`, `SetMaxScrapHold`) are refused while `IsNetGame()` is true.

```lua
local Weather = require("exu_weather")
local Persist = require("exu_persist")

function Save()
    M.persist = Persist.Save()
    M.weather = Weather.Save()
    return M
end

function Load(state)
    M = state
    Persist.Load(M.persist)   -- first, so the weather takes this fog as its baseline
    Weather.Load(M.weather)
end
```

## Native `.sav` pipeline: future extension

EXU already has a `SaveGame` bridge to Battlezone's native serializer. Native-save parsing is intentionally **not** part of continuity format 1.

The continuity schema is source-neutral on purpose. A future qualified `.sav` reader can parse recoverable object records into the same `ExuContinuitySnapshot` structure, after which existing filtering, persistence, offset/remap, and restore logic can be reused. That avoids making career data permanently dependent on one reverse-engineered save-file layout.