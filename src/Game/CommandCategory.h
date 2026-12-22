#pragma once

struct lua_State;

namespace ExtraUtilities::CommandCategory
{
	// exu.SetCommandCategory(odf, category or nil) -> applied. Units of this ODF
	// take a team slot in another command menu group.
	int Set(lua_State* L);

	// Mission-scoped: puts back every class the engine still holds.
	void ResetMissionState() noexcept;
}
