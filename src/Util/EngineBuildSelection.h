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
#include <cstdio>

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

	// A build is only supported when it has every catalog entry. Feature code
	// calls and dereferences engine addresses directly in hundreds of places,
	// so a partial table (an overlay with null entries) fails closed as a
	// whole instead of relying on per-site checks.
	inline bool IsComplete(const BuildAddresses& build) noexcept
	{
		return build.complete && build.present == kEntryCount && build.missingCount == 0;
	}

	// The selected build's entry, or nullptr for an unknown executable.
	inline const BuildAddresses* SelectedBuildAddresses() noexcept
	{
		return g_selectedBuild == kNoBuild ? nullptr : &kBuilds[g_selectedBuild];
	}

	// How many missing names the Init log lists; tools/catalog_builds.py
	// MISSING_LIST_CAP prints the same list for the generator and port tool.
	inline constexpr size_t kMissingListCap = 10;

	// "build <label> is unsupported: <n> engine address(es) missing: a, b and
	// N more", the same line tools/catalog_builds.py missing_summary() prints.
	// Truncates to `size`; returns `out`.
	inline const char* FormatMissingSummary(const BuildAddresses& build, char* out, size_t size) noexcept
	{
		if (out == nullptr || size == 0)
		{
			return out;
		}
		size_t used = 0;
		auto append = [&](const char* format, const char* text, size_t number) noexcept
		{
			if (used >= size)
			{
				return;
			}
			const int written = text != nullptr
				? std::snprintf(out + used, size - used, format, text)
				: std::snprintf(out + used, size - used, format, static_cast<unsigned long>(number));
			if (written > 0)
			{
				used += static_cast<size_t>(written);
			}
		};
		out[0] = '\0';
		append("build %s is unsupported: ", build.label, 0);
		append("%lu engine address(es) missing: ", nullptr, build.missingCount);
		const size_t shown = build.missingCount < kMissingListCap ? build.missingCount : kMissingListCap;
		for (size_t index = 0; index < shown; ++index)
		{
			if (index != 0)
			{
				append("%s", ", ", 0);
			}
			append("%s", build.missing[index], 0);
		}
		if (build.missingCount > kMissingListCap)
		{
			append(" and %lu more", nullptr, build.missingCount - kMissingListCap);
		}
		return out;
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
