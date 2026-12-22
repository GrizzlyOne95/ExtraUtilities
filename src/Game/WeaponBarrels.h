// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#pragma once

#include "bzr.h"

struct lua_State;

// Staggered barrels: one weapon that fires each round from the next of several
// hardpoints on its unit.
namespace ExtraUtilities::WeaponBarrels
{
	// Called by the BulletInit hook for every round created, on the
	// simulation thread. Cheap when no script has set barrels.
	void OnRound(BZR::GameObject* shooter, const BZR::Ordnance* ordnance) noexcept;

	// Forgets every setting (Lua state open and close).
	void Reset() noexcept;
}

namespace ExtraUtilities::Lua::WeaponBarrels
{
	int SetWeaponBarrels(lua_State* L);
	int GetWeaponBarrels(lua_State* L);
}
