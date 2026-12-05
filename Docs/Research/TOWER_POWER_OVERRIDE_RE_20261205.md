# Tower power override (exu.TogglePower) — RE note, 2026-12-05

Build: released GOG 2.2.301 (SHA256 8D71F56C...). Decompile citations are from
`Battlezone_Source/BZ1/Redux/openshim_re_corpus/bzr_gog_best_effort/ghidrecomp/.../decomps/`;
the three routines' bytes and the xref count were rechecked in the GOG exe with Ghidra.
Request: GrizzlyOne95/Battlezone98Redux_Shim#1116.

## Refresh routines

All three store `field = FindPowerSource(this+0x108, team=this+0x174, field)`
(`FUN_005ca740`, cdecl, caller `add esp,0xC`) and run the stock transitions
when the stored value changes between zero and non-zero.

| Class | Refresh | Field | Call site | Transitions |
|---|---|---|---|---|
| GunTower (`turret`) | `FUN_005f0750` | +0x2C0 | 0x005F0782 | lights on `FUN_005ca920` / off `FUN_005ca980` |
| CommTower | `FUN_0049bae0` | +0x238 | 0x0049BB2F | +0x198 = +0x23C radar range or 0; lights; local team count +0x1178 via `FUN_0049b7a0` / `FUN_0049b7f0`, then `FUN_0047c500` / `FUN_00417c60` |
| ShieldTower | `FUN_005d0cc0` | +0x238 | 0x005D0D0F | lights |

- `FUN_0049bae0` / `FUN_005d0cc0` skip the search and store 0 when
  `*(*(this+0xF4)+0x14) & 0x200` (root node flag). The override does not apply
  in that state (limitation).
- `FUN_005ca740` lines 24-34: if `prev` resolves (`FUN_00462630`) and is within
  its class `+0x160` range of `pos`, it returns `prev`; else lines 36-62 walk the
  power-plant list `DAT_025cce7c` and return the first in-range team plant handle
  (`FUN_00477590`), else 0 (line 66).
- Ghidra: exactly three code xrefs to 0x005CA740 (the sites above).

## Readers of the fields

- +0x2C0: `FUN_005f06b0` and GunTower Simulate `FUN_005f0d90` (lines 86-91) only test `!= 0`.
- +0x238: ShieldTower Simulate `FUN_005d0d80` only tests `!= 0`. CommTower team
  add/remove `FUN_0049ba40` / `FUN_0049ba90` resolve it with `FUN_00462630` and null-check.
- `FUN_00462630` returns 0 for dead objects or flag 0x200.
- The other +0x238/+0x2C0 hits in the corpus (`FUN_0054b010`, `FUN_005233b0`, `FUN_004ee8xx`) are other classes.

## Forced-true value

There is no safe fake sentinel: a non-zero value is resolved by the CommTower
add/remove paths and by FindPowerSource's `prev` path. The override returns the
tower's own handle: a live object, so every resolve yields a real object, and
the `!= 0` readers see powered. On release, the filter replaces a leftover self
`prev` with 0 so the stock search cannot keep returning the tower itself.

## Implementation

`src/Patches/TowerPower.cpp` retargets the three `call rel32` sites (5-byte
preimages, fail closed) to a cdecl filter; no stolen bytes or naked asm. Off →
0, on → own handle, released → stock search. Stock transitions run unchanged.

## OpenShim

No OpenShim hook at these sites or at 0x005CA740. `team_filter_mines.cpp`
replaces ShieldTower::Simulate through the vtable and calls the stock refresh
0x005D0CC0 (`scripts/patches.json` "ShieldTowerPowerUpdate"), so it passes
through the patched call site and stays compatible.

## Limitations

- Lua close / mission reset while forced on: a self handle is swapped for a
  real in-range plant; with none in range it is left (writing 0 would skip the
  off transition and unbalance the comm tower team count +0x1178).
- A save made while forced on, loaded without EXU, may keep the tower powered.
- Whenever the sites are installed, the filter replaces a `prev` that resolves
  to the tower itself with 0, so a leftover self handle (from the case above, or
  from a save made while forced on and loaded with EXU) clears on the next
  refresh. `exu.TogglePower(h, nil)` installs the sites, so after such a load it
  releases the tower without a prior true/false call.
