# AI gunnery: aim controller and lead bracketing (`exu_aim`)

`Workshop/exu_aim.lua` makes an AI hover tank aim and fire its own shots, in Lua,
on calls EXU already has. It adds no native code.

Status: **prototype**. Host checks pass against a model; nothing here has run in
the game yet. See [What still needs the game](#what-still-needs-the-game).

```lua
local exu = require("exu")
local Aim = require("exu_aim")

local gunner = Aim.New(exu, GetHandle("enemy_tank"), { difficulty = "normal" })

function Update(dt)
    gunner:SetTarget(GetPlayerHandle())
    gunner:Update(dt, { throttle = 0.3 })   -- movement passes through
end
```

`examples/AiGunner.lua` is the same as a complete mission snippet.

## What it uses

| Call | Use |
|---|---|
| `exu.ClaimVehicleControl`, `SetVehicleControls`, `ReleaseVehicleControl` | steer, pitch and fire the tank; release hands it back to stock AI |
| `exu.ComputeFiringSolution` | aim direction and flight time for each shot |
| `exu.HasLineOfSight` | hold fire behind terrain or objects (rate-limited, 4 a second) |
| `exu.GetWeaponMuzzlePosition` | shot origin; falls back to the tank's position |
| stock `GetTransform`, `GetPosition`, `GetVelocity`, `GetCurAmmo`, ODF reads | craft axes, target motion, shot counting, shot speed |

Vehicle control is single player only and hovercraft only (tanks, fighters,
rocket tanks). The weapons fire along the hull, so the craft itself turns and
pitches onto the aim point.

## Layers

Each layer works on its own.

**`Aim.NewController(opts)`** steers and pitches a craft onto a direction.
`controller:Step(dt, frame, dir)` returns `steer, pitch, yawError, pitchError`.
Yaw is a PD loop on the error, plus a feed-forward of the aim point's own
angular rate (so a moving aim point is tracked without lag) and a small integral
that only runs within 0.1 rad of the aim point. Pitch integrates its error into
the command (`pitchHold`, default on): in the game the hover stabiliser holds the
nose at an angle set by the pitch input, about 15° up at full input, so a PD loop
leaves the nose short of a raised target. Rates come from how far the nose moved
since the last step, so no angular-velocity sign convention is assumed.

`pitchSign` defaults to `1` (live: positive pitch raises the nose). When
`steerSign` is not given, it is learned from how the turn rate changes after a
command has held its sign for 0.15 s, so a craft still turning when it is claimed
does not teach it the wrong sign. A wrong steer sign holds the nose pointing away
from the aim point; more than `trapAngle` (2.4 rad) of yaw error for `trapTime`
(1.5 s) flips the sign (`controller.flips` counts it).

**`Aim.NewBracket(opts)`** picks the lead multiplier `k` for each shot. `k` scales
only the target's motion across the line of fire; motion toward or away from the
shooter is always led exactly. `bracket:Observe(t, lateralSpeed)` tracks
direction changes; `bracket:Choose(t, lateralSpeed, flightTime)` returns `k, mode`;
`bracket:OnShot()` advances the pattern.

| Mode | When | k |
|---|---|---|
| `hesitate` | slower than `moveSpeed` (3 m/s) across the line | 1 |
| `commit` | one direction longer than `commitTime` (2.5 s) or 1.6 Ã— its usual leg | 1 |
| `lead` | its rhythm says it will not reverse before the shot lands, or (no rhythm yet) the shot is faster than `bracketMinFlight` (0.8 s) | 1 |
| `predict` | a regular rhythm says it reverses mid-flight | `(2Â·untilReversal âˆ’ flight) / flight`, clamped to Â±1 |
| `bracket` | it may reverse mid-flight | `pattern`, default `1.5, 0.25` alternating |

`predict` needs two observed intervals and a spread within half the mean leg.

**`Aim.NewTracker(delay)`** is the reaction delay: the gunner sees the target's
velocity `delay` seconds late and extrapolates position from it, so a delay costs
little against a steady target and a lot against a reversal.

**`Aim.New(exu, handle, opts)`** is the game adapter. Options:

| Option | Default | |
|---|---|---|
| `difficulty` | `"normal"` | a preset name or a table of the fields below |
| `shotSpeed` | from ODF | m/s. Read from `[WeaponClass] ordName` then `[OrdnanceClass] shotSpeed` of the slot's weapon; `Update` returns `false, "unknown shot speed"` if neither works |
| `gravity`, `highArc` | 0, false | for lobbed ordnance |
| `inheritVelocity` | 0 | fraction of the shooter's velocity a shot keeps; 1 aims on relative velocity |
| `slot` | 0 | hardpoint for the muzzle position and ODF read |
| `weaponMask` | unchanged | passed to `SetVehicleControls` |
| `targetRadius` | 3 m | the fire test's target size |
| `maxRange` | 400 m | no fire beyond |
| `checkLineOfSight` | true | |
| `hold` | false | aim without firing |
| `controller`, `bracket` | | option tables for the layers; `bracket = false` turns bracketing off |

`gunner:Update(dt, move)` returns `true` while driving, or `false, reason`
(`"no target"`, `"gunner dead"`, a claim refusal). With no live target it releases
the tank to stock AI and claims it again when a target returns. `gunner:Stop()`
releases it; call it before saving, since claims are not saved. `gunner.stats`
counts updates, updates on target, firing updates, shots and shots per mode.

It fires when the aim error is inside the target's angular size times
`fireSlack`, the target is within range and the line of sight is not blocked. A
`nil` line-of-sight result (unsupported build) does not block fire.

## Difficulty

| Preset | Reaction delay | Aim error | Lead noise | Max steer | Fire slack | Bracket |
|---|---|---|---|---|---|---|
| `easy` | 0.60 s | 0.050 rad | Â±0.35 | 0.6 | 2.0 | off |
| `normal` | 0.35 s | 0.025 rad | Â±0.20 | 0.8 | 1.5 | on |
| `hard` | 0.20 s | 0.012 rad | Â±0.10 | 1.0 | 1.2 | on |
| `ace` | 0.10 s | 0.004 rad | 0 | 1.0 | 1.0 | on |

Aim error wanders smoothly to a new random offset every `errorPeriod` seconds.
These numbers are starting points; they need tuning in the game.

## Host checks

`tests/host/aim_test.lua` (run by `tests/linux/run.sh`; `EXU_AIM_VERBOSE=1` prints
figures) checks the pieces and then drives the whole gunner against a fake `exu`
and a hovercraft model: turn rate 1.6 rad/s at full steer (the live check's ~93Â°
in one second), a 0.2 s response and one update of input lag, a nose angle that
follows the pitch input (0.26 rad at full), straight shots and a 2.5 m sphere
target at 160 m. It also replays the first live run's two failures: a gunner
claimed while already turning (it used to learn the wrong steer sign and sit
facing away), and a target 10° up (the nose stopped short and it never fired).

In that model, at 30 updates a second:

- a 60Â° swing settles within 1Â° in about 1.2 s with under 1Â° overshoot; a 10Â°
  correction in about 0.8 s; with steering reversed, it learns the sign and settles
  in about 1.9 s;
- a steady strafer at 12 m/s, 100 m/s shots: 88% of shots hit with a true lead;
- 1.3 s legs, 100 m/s shots (1.6 s flight): true lead 0%, bracketing 12%,
  bracketing with prediction 61%;
- 0.8 to 2.0 s random legs: true lead 0%, bracketing 20%;
- 300 m/s shots, 1.3 s legs: true lead 50%, bracketing 94%.

These rank strategies inside the model. They are not in-game hit rates: real
hover physics, turret-less aim cones, terrain and shot spread will all differ.

## What still needs the game

- **Pitch.** `HoverCraft::Simulate` (`0x004EE6E0`) sets `craft->weaponPitch`
  (`+0x280`) to `inputs.pitch * 0.5` rad every frame, and
  `Wingman::UpdateWeaponAim` (`0x004EB590`) tilts every weapon barrel by that
  angle relative to the hull. Driving `inputs.pitch` with a hull-pitch
  integrator (`pitchHold`) tilted the barrels ~3× too high (`0/25` hits at
  120 m on a stationary tank). Setting `inputs.pitch = pitchErr / 0.5` directly
  (`weaponPitchScale = 0.5`, default) and measuring off-axis error against the
  tilted barrel lifted the 120 m stationary hit rate to `21/25 (84%)`.
- **Steering signs and turn rate.** Redux hovercraft always use `steerSign = -1`
  (positive steer turns left); `Aim.New` now defaults to `-1` in live sessions
  (`opts.env == nil`) while keeping sign learning when `steerSign` is unset on
  standalone controllers or test mocks.
- **Range in `ai_aim_live.lua`.** `svtank`'s `gatstab` (`rocket.odf`) has
  `shotSpeed = 150`, `lifeSpan = 1.0` (`maxReach = 150 m`), and stock `Attack`
  closes to ~72 m while the stationary `exu_aim` gunner stays at `AimRange`.
- **Settling from Lua.** Commands apply at the next native AI update. If the aim
  does not settle fast enough at the game's update rate, a native aim input (an
  aim point applied inside the vehicle control hook) is the next step.
- **Shot inheritance.** Whether Redux shots keep the shooter's velocity decides
  `inheritVelocity`; the default 0 assumes they do not.
- **The ODF shot-speed read.** Key names follow BZ1 ODFs; check the logged value.
- **The recorder.** Hit and hurt credit rely on `GetWhoShotMe`, keys on
  `exu.GetGameKey`, and the implied lead on the weapon's ODF shot speed; none of
  these has been read in a live recording yet.
- **Strafe, throttle and jump commands.** Only `steer` is live-qualified; the
  habit driver also sends `strafe`, `throttle`, `jump` and `weaponMask`.

### In-game comparison

`tests/runtime/ai_aim_live.lua` runs it. Install it as `addon/lcbench/lcbench.lua`
with `ExuDllPath` and `ExuAimPath` prepended, following the live-test rules in
OpenShim's `AGENTS.md` (take `bzr_livetest.lock`, use `BZRHarness.ps1`, back up and
hash-restore replaced files). Single player.

It builds an `svtank` gunner and an `avtank` strafer 150 m apart near the player,
on the most level pair of spots it finds (logged as `geometry rise=`). The strafer is driven by vehicle control: it faces the gunner, holds range
and strafes with 0.8 to 2.0 s legs (`AimLegs = 1.3` for a fixed rhythm), and never
fires. Four 45 s phases: stock AI with an `Attack` order, then the gunner at
`normal`, `hard` and `ace`. Each phase resets positions, refills ammo and keeps the
strafer at full health. Each ends with a `[EXUAIM] RESULT` line in `BZLogger.txt`:
shots, hits, rate, the share of updates on target, mean aim error (total, yaw and
pitch), signs and steer-sign flips, Lua time per update and shots per mode.

Read it as:

1. `rate` for `exu_*` against `stock`: the main question.
2. `onTarget` and `meanOff`: if the gunner rarely gets on target (say under 0.3
   with `meanOff` above a few degrees), the aim is not settling from Lua. That is
   the case for a native aim input.
3. `steerSign` / `pitchSign` of `-1`: those axes run opposite to the assumption.
   Set them in `controller` options to skip learning. `flips` above 0 means the
   learned steer sign was wrong and the trap check corrected it.
4. `meanPitch` well above `meanYaw`: the target sits higher than the nose can
   reach (check `geometry rise=`).
5. `shotSpeed` in the phase start line: it should match the weapon's ordnance.

The stock AI moves while it attacks and the gunner stands still, so stock gets a
different firing position; also run it with `AimLegs = 1.3` and with a fast
weapon to see where bracketing stops helping.

## Recording how a player fights (`exu_mocap`)

`Workshop/exu_mocap.lua` records the local player's tank ten times a second and
on every event, as `[MOCAP] kind key=value ...;` lines in `BZLogger.txt`
(`examples/MocapProbe.lua`). It is read-only and works in single player and
multiplayer.

| Record | What it holds |
| --- | --- |
| `begin` / `end` | session label, version, sample rate, craft ODF, weapon ODFs, the keys watched; totals |
| `s` (sample) | time, position, height above ground, velocity forward / right / up of the craft, yaw and pitch rate, nose pitch, health, ammo, weapon mask, deployed, keys held; and for the target (UI target, else nearest enemy): range, bearing, elevation, its speed across and along the line of fire, line of sight, its health |
| `shot` | weapon mask, ammo used, range, angle off the target, the weapon and its shot speed, the lead multiplier `k` the nose implies and how far the nose was from that lead (`kres`) |
| `hit` / `hurt` | damage dealt to the target by the player / taken, and by whom |
| `jump` / `land` | whether the target was out of sight at take-off; time in the air |
| `reverse` | the player's strafe changing direction across the line of fire: leg length, range, time since last hurt |
| `weapon` / `target` / `kill` / `craft` | weapon mask changes, target changes, kills, ejecting or a new craft |

It cannot see the stick and mouse values themselves: vehicle control's
telemetry refuses the local player, so steering shows as yaw rate and throttle
and strafe as velocity, and a key rebound away from the watched list is missed.
Exact inputs would need a read-only native getter for the player.

`tools/mocap_profile.py BZLogger.txt -o habitprof.lua` turns one or more logs
into a profile (a Lua table; `--json` for JSON): the range band held, throttle
when far and near, how much and how hard it strafes, strafe leg lengths, the
chance of reversing within 0.8 s of being hit, jumps a minute and the share made
with the target out of sight, time in the air, the aim error it fires at, the
lead pattern (the middle half of the `k` values that fit a lead), and the weapon
used most at each range band (0, 75, 150, 250 m). Only samples with a target
within 400 m count (`--combat-range`).

## Enemy tanks that fight like the recording (`exu_habit`)

`Workshop/exu_habit.lua` drives AI tanks from a profile, with aiming and firing
done by `exu_aim` (`examples/HabitCommander.lua`):

```lua
local Habit = require("exu_habit")
local commander = Habit.Commander(exu, require("habitprof"), { difficulty = "normal" })
commander:Add(GetHandle("enemy_tank_1"))
function Update(dt) commander:Update(dt) end
function Save() commander:Stop() end   -- claims are not saved
```

Each tank holds a range inside the profile's band, closing in or backing off at
the recorded throttle; strafes in legs drawn from the recorded leg lengths, with
its own rhythm so tanks do not move in step; reverses when hit at the recorded
rate; jumps mostly when the target is out of sight (line of sight checked four
times a second); picks the weapon mask for the range; and leads with the
recorded pattern, firing inside the recorded aim error (at least 0.01 rad). The
difficulty setting still adds the reaction delay and aim error from the table
above. A commander drops tanks that die and hands every tank back to stock AI
on `Stop()`. Without a recorded profile, `Habit.DEFAULT_PROFILE` is used; its
values are guesses, not a recording.

Host checks: `tests/host/mocap_habit_test.lua` has a scripted player fight a
strafing tank and checks the records against the script (lead k = 1.5 comes back
as 1.5, every shot, jump behind cover, weapon switch, reversals), then checks the
driver against a profile, and `tools/test_mocap_profile.py` checks the profile
tool. `tests/linux/run.sh` runs the whole chain: recorder log, profile tool,
the profile driving a tank.

### In-game steps for the recorder and the commander

1. Load `examples/MocapProbe.lua` in an instant action map with a few enemy
   tanks and fight normally for five minutes or more: strafe, jump over cover,
   switch weapons.
2. Run `python tools/mocap_profile.py BZLogger.txt -o habitprof.lua` and read the
   profile: the range band, legs, lead pattern and weapons should look like how
   you fought.
3. Put `habitprof.lua` next to a mission running `examples/HabitCommander.lua`
   with two enemy tanks named `enemy_tank_1` and `enemy_tank_2`, and fight them.
   Note whether they keep range, strafe, reverse when hit, jump at cover and
   switch weapons, and how often they hit you compared with stock AI.

## Next steps

Holding fire until lined up, strafing, jumping over cover and choosing weapons
by range are built (`exu_habit`). Still open: a native read-only getter for the
player's own stick inputs, which would make recordings exact; and tuning the
habit driver once it has run against real recordings.
