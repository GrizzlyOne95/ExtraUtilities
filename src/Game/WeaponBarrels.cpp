// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#include "Game/WeaponBarrels.h"
#include "Game/WeaponBarrelsCore.h"
#include "GameObjectInternal.h"
#include "LuaHelpers.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// Engine facts (GOG 2.2.301):
//  - Weapon+0x14 is the hardpoint node the weapon fires from. Weapon::Control
//    (0x00611610) recomposes the mount matrix from it every tick, and both
//    Cannon::Simulate (0x0048EFE0) and MachineGun::Simulate (0x0050B960) get
//    the muzzle from it through 0x00611770. The aim lives in the weapon's own
//    node (+0x10), relative to the hardpoint, and is rewritten every tick.
//    Pointing +0x14 at another hardpoint therefore moves the muzzle. The
//    drawn gun stays under its ODF hardpoint, so hardpoints that face different
//    ways would also turn it.
//  - Both Simulate functions read the muzzle once per tick, before their firing
//    loop: rounds fired in the same tick share a barrel.
//  - Weapon+0x0C is the ordnance class; a round holds its class at +0x0C too.
//  - Carrier hardpoint[slot] keeps the hardpoint from the unit's ODF.
//  - Model node: name[8] +0x08, sibling +0x7C, child +0x80. GameObject+0xF4 is
//    the root node.
namespace ExtraUtilities::WeaponBarrels
{
	namespace
	{
		using Carrier = Lua::GameObject::Detail::CarrierWeaponSelectionLayout;
		namespace Slots = ExtraUtilities::WeaponControl;

		constexpr std::size_t kObjectRootOffset = 0xF4;
		constexpr std::size_t kObjectCarrierOffset = 0x1A0;
		constexpr std::size_t kCarrierHardpointOffset = 0x04;
		constexpr std::size_t kWeaponOrdnanceClassOffset = 0x0C;
		constexpr std::size_t kWeaponHardpointOffset = 0x14;
		constexpr std::size_t kNodeNameOffset = 0x08;
		constexpr std::size_t kNodeSiblingOffset = 0x7C;
		constexpr std::size_t kNodeChildOffset = 0x80;
		constexpr std::size_t kMaxEntries = 256;

		using Node = std::uint8_t*;

		struct EngineTree
		{
			const char* Name(Node n) const { return reinterpret_cast<const char*>(n + kNodeNameOffset); }
			Node Child(Node n) const { return *reinterpret_cast<Node*>(n + kNodeChildOffset); }
			Node Sibling(Node n) const { return *reinterpret_cast<Node*>(n + kNodeSiblingOffset); }
		};

		enum class Result { Ok, NoWeapon, NoHardpoint, SharedOrdnance, Fault };

		std::vector<Entry> g_entries;

		Entry* Find(std::uint32_t handle, int slot)
		{
			for (Entry& e : g_entries)
				if (e.handle == handle && e.slot == slot) return &e;
			return nullptr;
		}

		Carrier* CarrierOf(BZR::GameObject* obj)
		{
			auto* carrier = *reinterpret_cast<Carrier**>(reinterpret_cast<std::uint8_t*>(obj) + kObjectCarrierOffset);
			return (carrier != nullptr && carrier->owner == obj) ? carrier : nullptr;
		}

		std::uint8_t* WeaponAt(Carrier* carrier, int slot)
		{
			return const_cast<std::uint8_t*>(reinterpret_cast<const std::uint8_t*>(carrier->weapon[slot]));
		}

		const void* OrdnanceClassOf(const std::uint8_t* weapon)
		{
			return weapon != nullptr ? *reinterpret_cast<const void* const*>(weapon + kWeaponOrdnanceClassOffset) : nullptr;
		}

		int SlotFiring(Carrier* carrier, const void* ordnanceClass)
		{
			const void* classes[Slots::kSlotCount] = {};
			for (int i = 0; i < Slots::kSlotCount; ++i) classes[i] = OrdnanceClassOf(WeaponAt(carrier, i));
			return SlotForOrdnance(classes, ordnanceClass);
		}

		// Points the weapon at barrel e.current. The node is looked up each
		// time, so no model pointer is ever kept.
		bool Aim(BZR::GameObject* obj, std::uint8_t* weapon, const Entry& e)
		{
			int budget = kMaxNodes;
			Node root = *reinterpret_cast<Node*>(reinterpret_cast<std::uint8_t*>(obj) + kObjectRootOffset);
			Node node = FindPart<Node>(EngineTree{}, root, e.names[e.current], budget);
			if (node == nullptr) return false;
			*reinterpret_cast<Node*>(weapon + kWeaponHardpointOffset) = node;
			return true;
		}

		Result ApplyUnsafe(BZR::GameObject* obj, Entry& e)
		{
			Carrier* carrier = CarrierOf(obj);
			std::uint8_t* weapon = carrier != nullptr ? WeaponAt(carrier, e.slot) : nullptr;
			if (weapon == nullptr || OrdnanceClassOf(weapon) == nullptr) return Result::NoWeapon;
			if (SlotFiring(carrier, OrdnanceClassOf(weapon)) != e.slot) return Result::SharedOrdnance;

			Node root = *reinterpret_cast<Node*>(reinterpret_cast<std::uint8_t*>(obj) + kObjectRootOffset);
			for (int i = 0; i < e.count; ++i)
			{
				int budget = kMaxNodes;
				if (FindPart<Node>(EngineTree{}, root, e.names[i], budget) == nullptr) return Result::NoHardpoint;
			}
			e.current = 0;
			e.weapon = weapon;
			return Aim(obj, weapon, e) ? Result::Ok : Result::NoHardpoint;
		}

		Result Apply(BZR::GameObject* obj, Entry& e)
		{
			__try { return ApplyUnsafe(obj, e); }
			__except (Seh::Filter(GetExceptionCode())) { return Result::Fault; }
		}

		// Back to the hardpoint named in the unit's ODF.
		void RestoreUnsafe(BZR::GameObject* obj, int slot)
		{
			Carrier* carrier = CarrierOf(obj);
			std::uint8_t* weapon = carrier != nullptr ? WeaponAt(carrier, slot) : nullptr;
			if (weapon == nullptr) return;
			Node own = reinterpret_cast<Node*>(reinterpret_cast<std::uint8_t*>(carrier) + kCarrierHardpointOffset)[slot];
			if (own != nullptr) *reinterpret_cast<Node*>(weapon + kWeaponHardpointOffset) = own;
		}

		void Restore(BZR::GameObject* obj, int slot)
		{
			__try { RestoreUnsafe(obj, slot); }
			__except (Seh::Filter(GetExceptionCode())) {}
		}

		void StepUnsafe(BZR::GameObject* shooter, const BZR::Ordnance* ordnance)
		{
			Carrier* carrier = CarrierOf(shooter);
			if (carrier == nullptr) return;
			const int slot = SlotFiring(carrier, ordnance->ordnanceClass);
			if (slot < 0) return;
			Entry* e = Find(static_cast<std::uint32_t>(BZR::GameObject::GetHandle(shooter)), slot);
			if (e == nullptr) return;

			std::uint8_t* weapon = WeaponAt(carrier, slot);
			// A weapon given since the last round has just fired from the
			// ODF hardpoint: start its cycle at the first barrel.
			e->current = e->weapon == weapon ? Next(e->current, e->count) : 0;
			e->weapon = weapon;
			Aim(shooter, weapon, *e);
		}

		void DropDeadUnits()
		{
			for (std::size_t i = g_entries.size(); i-- > 0;)
				if (BZR::GameObject::GetObj(static_cast<BZR::handle>(g_entries[i].handle)) == nullptr)
					g_entries.erase(g_entries.begin() + static_cast<std::ptrdiff_t>(i));
		}

		const char* Reason(Result r)
		{
			switch (r)
			{
			case Result::NoWeapon: return "no weapon that fires ordnance in that slot";
			case Result::NoHardpoint: return "the unit's model lacks one of those hardpoints";
			case Result::SharedOrdnance: return "another weapon on the unit fires the same ordnance";
			default: return "the unit could not be read";
			}
		}
	}

	void OnRound(BZR::GameObject* shooter, const BZR::Ordnance* ordnance) noexcept
	{
		if (g_entries.empty() || shooter == nullptr || ordnance == nullptr) return;
		__try { StepUnsafe(shooter, ordnance); }
		__except (Seh::Filter(GetExceptionCode())) {}
	}

	void Reset() noexcept
	{
		g_entries.clear();
	}
}

namespace ExtraUtilities::Lua::WeaponBarrels
{
	namespace Core = ExtraUtilities::WeaponBarrels;

	namespace
	{
		int Refuse(lua_State* L, const char* reason)
		{
			lua_pushboolean(L, 0);
			lua_pushstring(L, reason);
			return 2;
		}
	}

	// exu.SetWeaponBarrels(h, slot, names | nil) -> true, or false and a reason.
	int SetWeaponBarrels(lua_State* L)
	{
		const BZR::handle h = CheckHandle(L, 1);
		const double slotNumber = static_cast<double>(luaL_checknumber(L, 2));
		const bool clear = lua_isnoneornil(L, 3);

		Core::Entry wanted;
		if (!clear)
		{
			luaL_checktype(L, 3, LUA_TTABLE);
			const std::size_t count = lua_objlen(L, 3);
			if (count < static_cast<std::size_t>(Core::kMinBarrels) || count > static_cast<std::size_t>(Core::kMaxBarrels))
				return luaL_argerror(L, 3, "expected 2 to 8 hardpoint names");
			for (int i = 0; i < static_cast<int>(count); ++i)
			{
				lua_rawgeti(L, 3, i + 1);
				std::size_t length = 0;
				const char* text = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &length) : nullptr;
				if (!Core::StoreName(text, length, wanted.names[i]))
					return luaL_argerror(L, 3, "hardpoint names have three characters, such as \"GC1\"");
				lua_pop(L, 1);
			}
			wanted.count = static_cast<int>(count);
		}

		if (!ExtraUtilities::WeaponControl::ValidSlot(slotNumber)) return Refuse(L, "weapon slots are 0 to 4");
		if (!RuntimeGate::IsSupported()) return Refuse(L, "unsupported game version");
		BZR::GameObject* obj = BZR::GameObject::GetObj(h);
		if (obj == nullptr) return Refuse(L, "no such unit");

		wanted.handle = static_cast<std::uint32_t>(h);
		wanted.slot = static_cast<int>(slotNumber);
		Core::Entry* existing = Core::Find(wanted.handle, wanted.slot);

		if (clear)
		{
			if (existing != nullptr)
			{
				Core::Restore(obj, wanted.slot);
				Core::g_entries.erase(Core::g_entries.begin() + (existing - Core::g_entries.data()));
			}
			lua_pushboolean(L, 1);
			return 1;
		}

		if (existing == nullptr)
		{
			Core::DropDeadUnits();
			if (Core::g_entries.size() >= Core::kMaxEntries) return Refuse(L, "too many weapons with barrels set");
			// Room first: nothing may throw once the weapon has been changed.
			Core::g_entries.reserve(Core::g_entries.size() + 1);
		}

		const Core::Result result = Core::Apply(obj, wanted);
		if (result != Core::Result::Ok) return Refuse(L, Core::Reason(result));

		existing = Core::Find(wanted.handle, wanted.slot);
		if (existing != nullptr) *existing = wanted;
		else Core::g_entries.push_back(wanted);
		lua_pushboolean(L, 1);
		return 1;
	}

	// exu.GetWeaponBarrels(h, slot) -> names, index of the next barrel; or nil.
	int GetWeaponBarrels(lua_State* L)
	{
		const BZR::handle h = CheckHandle(L, 1);
		const double slotNumber = static_cast<double>(luaL_checknumber(L, 2));
		const Core::Entry* e = ExtraUtilities::WeaponControl::ValidSlot(slotNumber) && BZR::GameObject::GetObj(h) != nullptr
			? Core::Find(static_cast<std::uint32_t>(h), static_cast<int>(slotNumber)) : nullptr;
		if (e == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}
		lua_createtable(L, e->count, 0);
		for (int i = 0; i < e->count; ++i)
		{
			lua_pushstring(L, e->names[i]);
			lua_rawseti(L, -2, i + 1);
		}
		lua_pushinteger(L, e->current + 1);
		return 2;
	}
}
