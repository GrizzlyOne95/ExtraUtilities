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

#include <cstdint>

namespace ExtraUtilities::Patch::UnitAggression
{
	// Per-unit AI difficulty ("skill", UnitTask +0x98). Stock UnitTask::Execute
	// (0x006002A0) rewrites skill every tick from the global difficulty, so the
	// override filters that one store (see
	// Docs/Research/UNIT_AGGRESSION_RE_20261205.md). The site installs lazily
	// on first Set and fails closed: Set returns false on an unqualified build
	// or when the store's bytes do not match.
	constexpr float kMinDifficulty = 0.0f;
	constexpr float kMaxDifficulty = 4.0f;

	bool SetDifficulty(std::uint32_t handle, float difficulty) noexcept;
	bool TryGetDifficulty(std::uint32_t handle, float& difficulty) noexcept;
	bool Clear(std::uint32_t handle) noexcept; // true if an override was removed

	// Mission-scoped: drops every override, leaves the site installed.
	void Reset() noexcept;

	// Removes the site (before the DLL can unload) and drops overrides.
	void Shutdown() noexcept;
}
