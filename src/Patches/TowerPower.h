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

#include "bzr.h"

#include <cstdint>

namespace ExtraUtilities::Patch::TowerPower
{
	// Field that holds the tower's power-plant handle: +0x2C0 on a gun tower,
	// +0x238 on a comm or shield tower.
	enum class Field : std::uint32_t { GunTower = 0x2C0, CommOrShieldTower = 0x238 };

	// Forces a tower's power state by filtering the three stock calls to the
	// shared power-plant search (see Docs/Research/TOWER_POWER_OVERRIDE_RE_20261205.md).
	// The call sites install lazily on first use and fail closed: Set returns
	// false on an unqualified build or when any site's bytes do not match.
	bool Set(std::uint32_t handle, Field field, bool powered) noexcept;
	void Clear(std::uint32_t handle) noexcept;

	// Mission-scoped: drops every override, leaves the sites installed.
	void Reset() noexcept;

	// Removes the sites (before the DLL can unload) and drops overrides.
	void Shutdown() noexcept;
}
