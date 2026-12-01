/* Copyright (C) 2023-2026 VTrider
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include "bzr.h"
#include "Scanner.h"

#include <lua.hpp>

namespace ExtraUtilities::Lua::ControlPanel
{
	// Decides from Init, before patch activation, whether EXU's scrap/pilot
	// colour hooks run; returns true when OpenShim owns HUD text colour.
	bool ApplyHudColorOwnership();

	// Puts the scrap/pilot HUD text back to the stock layout and colour if a
	// mission moved or recoloured it.
	void ResetMissionState() noexcept;

	inline auto controlPanel = BZR::ControlPanel::p_controlPanel;

	bool TryGetScrapPilotHudTopLefts(int& scrapLeft, int& scrapTop, int& pilotLeft, int& pilotTop) noexcept;
	bool RestoreScrapPilotHudTopLefts(int scrapLeft, int scrapTop, int pilotLeft, int pilotTop) noexcept;

	int GetScrapPilotHudOffset(lua_State* L);
	int SetScrapPilotHudOffset(lua_State* L);
	int RestoreScrapPilotHudDefault(lua_State* L);
	int GetScrapPilotHudTopLeft(lua_State* L);
	int SetScrapPilotHudTopLeft(lua_State* L);
	int GetScrapHudTopLeft(lua_State* L);
	int SetScrapHudTopLeft(lua_State* L);
	int GetPilotHudTopLeft(lua_State* L);
	int SetPilotHudTopLeft(lua_State* L);
	int GetScrapHudColor(lua_State* L);
	int SetScrapHudColor(lua_State* L);
	int GetPilotHudColor(lua_State* L);
	int SetPilotHudColor(lua_State* L);
	int GetCommandMenuRect(lua_State* L);
	int GetHudSpriteRect(lua_State* L);
	int SetHudSpriteRect(lua_State* L);
	int SetHudSpriteVisible(lua_State* L);
	int RestoreHudSprite(lua_State* L);
	int RestoreAllHudSprites(lua_State* L);
	int SelectAdd(lua_State* L);
	int SelectNone(lua_State* L);
	int SelectOne(lua_State* L);
	int PressCommandMenuKey(lua_State* L);
	int GetCommandMenuItems(lua_State* L);
}
