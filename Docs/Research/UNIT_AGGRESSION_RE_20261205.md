# Per-unit AI difficulty (exu.SetUnitAggression) RE - 2026-12-05

Issue: GrizzlyOne95/Battlezone98Redux_Shim#1114. Build: released GOG 2.2.301
(`battlezone98redux.exe`, bzr-ghidra). BZ 1.5 references are the PDB decompile in
`Battlezone_Source/BZ1/1.5/functions`.

## Where difficulty is consumed

The 1.5 PDB decompile reads `difficultySetting` in only three gameplay places:

| 1.5 function | Use | Per unit? |
| --- | --- | --- |
| `UnitTask::Execute` 0x0046D84D | `this->skill = (!Net_IsNetGame() && team != userTeamNumber) ? difficultySetting : 4.0` every tick | yes, `UnitTask::skill` |
| `GameObject::AdjustDamageValues` 0x004958C5 | damage multiplier by victim/attacker friendship, difficulty <= 1 only | no (global) |
| `AdjustedScrapCost` 0x004991BA | build cost | no (global) |

Redux keeps the same shape: `FUN_006002a0` (GotoTask vtable slot 7, OpenShim
`patches.json` "UnitTask::Execute 0x006002A0") stores `local_8[0x26]` = task+0x98
from `DAT_025cfa1c` (EXU `PlayOption.difficulty`) or 4.0, then runs the state.
`UnitTaskLayout` (`src/Game/GameObjectInternal.h`) already names +0x98 `skill`.

Only Execute and the constructor (1.5 `UnitTask::UnitTask` 0x0046B243, `skill = 0.0`)
write `skill` in the 1.5 decompile, so writing the field from Lua would be lost on
the next tick. That is why this feature filters the store instead.

## Consumers of skill (task+0x98), Redux

- `FUN_006057e0` (DoStand; 1.5 `UnitTask::DoStand` 0x0046E668):
  `skill >= 4` adds `FUN_005fd5f0` ordnance evasion; target lead vector scaled by
  `skill*0.5 - 0.5` (`FUN_004462d0` on task+0xE4); `skill < 4` adds gradient-noise
  pitch/turn wobble of amplitude `0.1 - skill*0.025`.
- `FUN_00605f70` (DoBlast; 1.5 `UnitTask::DoBlast` 0x0046E9C9): lead `skill*0.5-0.5`;
  `skill >= 2` random evasion `FUN_005fdf60` within 10 s of the last hit (`FUN_0046d040`);
  `skill >= 3` line-of-fire evasion `FUN_005fd330`; `skill >= 4` ordnance evasion;
  `skill < 4` wobble amplitude `0.2 - skill*0.05`.
- `FUN_005fd5f0` (ordnance evasion) is also called from `FUN_00601cf0`, `FUN_00602420`,
  `FUN_00606980`, `FUN_00607520` (go-to/heading/flee/sit family; 1.5 GotoForce,
  GoHeading, DoFlee, DoSit gate it on `skill >= 4`). Those four Redux gates were not
  re-read: UNVERIFIED beyond the call graph.
- Special defensive weapons `0x00605350`/`0x00605560` are off below effective
  difficulty 3 (`Redux/battlezone-redux-cleaned-agent-read/ai-and-commands.md`,
  "Shared UnitTask and attack contracts"; not re-read here).

## Hook

`UnitAggression.SkillStore` 0x00600307 in `exu.json`:

```
006002FF  8B 4D FC                 mov   ecx, [ebp-4]      ; task
00600302  F3 0F 10 45 F0           movss xmm0, [ebp-10h]   ; stock skill
00600307  F3 0F 11 81 98 00 00 00  movss [ecx+98h], xmm0   ; replaced: call thunk + 3 NOP
0060030F  8B 55 FC                 mov   edx, [ebp-4]
00600316  E8 15 EA FF FF           call  FUN_005fed30
```

The thunk runs the stolen store, then writes the override for `task->me` (+0x10) if
its handle has one. Branches in the prologue land on 0x006002F2 and 0x006002FF,
none inside the patched bytes. No XMM register is live after the store (the next
read is past the `FUN_005fed30` call). The pattern qualifies uniquely
(`qualify_bzr_build.py --catalog`: MATCH). No OpenShim patch touches 0x006002A0..
0x0060031A (grep of `src/patches` and `scripts/patches.json`). The site installs
on the first `SetUnitAggression` and fails closed on a preimage mismatch.

## Knobs dropped

- `engageRange`, `weaponRangeMin`, `retargetPeriod`: already per unit via
  `exu.SetAiUnitTuning` (OpenShim `ai_odf_tuning.cpp` CalcRange/DoSubTask hooks). A
  second EXU path would hook the same sites.
- Fire cadence: no per-unit cadence field found; the fire decision `0x00604130`
  is not difficulty-gated except through the defensive-weapon branches above.
- Damage scaling and scrap cost: global, not per-unit (table above).

## Notes

- Stock gives the player's team and every multiplayer AI skill 4; an override wins
  over both. The override is local, so in MP every peer must set the same value.
- `PlayOption.difficulty` is read by `cvtsi2ss` as a 32-bit int at 0x006002E3.
