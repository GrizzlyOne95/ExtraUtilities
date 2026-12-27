# Changelog

Changes to Extra Utilities (EXU) by release, newest first. Version numbers match
`exu.VERSION`. Releases are tagged `vX.Y.Z`, except 1.3.0 and 1.3.3, which were never
tagged. Numbers in brackets are pull requests in this repository.

Function names are `exu.` functions unless another table is named. Each function's
arguments and an example call are in `Definitions/ExtraUtils.lua`.

## Unreleased

New for mission scripts:

- ODF key `mobileArtillery`: a unit with artillery AI drives to within range, stops and
  shells its target, and picks targets by itself, like the Battlezone II mortar bike.
  Single-player (see `Docs/MOBILE_ARTILLERY.md`).
- Lua callback `PreSnipe`: return false to stop a sniper round killing a pilot outright.
- `exu.pathing.SetWallPush` and `GetWallPush`: weaken the AI steering push away from walls
  and cliffs, everywhere or only near tunnels.
- ODF key `tunnelTop` (with `pathBlock = "faces"`): a tunnel piece can lie under real
  terrain. AI units plan and drive on both levels, through it and over the hill above.
- `exu.PathOverObject(h, over)`: send a unit over such a tunnel (true), through it (false),
  or let it choose (nil).
- Co-op: `GetLocalCraftPaint` and `SetCraftPaint` let a mission share the ship paint each
  player chose in OpenShim.

- `SetWeaponBarrels` and `GetWeaponBarrels`: one weapon fires its rounds from several
  hardpoints in turn, like the four nose guns of the Nintendo 64 Mammoth.
- `SetCraftDeathFire(odf, enabled)`: turn off the fireballs, sparks, smoking chunks and
  ground blast the game adds to every craft death, for units that should not burn.
- `SetCommandCategory(odf, category)`: list a unit under Offense, Defense or Utility
  whatever its class label, for example a tracked service truck under Utility.
- `SetUnitPerformance(h, multiplier)`: make a unit drive, accelerate and turn slower or
  faster, for example while it is inside an area. The AI keeps control.
- `SetRedField(h, on)` and `SetPhantomVir(h, on)`: switch the RED Field or Phantom VIR
  effect on a vehicle from script, without the weapon. Idea for these three by GoombaBZ,
  who added them to BZX.

Fixed:

- A mod that ships its own `bzfont.dds` next to `exu.dll` could lose models: once EXU's
  overlay font was in use, a mod mesh built on a stock skeleton failed to load
  ("could not load <name>.mesh") if its first load came after that. EXU now shows the
  engine only the font sheet, not the whole mod folder.
- `SetSunAmbient`, `SetSunDiffuse`, `SetSunSpecular`, `SetSunDirection`, `SetSunPowerScale`
  and `SetSunShadowFarDistance` now last for the mission. The game used to put the map's own
  sun back each time any object or shot was removed. The first of these calls in a mission
  can still be lost if it comes in the same tick as a removal, so set the light again a
  moment later if it matters. With OpenShim loaded, its `KeepSunOnObjectTeardown` option
  decides instead.
- `exu.AiTargetScore` and `exu.AiTargetSelect` are now called for tanks, scouts, bombers and
  rocket tanks. The hooks sat on AI classes no unit uses, and the score also read the wrong
  value as the candidate, so units kept picking targets by distance alone.
  A number only ranks a target, however high it is; return `false` to rule one out.
- `ObjectiveObjects()` lists every objective, including those from a loaded save, the map
  or the game itself, and a loop that turns each one off reaches them all.
- The headlight calls ignore a unit whose light no longer exists. They could switch off or
  recolour the map's sun instead.
- `SetParticleSystemDirection` faces the effect along the given world direction. It added
  the direction to the turn the effect already had, so calling it again kept spinning it
  (#233).
- The first tunnel built during a mission is noticed. Until then only maps that started
  with a tunnel had working ones (#234).
- `SaveGame` with a description renames the save. The rewrite always failed, and a new
  description was cut to the length of the old one (#235).
- First-person animation layers: clearing a layer no longer stops a clip the game itself
  has started playing since (#236).
- `CRBZoneOverlayFont` works without any font files in the mod: both fallbacks (`BZONE.ttf`
  and the game's own font sheet) always failed (#237).
- Skinned gibs no longer leak an open file for each effect script read (#238).
- `SetRadarSizeScale` no longer leaves the radar grid at the wrong size in the next mission
  when OpenShim is absent (#239).
- Without OpenShim, `RequestRenderProfile("inherit")` and `"redux"` undo `"retro"` and
  `"enhanced"` (#240), and the three render profile getters return `"unknown"` as documented
  (#244).
- `SetWireframe(true)` no longer carries into the next mission (#241).
- `SetSkyBox`, `SetSkyDome` and `SetSkyPlane` treat a `nil` `drawFirst` as its default,
  true (#242).
- A continuity snapshot of exactly `maxObjects` objects is no longer marked truncated (#243).

## 1.3.7 - 2026-12-12

New for mission scripts:

- `exu_weather` saves and restores weather with a saved game: two lines in a mission's
  `Save`/`Load` bring it back at the saved strength (#206).
- `exu_aim`, `exu_mocap` and `exu_habit` (Lua only): aim a tank at a lead point, record a
  player's tank to the log, and drive enemy tanks from a recorded behaviour profile (#212).
- An in-game self-test, off by default, writes `logs\exu_selftest.txt`, with a new
  native call for writing that report (#210).
- `CHANGELOG.md` added; CI checks it and the change note name the same version (#207).

## 1.3.6 - 2026-12-10

For players:

- EXU no longer needs the Microsoft Visual C++ 2015-2022 Redistributable. The runtime is
  built into `exu.dll` (#202).

New for mission scripts:

- Command menu: `PressCommandMenuKey` and `GetCommandMenuItems` (#182).
- Co-op bindings for OpenShim features: `SetMruNetworkEnabled`, `PollMruDeployChange`,
  `SetMruDeployed` and `GetMruDeployStates` (#183), `HoldRemotePose` (#184),
  `AllowAiStrandedCredit` (#185), `OpenShimAllPeersMatch` and `OpenShimMpGateLiftActive`
  (#186), `AllowCoopProductionSharing` (#187), `AllowDepotMultiUnitService` (#188) and
  `SetTechBuildingNetworkEnabled` (#200).
- Construction and production: `IsDeploying` and `IsUndeployed` (#189), `AllBuildings`,
  `GetCommandPriority` and `SetCommandPriority` (#190), `IsUnderConstruction` and
  `GetActiveConstructions` (#195), and `GetSelectedBuildOption` (#197).
- Line of fire: `RaycastTerrain`, `HasLineOfSight` and `ComputeFiringSolution` (#191).
- `TogglePower` forces a gun, comm or shield tower on or off (#193).
- `SetUnitTint`, `ClearUnitTint`, `SetTeamColor` and `ClearTeamColor` tint one unit or a
  whole team (#194).
- `SetUnitAggression`, `GetUnitAggression` and `ClearUnitAggression` pin one unit's AI
  difficulty (#196).

Experimental (not yet tested in game, listed in `exu.EXPERIMENTAL`): `SetUnitTint`,
`ClearUnitTint`, `SetTeamColor`, `ClearTeamColor`, `IsUnderConstruction`,
`GetActiveConstructions`, `SetUnitAggression`, `GetUnitAggression`, `ClearUnitAggression`,
`GetSelectedBuildOption` and `SetTechBuildingNetworkEnabled`.

Fixes and internals:

- `GetSteam64` no longer returns 0 (#192).
- `ClaimVehicleControl` accepts stock tanks, fighters and rocket tanks. It refused every
  stock unit before (#201).
- `exu.EXPERIMENTAL` lists the functions that have not been tested in game yet. Their
  descriptions in `Definitions/ExtraUtils.lua` start with "Experimental:".
- Engine addresses are chosen per game executable when EXU loads, so one `exu.dll` can
  support more than one game build (#199). 2.2.301 is still the only supported build.

## 1.3.5 - 2026-11-23

- New: `DisplayMessage` with colours from `exu.CHAT_COLOR` (#177); `GetCurDate`,
  `GetCurTime`, `GetTimeDiff`, `GetUnitMessage` and `exu.UNIT_MESSAGE` (#176);
  `IsPortable` and `SetPortable` (#178); `EnableSatellite`, `DisableSatellite` and
  `ResetSatellite` (#179); `SetAIMapBorder` and `GetAIMapBorder` (#180).
- Fix: `GetSatState` reported the satellite state the wrong way round (#181).

## 1.3.4 - 2026-11-23

- Getters that return `nil` for a missing component (`GetMass`, `GetRadarPeriod`,
  `GetRadarRange`, `GetVelocJam`) take an optional default to return instead (#175).
- Weapons: `FireWeapons`, `FireSpecialWeapon`, `CeaseFire`, `SetWeaponEnabled`,
  `GetWeaponEnabled`, `IsSpecialActive` and `GetHardpoint` (#168).
- Network identity: `GetNetworkID`, `GetHandleFromNetworkID`, `GetOwnerID`, `AllPlayers`,
  `IsDeathmatch`, `GetNetGameOptions`, `GetStartLocation` and `SetStartLocation` (#169).
- Producers: `CancelBuild`, `FinishBuild`, `GetBuildTimeLeft`, `SetBuildTimeLeft`,
  `GetBuildingOdf`, scrap hold, and the current command's `GetCurrentWhen`,
  `GetCurrentWhere` and `GetCurrentParam` (#170).
- Lightning, lava and glare (#171).
- Messages, eject and hop-out sounds, person eject ratio, `MakeScrapField`, satellite
  activation, unit voice messages, and saved settings (`GetSetting*`, `SaveSetting*`,
  `DeleteSetting`) (#172).
- Mission paths: `AddPathPoint`, `RemovePathPoint`, `BuildPath`, `RemovePath` and
  `AllPaths` (#173).
- `FileExists` checks for a game file without logging an error (#174).
- AI and pathing: `GetAiState` and `GetAiPath` (#161); `FindPath`, `IsPathReachable`,
  `GetPathCell`, `GetPathRegion` and `GetAiGridCell` (#162).
- `GetHardpointTransform` and `GetBoneTransform` (#160).
- Fix: `SetChatOnEnter` now takes effect (#167).
- Every function in `Definitions/ExtraUtils.lua` has an example call (#164).

## 1.3.3 - 2026-11-13

- `SetPlayerInputs` and `ClearPlayerInputs` drive the local player's controls from a
  script (#149). The player control mask also works in network sessions (#150).
- `IsPowered` for gun, comm and shield towers (#151).
- Lua callbacks `TargetChanged`, `PreGetIn` and `PrePickupPowerup` (#152).
- `SetLaserSightMode` and `GetLaserSightMode` (#153); `AllowRallyPoints` for co-op (#154).
- Plants are hidden from the radar and map, show no hit marker and cannot be targeted
  (#155). `[PlantClass] collisionExplosion` adds a bump effect (#156).
- Fixes for Lua-facing calls found in a bug audit (#158).

## 1.3.2 - 2026-11-08

- Native radar: `SetRadarPresentation`, `SetRadarTerrain`, `SetRadarMesh`, `GetRadarLayout`
  and `IsRadarMeshDrawing`; construction previews with `SetConstructionHologramEnabled`;
  `RaycastObjectSurface` (#140, #144, #146).
- BZ2-style command interface and target presentation, `SetBz2HudPresentationEnabled`
  (#141, #145). A HUD group hides the stock pilots readout (#143).
- AI: `SetLegacyTankAiEnabled` and `SetLegacyTankAiMode` (#137, #138);
  `SetFollowEngageEnabled`, `SetDefendRefreshEnabled` and `SetAiHold` (#139).
  `SetBomberAiRangeEnabled` is deprecated.
- `exu.animation.GetTargetTransform` (#136).
- Craft damage resistance works without OpenShim (#132), and so do the liveness probe and
  the overlay font (#133).
- Fixes: the sun is only changed while it is a live light (#127); material groups and
  material and font references are kept balanced (#129, #130); skies a script enabled are
  turned off when EXU shuts down (#134); per-frame `ShowOverlay` logging is throttled
  (#135); flash suppression and plant hooks keep working beside OpenShim (#147); EXU uses
  the main viewport rather than the last one drawn (#148); radar terrain sampling reuses
  its buffers (#142).

## 1.3.1 - 2026-10-27

- First-person and pilot animation: the `exu.fps` and `exu.animation` tables, pilot state
  inspection and overrides, cross-fades and a first-person death view (#73-#82, #90, #92),
  cockpit-entity targets (#93) and looping long person clips (#98).
- Effects: BZ2-style muzzle flashes (`exu.flash`, #97, #119, #120, #123), shell casings
  (`exu.casing`, #94), skinned gibs without OpenShim (`exu.gibs`, #105), cockpit glass
  (#95), point lights (`CreatePointLight`, #117), sky clear colour (#118), surface
  materials (`SetSurfaceMaterial` and related calls), reactive chunks and explosion events
  (#121, #122).
- Particles: `ParseResourceScript` and `HasParticleTemplate` (#85).
- HUD: native HUD layout controls (#86, #88), damage and overheat flash control (#91),
  Betty's ammo warning (`SetUserAmmoWarning`, #106), and the loading mod's overlay font
  (#103).
- Music: native soundtrack playback and fades (#87).
- Co-op: `AdoptObject`, `IsObjectiveOn` (#107, #108), `GetReticleHit`,
  `IsTextEntryActive`, `IsAllyPromptOpen` (#109), kill notices and scoreboard stats (#110),
  network diagnostics (#111, #112) and `SetChatOnEnter` (#128).
- Player and vehicle control: `SetPlayerControlMask` (#113) and `ClaimVehicleControl`
  (#114).
- Plants (`SetPlant`, #104), path-grid footprints for ODF-flagged buildings (#96), and
  per-craft damage resistance (`SetUnitDamageMultiplier`).
- Camera, production and placement: `WorldToScreen`, `IsPointInView`,
  `IsTerrainBuildable` and build events; console commands and variables
  (`RegisterConsoleCommand`, `RegisterConsoleVariable` and related calls); and
  `GetPlayerSteam64` (#124). `GetClock` and `GetClockMs` (#115).
- Hardening from the 2026-09-27 audit continued: engine addresses come from `exu.json`,
  Lua calls are guarded against native faults, and large source files were split
  (#66-#72). Scanner reads and material lookups are bounds-checked (#101, #116).

## 1.3.0 - 2026-09-27

New for mission scripts:

- Static geometry: build mission-scoped static geometry for large numbers of props
  (#27, #29).
- Particles: attach particle systems to the camera, objects or skeleton bones, and tune
  emitters and affectors live (#20, #22, #24).
- Weather: light and heavy rain, dust and mist profiles with a reusable controller,
  `exu_weather` (#24, #28).
- Optional render-effect requests to OpenShim (SSAO, depth haze, soft particles) when
  OpenShim provides them (#25).

Stability and safety (from the 2026-09-27 code audit, #37-#64):

- Dead or recycled unit handles are rejected instead of reading freed objects.
- Every fixed-address patch checks the game's original bytes first, and EXU refuses to
  patch or call into an unrecognised game build.
- Mission state (patches, overlays, particles, fog, culling, command replacements) is
  reset when a mission ends, so nothing leaks into the next mission.
- Several crash fixes in AI task inspection, ordnance, storage and overlays.

Behaviour changes:

- `SaveGame` keeps mission saves intact, writes binary saves when the game runs with
  `-binarysave`, and only writes files inside the game's Save folder.
- Turbo, infinite ammo and scrap, and ordnance velocity work in multiplayer. Each machine
  applies them locally, so every player's script must make the same call.
- `SetOverlayColor`, `SetOverlayMetricsMode` and `SetOverlayMaterial` work on text areas
  and panels.
- `GetGameKey` reports a key as held only while it is held and the game window has focus.
- `DrawLine`, `DrawBox` and `ClearVisuals` are placeholders that draw nothing yet.

Also: Linux/Proton installers and host-side CI (#18).
