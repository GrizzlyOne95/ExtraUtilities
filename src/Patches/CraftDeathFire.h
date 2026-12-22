#pragma once

struct lua_State;

namespace ExtraUtilities::Patch::CraftDeathFire
{
	// exu.SetCraftDeathFire(odf, enabled) -> available. Turns the engine's own
	// death fireworks (fireballs, sparks, smoking chunklets, the xgndshk ground
	// blast) off for one craft ODF. The call sites are patched on the first
	// "off"; nothing changes on an unqualified build.
	int Set(lua_State* L);

	// Mission-scoped: forgets every ODF, leaves the sites installed.
	void Reset() noexcept;

	// Removes the sites (before the DLL can unload) and forgets every ODF.
	void Shutdown() noexcept;
}
