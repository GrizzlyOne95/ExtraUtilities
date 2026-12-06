# Build-menu selection RE (2026-12-05)

Backs `exu.GetSelectedBuildOption(producer)`. Follow-up to
GrizzlyOne95/Battlezone98Redux_Shim#1115. No hook: it reads existing state.

Sources: GOG decompile corpus
`Battlezone_Source/BZ1/Redux/openshim_re_corpus/bzr_gog_best_effort/ghidrecomp/results/bins/battlezone98redux.exe-6777ca/decomps`
(GOG 2.2.301), checked against the BZ 1.5 symbol decompile
(`Battlezone_Source/BZ1/1.5/all_decompiled.c`). Vtable slots were read from the
shipping GOG exe with pefile.

## Findings

- The selection is per object, not per panel. Each GameObject has a `ModeList` at
  `+0x1A4`: 11 mode values, `enabledMask` `+0x2C`, `activeSlot` `+0x30`.
  `FUN_0049f430` returns `obj + 0x1a4`. `ModeList::SetActive` `FUN_004723b0`
  writes `+0x30`.
- `ControlPanel::Render` `0x004A08E0`, lines 796-802, copies the first selected
  object's 13 ModeList dwords to `panel+0x113C` every frame. Line 813 sets
  `panel+0x1170` (currentMode) from that copy's active slot. So the yellow
  highlight is the first selected object's own `activeSlot`.
- A key press (lines 1371-1378) sets the panel's active slot, then calls
  `BroadcastMode` `0x004A7140`, which runs each selected object's
  `SetActiveMode` (vtable slot 11). A true result closes the panel (`FUN_004a6d50`).
- Recycler, Factory and Producer use `0x005AEAB0` (slot 11). For a class value
  (`> 0x1A`) it calls `SetCommand(0x15 CMD_BUILD, cls)` and returns 1. The build
  order is immediate and the panel closes, so **no "highlighted, not confirmed"
  state exists**. `exu.GetBuildingOdf` already reports the build.
- ConstructionRig `0x0049D0E0`: for a class it calls `SetCommand(CMD_BUILD)` and
  sets `+0x370 = cls`, then `SetActive(FindMode(cls))` (`FUN_00472370`), and
  returns false. The panel stays open with the item highlighted until placement
  is confirmed.
- Armory `0x00472C10`: same as the rig for a class value. Values 0x12..0x15 and
  0x16 set the page at `+0x378` (1..4, 0) and return false.
- Deselect (slot 9): the rig's `0x0049CCD0` calls `SetActive(0)`. The Armory's
  `0x00472650` calls `SetActive(0)` and sets `+0x378 = 0`. Producer, Recycler and
  Factory use the empty `0x00417C60`. Slot 0 never holds a class, so the query
  returns nil once the producer is deselected.

## API

`exu.GetSelectedBuildOption(producer)` returns `{producer, odf, slot, menu?}` or
nil. It is nil when the producer anchors do not qualify (the same gate as
`exu.FinishBuild`), the producer is not a ConstructionRig or Armory, the active
slot is outside the build-item range (rig 3..9, `UpdateModeList` `0x0049D550`;
Armory 1..9, `0x00472780` line 89 `SetMode(i + 1, item)` for 5 or 9 items), the
slot holds no real `GameObjectClass` (RTTI checked), or the class has no ODF name.
The ModeList offsets are shared with `exu.GetConstructionRigSelectionInfo` through
`src/Game/ModeListLayout.h`. `menu` is
the Armory page name. The OpenShim submenu node lives in an OpenShim side table,
so it is not exposed.

## Unverified

- UNVERIFIED: whether the rig's active slot clears right after placement is
  confirmed, or only on the deselect that follows. Check this live.
- UNVERIFIED: that no AI or script path calls `SetActiveMode` on a rig or
  Armory. Static reading found only the ControlPanel caller.
