# Under-construction query (issue Battlezone98Redux_Shim#1115)

Offline RE only; no live test yet.

## Finding: no GameObject exists mid-build

PROVEN in both the 1.5 PDB corpus and the shipping 2.2.301 executable
(Ghidra `/battlezone98redux.exe-007c64`):

- 1.5 `Producer::UpdateBuild` 004ab2b0
  (`BZ1/1.5/functions/004a/004ab2b0_Producer_UpdateBuild.c`): subtracts dt from
  `buildDoneTime`; while it is >= 0 it only transforms the build class's
  bounding sphere by the construction matrix and calls
  `ConstructionBlob::AddBlob(&constructionBlob, sphere, Min(buildDoneTime / buildClass->buildTime, 1))`;
  otherwise it calls virtual FinishBuild.
- 1.5 `Producer::FinishBuild` 004ab3f5: calls `GameObjectClass::Build(buildClass, matrix, team, ...)`,
  i.e. the object is created here.
- 2.2.301 UpdateBuild 0x5AEE30: same shape, `+0x304 -= dt`, blob fraction
  `+0x304 / *(+0x300 + 0x54)` clamped to 1, passed to 0x49C0A0, which only appends
  {sphere, fraction} to a render list (the AddBlob counterpart). Else vtable +0xA8
  (FinishBuild 0x5AF160, Armory 0x4732C0), which returns the created object
  (already relied on by `exu.FinishBuild`).

So before FinishBuild there is only a transient ConstructionBlob sphere, no
handle. `exu.IsUnderConstruction(h)` / `GetConstructionProgress(h)` on the
future object are impossible.

## API

- `exu.IsUnderConstruction(producer)`: true when the engine is advancing the
  producer's build this frame. Gate copied from Simulate 0x5AC580: deploy state
  `+0x228 == 2` and IsBusy 0x4723D0 (buildClass `+0x300` set).
- `exu.GetActiveConstructions()`: walks the 0x1000-slot object arena and returns
  `{producer, odf, position, team, timeLeft, progress}` per active build.
  `progress = 1 - clamp(timeLeft / buildTime, 0, 1)` with buildTime at
  GameObjectClass +0x54 (StartBuild 0x5AECB0 copies it into +0x304).
  `position` is the ConstructionRig's build site (+0x378 MAT_3D, copied by
  GetConstructionMatrix 0x49D0B0), otherwise the producer's stock `GetPosition`.

Both read fields only, add no hooks, and return false/empty unless the
executable and the build-event anchors qualify. In a net game they read the
local copy of each producer.
