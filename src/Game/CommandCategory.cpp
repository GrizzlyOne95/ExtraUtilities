/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "Game/CommandCategory.h"
#include "Game/CommandCategoryCore.h"

#include "Patches/CraftDeathFireCore.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <lua.hpp>

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>

// The command menu lists a unit under the group its team slot belongs to. When
// a unit joins a team the engine takes the first free slot in its class's range
// (GameObjectClass +0x13C/+0x140), and the build menu checks that same range.
// The range comes from the class label, not the ODF. This writes the range on
// one ODF's class: data only, no code is patched. A loaded save puts its units
// on their teams before the script runs, so units already in play are moved to
// a free slot of the new group as well. The engine does the same for a craft
// that has no slot, on every tick, so a slot may change at any time.

namespace ExtraUtilities::CommandCategory
{
	namespace
	{
		namespace Addr = EngineAddresses::Placement;
		using FindClassFn = void* (__cdecl*)(const char*);

		constexpr std::size_t kClassFirstSlot = 0x13C;
		constexpr std::size_t kClassLastSlot = 0x140;

		constexpr std::size_t kUnitClass = 0xF8;
		constexpr std::size_t kUnitSlot = 0x178;
		constexpr int kTeams = 16;

		struct Change
		{
			void* type;
			Range stock;
		};
		std::unordered_map<std::string, Change> g_changes; // simulation thread only, like Lua

		Range& RangeOf(void* type) noexcept
		{
			static_assert(kClassLastSlot == kClassFirstSlot + sizeof(int));
			return *reinterpret_cast<Range*>(static_cast<std::uint8_t*>(type) + kClassFirstSlot);
		}

		// The engine deletes every class when a mission ends, so a remembered
		// pointer is used only while the engine's own list still holds it.
		bool IsLoaded(const void* type) noexcept
		{
			__try
			{
				const auto* const list = reinterpret_cast<void* const* const*>(Addr::ClassList);
				for (void* const* it = list[0]; it != list[1]; ++it)
					if (*it == type)
						return true;
				return false;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		// Loads the class if this mission has not used it yet, as BuildObject does.
		void* FindClassSeh(const char* odf)
		{
			__try
			{
				return reinterpret_cast<FindClassFn>(Addr::FindClass)(odf);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return nullptr;
			}
		}

		// The engine reads the ODF and builds the class, so this can throw.
		void* FindClass(const char* odf) noexcept
		{
			return Seh::CatchCpp("SetCommandCategory", [&] { return FindClassSeh(odf); }, nullptr);
		}

		bool Read(void* type, Range& out) noexcept
		{
			__try
			{
				out = RangeOf(type);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool Write(void* type, Range value) noexcept
		{
			__try
			{
				RangeOf(type) = value;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		// Every team's units of this class, from any of the three groups: a unit
		// stays where it is when the new group is full, so an earlier call may
		// have left some behind.
		void MoveUnits(const void* type, Range to) noexcept
		{
			__try
			{
				void** const* const teams = reinterpret_cast<void** const*>(Addr::TeamTable);
				for (int team = 0; team < kTeams; ++team)
				{
					void** const slots = teams[team];
					if (slots == nullptr)
						continue;
					for (int slot = kOffense.first; slot <= kUtility.last; ++slot)
					{
						auto* const unit = static_cast<std::uint8_t*>(slots[slot]);
						if (Contains(to, slot) || unit == nullptr || *reinterpret_cast<void**>(unit + kUnitClass) != type)
							continue;
						int& held = *reinterpret_cast<int*>(unit + kUnitSlot);
						const int free = FreeSlot(slots, to);
						if (held != slot || free < 0)
							continue;
						slots[slot] = nullptr;
						slots[free] = unit;
						held = free;
					}
				}
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}
		}

		bool Move(void* type, Range to) noexcept
		{
			if (!Write(type, to))
				return false;
			MoveUnits(type, to);
			return true;
		}

		bool Apply(const std::string& odf, const Range* wanted)
		{
			if (!RuntimeGate::IsSupported())
				return false;
			const auto known = g_changes.find(odf);
			if (known != g_changes.end() && !IsLoaded(known->second.type))
				g_changes.erase(known);
			const auto change = g_changes.find(odf);

			if (wanted == nullptr)
			{
				if (change == g_changes.end())
					return true; // already stock
				const Change was = change->second;
				g_changes.erase(change);
				return Move(was.type, was.stock);
			}

			void* const type = FindClass(odf.c_str());
			Range now{};
			if (type == nullptr || !Read(type, now) || !IsMovable(now))
				return false;
			if (!Same(now, *wanted))
				g_changes.try_emplace(odf, Change{ type, now }); // keeps the first, stock range
			return Move(type, *wanted);
		}
	}

	int Set(lua_State* L)
	{
		std::size_t length = 0;
		const char* const text = luaL_checklstring(L, 1, &length);
		const Range* wanted = nullptr;
		if (!lua_isnoneornil(L, 2))
		{
			wanted = FromName(luaL_checkstring(L, 2));
			if (wanted == nullptr)
				return luaL_argerror(L, 2, "expected \"offense\", \"defense\", \"utility\" or nil");
		}
		bool named = false;
		bool applied = false;
		try
		{
			// The engine tells names apart by case, so keep the script's spelling.
			const std::string odf(text, Patch::CraftDeathFire::NormalizeOdf({ text, length }).size());
			named = !odf.empty();
			applied = named && Apply(odf, wanted);
		}
		catch (...)
		{
			applied = false;
		}
		if (!named)
			return luaL_argerror(L, 1, "expected an ODF name");
		lua_pushboolean(L, applied);
		return 1;
	}

	void ResetMissionState() noexcept
	{
		for (const auto& [odf, change] : g_changes)
			if (IsLoaded(change.type))
				Write(change.type, change.stock);
		g_changes.clear();
	}
}
