// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

// Picks which executable build's engine addresses EXU uses.
//
// exu.json can describe several BZR builds (base build plus build_overlays),
// because one exu.dll ships inside mods and has to run on whatever build each
// player has: Steam players get a game update on release day while GOG players
// may stay on the old one. The running executable is identified by its PE
// TimeDateStamp (the Steam and GOG 2.2.301 executables share one).
//
// Selection copies the chosen build's table into EngineAddresses::
// g_activeTable, which every EngineAddresses::<Group>::<Name> reference reads.
// An unknown stamp selects nothing and leaves every address 0, so the runtime
// gate fails closed exactly as it did for a non-2.2.301 executable before.
//
// Standard headers only: the host tests build this with g++ and MSVC. The
// Windows side that reads the stamp lives in EngineBuildSelection.cpp.

#include "Util/EngineAddresses.generated.h"

#include <cstddef>
#include <cstdint>

namespace ExtraUtilities::EngineAddresses
{
	inline constexpr int kNoBuild = -1;

	// Index into kBuilds of the selected build, or kNoBuild.
	inline int g_selectedBuild = kNoBuild;

	inline int FindBuild(const BuildAddresses* builds, size_t count, uint32_t stamp) noexcept
	{
		for (size_t index = 0; index < count; ++index)
		{
			for (size_t s = 0; s < builds[index].stampCount; ++s)
			{
				if (builds[index].stamps[s] == stamp)
				{
					return static_cast<int>(index);
				}
			}
		}
		return kNoBuild;
	}

	// Fills `active` (kEntryCount entries) from the build that `stamp` names,
	// or with zeros when no build does, and returns the build index.
	inline int SelectBuildInto(
		const BuildAddresses* builds, size_t count, uint32_t stamp, uintptr_t* active) noexcept
	{
		const int index = FindBuild(builds, count, stamp);
		const uintptr_t* table = index == kNoBuild ? nullptr : builds[index].table;
		for (unsigned entry = 0; entry < kEntryCount; ++entry)
		{
			active[entry] = table ? table[entry] : 0u;
		}
		return index;
	}

	// Selects the build for `stamp` into the process-wide active table.
	inline int SelectBuild(uint32_t stamp) noexcept
	{
		g_selectedBuild = SelectBuildInto(kBuilds, kBuildCount, stamp, g_activeTable);
		return g_selectedBuild;
	}

	inline int SelectedBuild() noexcept
	{
		return g_selectedBuild;
	}

	inline const char* SelectedBuildLabel() noexcept
	{
		return g_selectedBuild == kNoBuild ? "unknown" : kBuilds[g_selectedBuild].label;
	}

	// True when every address is present (nonzero) on the selected build.
	// Use at a feature's entry point when it reads or calls engine addresses
	// directly rather than through BasicPatch/Hook/EntryDetour32, which
	// already refuse a 0 address.
	template <typename... Addresses>
	inline bool AllPresent(Addresses... addresses) noexcept
	{
		return ((static_cast<uintptr_t>(addresses) != 0u) && ...);
	}
}
