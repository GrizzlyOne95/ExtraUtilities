# Unit performance, RED Field and Phantom VIR from script

Idea by GoombaBZ, who added the same three to BZX. The Redux code behind each was found separately.

```lua
exu.SetUnitPerformance(h, 0.5)   -- half speed, acceleration and turn rate
exu.SetUnitPerformance(h, 1)     -- back to normal
exu.SetRedField(h, true)         -- off enemy radar, no weapon needed
exu.SetPhantomVir(h, true)       -- not drawn, image and thermal missiles cannot lock it
```

`GetUnitPerformance`, `IsRedFieldActive` and `IsPhantomVirActive` read the state back. Checked against GOG Redux 2.2.301 only; on any other build the setters return false.

A slow area, called from `Update`:

```lua
for h in AllCraft() do
    exu.SetUnitPerformance(h, IsInsideArea("magnet_sea", h) and 0.5 or 1)
end
```

## Unit performance

On every simulation step a moving unit multiplies its ODF speeds, accelerations and turn rates by a factor from its health: 1 at half health or more, down to 0.5 just before it dies. The game does not store the factor, so there is no field to write. EXU multiplies it as each unit asks for it.

- **Persists.** Damage, repair and rearming do not reset the multiplier. The low-health slowdown still applies on top, unless OpenShim's `NoDamageSlowdown` is on.
- **Back to normal:** pass 1. EXU also drops every multiplier when the mission ends.
- **Save and load:** not saved. Set it again after a load.
- **Range 0.1 to 4**, otherwise an argument error. Turn damping is one of the scaled values, and the engine's step becomes unstable once ODF `alphaDamp` × multiplier × step time reaches 2. The highest stock `alphaDamp` on a vehicle is 5, so 4 is safe down to 10 frames per second. A mod vehicle with a higher `alphaDamp` can start to shake sooner. At 0 a producer or walker could not brake or stay upright.
- **Works on:** all hovercraft (tanks, scouts, scavengers, tugs, APCs, minelayers, turret tanks, howitzers, SAVs), recyclers, factories, armories and constructors, walkers, and gun towers (turn and tracking speed only). On hovercraft it scales jumping too.
- **Returns false for:** pilots, buildings and everything else that does not use the factor. OpenShim's tracked vehicles compute their own movement and ignore it.

## RED Field and Phantom VIR

Both weapons only set bits in the flags word of the unit's root model node, and charge ammo while the bits are on. EXU writes the same bits, on vehicles only.

- **Needs no weapon,** costs no ammo and plays no sound. It lasts until the script switches it off or the unit dies.
- **A unit that carries the weapon** keeps control of that effect: the item switches it off on every step it is not triggered. The setter returns false there and changes nothing. If a unit picks up the weapon while the script's effect is on, the item ends the effect.
- **Both at once** works, and either can go off without ending the other. (With the two stock items, switching the VIR ends part of the RED Field.) Stock `Hide()` is kept as well.
- **OpenShim's `cloak` item** is a Phantom VIR to the engine, so `SetPhantomVir` returns false on a unit that carries one. `SetRedField` works, but the item clears it when it switches off.
- **Save and load:** treat it as not saved, and set it again after a load.
- Pilots are left out: the engine uses the same hidden bit for a pilot's death.

## Network games

EXU sends nothing. Call each setter on every machine at the same point of the mission.

- **Performance:** the owner's machine decides where a unit goes. If only the owner has the multiplier, other players see the unit jerk; if only the others have it, the unit does not speed up.
- **RED and VIR:** the game itself sends these flags with a vehicle's regular update, so other machines follow the owner, and a call made only on a machine that does not own the unit is undone by the next update. Walkers and gun towers send only part of them, which is why the call belongs on every machine.

## Implementation

`src/Patches/UnitPerformance.cpp` redirects the ten calls to the engine's `HealthPerformance` (0x004E9610) in the hovercraft, producer, SAV, turret craft, turret tank and walker simulation. Only the call's four offset bytes change. The function itself is not touched, because OpenShim checks and patches its bytes. Each site is compared with the expected instructions first, and the place where the caller keeps the unit is read from them (`UnitPerformanceCore.h`). The hooks go in on the first call with a multiplier other than 1, all or none, and come out when the Lua state closes. The torpedo's call is left alone.

`src/Game/UnitEffects.cpp` patches no code. The flag rules are in `StealthFlagsCore.h`.

Host tests: `unit_performance_tests.cpp`, `stealth_flags_tests.cpp`. In-game check: `tests/runtime/unit_effects_check.lua`. **Not yet run in the game.**
