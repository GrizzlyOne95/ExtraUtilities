/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "Game/UnitEffects.h"

#include "Game/GameObjectHandle.h"
#include "Game/GameObjectInternal.h"
#include "Game/StealthFlagsCore.h"
#include "Game/UnitPerformanceCore.h"
#include "LuaHelpers.h"
#include "Patches/UnitPerformance.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/MsvcRtti.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <Windows.h>

#include <cstddef>
#include <cstdint>

// RED Field and Phantom VIR are bits in the flags word of the unit's root scene
// node. The weapon item only sets and clears them (and charges ammo while they
// are on), so a script can write the same bits on a unit that has no such item.
// No code is patched here.

namespace ExtraUtilities::Lua::UnitEffects
{
	namespace
	{
		namespace Flags = ExtraUtilities::StealthFlags;
		using TreeFlagsFn = void(__cdecl*)(void* node, std::uint32_t flags);

		constexpr std::size_t kNodeFlagsOffset = 0x14;  // OBJ76
		constexpr std::size_t kCarrierOffset = 0x1A0;   // GameObject, see WeaponControl.cpp

		enum class Effect { Red, Vir };

		bool Resolve(lua_State* L, BZR::GameObject*& object)
		{
			BZR::handle handle = 0;
			return RuntimeGate::IsSupported() &&
				GameObject::Detail::TryResolveHandleValue(static_cast<std::uint32_t>(CheckHandle(L, 1)), handle, object);
		}

		// A pilot is a Craft to the engine too, but uses kHidden for its own death
		// states, so pilots are left out.
		bool IsVehicleUnsafe(const void* object)
		{
			return MsvcRtti::HasBaseUnsafe(object, ".?AVCraft@@") && !MsvcRtti::HasBaseUnsafe(object, ".?AVPerson@@");
		}

		// The item switches its own effect off on every step it is not triggered,
		// so on a unit that carries one the item decides.
		bool CarriesItemUnsafe(BZR::GameObject* object, const char* itemClass)
		{
			const auto* const carrier = *reinterpret_cast<GameObject::Detail::CarrierWeaponSelectionLayout* const*>(
				reinterpret_cast<const std::uint8_t*>(object) + kCarrierOffset);
			if (carrier == nullptr || carrier->owner != object)
				return false;
			for (const void* weapon : carrier->weapon)
				if (weapon != nullptr && MsvcRtti::HasBaseUnsafe(weapon, itemClass))
					return true;
			return false;
		}

		bool SetSeh(BZR::GameObject* object, Effect effect, bool on) noexcept
		{
			__try
			{
				if (object->obj == nullptr || !IsVehicleUnsafe(object) ||
					CarriesItemUnsafe(object, effect == Effect::Red ? ".?AVRadarDamper@@" : ".?AVImageRefract@@"))
					return false;
				auto& root = *reinterpret_cast<std::uint32_t*>(reinterpret_cast<std::uint8_t*>(object->obj) + kNodeFlagsOffset);
				const std::uint32_t before = root;
				if (effect == Effect::Red)
				{
					root = Flags::RootWithRed(before, on);
					return true;
				}
				// The child parts. Hide() marks them as well, so leave them hidden
				// for it.
				if (on)
					reinterpret_cast<TreeFlagsFn>(EngineAddresses::Plant::ObjSetFlag)(object->obj, Flags::kHidden);
				else if ((before & Flags::kScriptHide) == 0)
					reinterpret_cast<TreeFlagsFn>(EngineAddresses::UnitEffects::ClearTreeFlags)(object->obj, Flags::kHidden);
				root = Flags::RootWithVir(before, on);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool ReadSeh(BZR::GameObject* object, std::uint32_t& flags) noexcept
		{
			__try
			{
				if (object->obj == nullptr || !IsVehicleUnsafe(object))
					return false;
				flags = *reinterpret_cast<const std::uint32_t*>(reinterpret_cast<const std::uint8_t*>(object->obj) + kNodeFlagsOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		int Set(lua_State* L, Effect effect)
		{
			BZR::GameObject* object = nullptr;
			const bool live = Resolve(L, object);
			const bool on = CheckBool(L, 2);
			lua_pushboolean(L, live && SetSeh(object, effect, on));
			return 1;
		}

		// True only while every bit of the effect is there: the other item, or a
		// network update, can take one away and leave the marker.
		int IsActive(lua_State* L, std::uint32_t bits)
		{
			BZR::GameObject* object = nullptr;
			std::uint32_t flags = 0;
			if (Resolve(L, object) && ReadSeh(object, flags))
				lua_pushboolean(L, (flags & bits) == bits);
			else
				lua_pushnil(L);
			return 1;
		}
	}

	int SetUnitPerformance(lua_State* L)
	{
		BZR::GameObject* object = nullptr;
		const bool live = Resolve(L, object);
		const lua_Number multiplier = luaL_checknumber(L, 2);
		if (!ExtraUtilities::UnitPerformance::IsAccepted(multiplier))
			return luaL_argerror(L, 2, "expected a multiplier from 0.1 to 3");
		lua_pushboolean(L, live && Patch::UnitPerformance::Set(object, static_cast<std::uint32_t>(CheckHandle(L, 1)), static_cast<float>(multiplier)));
		return 1;
	}

	int GetUnitPerformance(lua_State* L)
	{
		BZR::GameObject* object = nullptr;
		if (Resolve(L, object))
			lua_pushnumber(L, Patch::UnitPerformance::Get(object, static_cast<std::uint32_t>(CheckHandle(L, 1))));
		else
			lua_pushnil(L);
		return 1;
	}

	int SetRedField(lua_State* L) { return Set(L, Effect::Red); }
	int IsRedFieldActive(lua_State* L) { return IsActive(L, Flags::kRed | Flags::kHidden); }
	int SetPhantomVir(lua_State* L) { return Set(L, Effect::Vir); }
	int IsPhantomVirActive(lua_State* L) { return IsActive(L, Flags::kVir | Flags::kCloaked); }
}
