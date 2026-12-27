/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#pragma once

#include <lua.hpp>

// Script control of a unit's movement performance, RED Field and Phantom VIR
// (Docs/UNIT_EFFECTS.md).
namespace ExtraUtilities::Lua::UnitEffects
{
	int SetUnitPerformance(lua_State* L);
	int GetUnitPerformance(lua_State* L);
	int SetRedField(lua_State* L);
	int IsRedFieldActive(lua_State* L);
	int SetPhantomVir(lua_State* L);
	int IsPhantomVirActive(lua_State* L);
}
