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

namespace ExtraUtilities::Patch::UnitPerformance
{
	// Per-unit movement multiplier, on top of the engine's own low-health
	// slowdown. The hooks install on the first Set that needs them, all or none.

	// object/handle must already be a validated round trip. False when the unit's
	// class does not use the engine's performance value (pilots, buildings), on an
	// unqualified build, or when a call site does not match. 1 clears.
	bool Set(BZR::GameObject* object, uint32_t handle, float multiplier) noexcept;

	// 1 for a unit without a multiplier.
	float Get(const BZR::GameObject* object, uint32_t handle) noexcept;

	// Mission-scoped: drops every multiplier, leaves the hooks installed.
	void Reset() noexcept;

	// Restores the call sites (before the DLL can unload) and drops everything.
	void Shutdown() noexcept;
}
