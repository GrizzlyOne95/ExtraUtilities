#pragma once

#include <string_view>

namespace ExtraUtilities::CommandCategory
{
	// Team slot range of one command menu group. The engine gives each group
	// ten slots (its MENU_ITEM table).
	struct Range
	{
		int first;
		int last;
	};

	constexpr Range kOffense{ 5, 14 };
	constexpr Range kDefense{ 15, 24 };
	constexpr Range kUtility{ 25, 34 };

	constexpr bool Same(Range a, Range b) noexcept { return a.first == b.first && a.last == b.last; }

	// Only units that live in one of the three groups can move between them.
	// Producers and buildings keep fixed slots the engine looks up by number.
	constexpr bool IsMovable(Range range) noexcept
	{
		return Same(range, kOffense) || Same(range, kDefense) || Same(range, kUtility);
	}

	constexpr bool Contains(Range range, int slot) noexcept { return slot >= range.first && slot <= range.last; }

	// First empty slot of the range, or -1 when the group is full.
	inline int FreeSlot(void* const* slots, Range range) noexcept
	{
		for (int slot = range.first; slot <= range.last; ++slot)
			if (slots[slot] == nullptr)
				return slot;
		return -1;
	}

	// Null for an unknown name.
	inline const Range* FromName(std::string_view name) noexcept
	{
		if (name == "offense") return &kOffense;
		if (name == "defense") return &kDefense;
		if (name == "utility") return &kUtility;
		return nullptr;
	}
}
