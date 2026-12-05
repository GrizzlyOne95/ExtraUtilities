/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "TowerPower.h"

#include "InlinePatch.h"
#include "Game/GameObjectHandle.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <Windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <new>
#include <unordered_map>
#include <vector>

// Gun, comm and shield towers refresh power by storing
//   field = FindPowerSource(this+0x108, team, field)
// and run their own on/off transitions (lights, radar range, team radar count)
// when the stored value changes between zero and non-zero. The three call
// sites are retargeted to PowerFilter, which keeps the stock transitions:
//   forced off -> 0
//   forced on  -> the tower's own handle (a live object, so readers that
//                 resolve the field get a real object, never a fake)
//   released   -> stock search, with a leftover self handle replaced by 0
//                 so the search cannot keep returning the tower itself.

namespace ExtraUtilities::Patch::TowerPower
{
	namespace
	{
		namespace Addr = EngineAddresses::TowerPower;

		using FindPowerFn = std::uint32_t(__cdecl*)(const float* position, int team, std::uint32_t previous);

		constexpr std::uintptr_t kPositionOffset = 0x108;
		constexpr std::uintptr_t kTeamOffset = 0x174;

		constexpr std::array<std::uint8_t, 5> kCommTowerCall = { 0xE8, 0x0C, 0xEC, 0x12, 0x00 };
		constexpr std::array<std::uint8_t, 5> kShieldTowerCall = { 0xE8, 0x2C, 0x9A, 0xFF, 0xFF };
		constexpr std::array<std::uint8_t, 5> kGunTowerCall = { 0xE8, 0xB9, 0x9F, 0xFD, 0xFF };

		struct Override
		{
			bool powered = false;
			Field field = Field::GunTower;
		};

		std::unordered_map<std::uint32_t, Override> g_overrides;
		// Towers that were handed their own handle and may still hold it.
		std::unordered_map<std::uint32_t, Field> g_planted;
		std::array<InlinePatch*, 3> g_sites = {};
		bool g_failed = false;

		std::uint32_t CallFindPower(const float* position, int team, std::uint32_t previous) noexcept
		{
			return reinterpret_cast<FindPowerFn>(Addr::FindPowerSource)(position, team, previous);
		}

		std::uint32_t __cdecl PowerFilter(const float* position, int team, std::uint32_t previous)
		{
			auto* object = reinterpret_cast<BZR::GameObject*>(
				reinterpret_cast<std::uintptr_t>(position) - kPositionOffset);

			if (!g_overrides.empty())
			{
				BZR::handle self = 0;
				if (Lua::GameObject::Detail::TryGetHandleFromObject(object, self))
				{
					const auto forced = g_overrides.find(self);
					if (forced != g_overrides.end())
						return forced->second.powered ? self : 0u;
				}
			}

			// A tower is never its own plant. A self handle left by a released
			// override (or restored from a save made while forced on) would
			// otherwise always resolve at distance 0 and keep the tower powered.
			if (previous != 0 && BZR::GameObject::GetObj(previous) == object)
			{
				g_planted.erase(previous);
				previous = 0;
			}
			return CallFindPower(position, team, previous);
		}

		std::vector<std::uint8_t> CallTo(std::uintptr_t site, const void* target)
		{
			const std::int32_t rel = static_cast<std::int32_t>(
				reinterpret_cast<std::uintptr_t>(target) - (site + 5u));
			std::vector<std::uint8_t> bytes(5);
			bytes[0] = 0xE8;
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		void RemoveSites() noexcept
		{
			for (InlinePatch*& site : g_sites)
			{
				delete site; // restores the stock call
				site = nullptr;
			}
		}

		bool EnsureSites() noexcept
		{
			if (g_failed)
				return false;
			if (g_sites[0] != nullptr)
				return true;
			try
			{
				if (!RuntimeGate::IsSupported())
				{
					g_failed = true;
					Logging::LogMessage("exu: tower power override unavailable; unsupported build");
					return false;
				}
				const void* filter = reinterpret_cast<const void*>(&PowerFilter);
				const auto make = [filter](std::uintptr_t site, const std::array<std::uint8_t, 5>& preimage) {
					return new (std::nothrow) InlinePatch(site, CallTo(site, filter), BasicPatch::Status::INACTIVE,
						std::vector<std::uint8_t>(preimage.begin(), preimage.end()));
				};
				g_sites[0] = make(Addr::GunTowerFindPowerCall, kGunTowerCall);
				g_sites[1] = make(Addr::CommTowerFindPowerCall, kCommTowerCall);
				g_sites[2] = make(Addr::ShieldTowerFindPowerCall, kShieldTowerCall);
				for (InlinePatch* site : g_sites)
				{
					if (site == nullptr || (site->SetStatus(true), !site->IsActive()))
					{
						Logging::LogMessage("exu: tower power override unavailable; a FindPowerSource call site did not qualify");
						RemoveSites();
						g_failed = true;
						return false;
					}
				}
				Logging::LogMessage("exu: tower power override sites active");
				return true;
			}
			catch (...)
			{
				RemoveSites();
				g_failed = true;
				return false;
			}
		}

		bool ReadFieldSeh(BZR::GameObject* object, Field field, std::uint32_t& value) noexcept
		{
			__try
			{
				value = *reinterpret_cast<const std::uint32_t*>(
					reinterpret_cast<const std::uint8_t*>(object) + static_cast<std::uint32_t>(field));
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool WriteFieldSeh(BZR::GameObject* object, Field field, std::uint32_t value) noexcept
		{
			__try
			{
				*reinterpret_cast<std::uint32_t*>(
					reinterpret_cast<std::uint8_t*>(object) + static_cast<std::uint32_t>(field)) = value;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool FindRealPowerSeh(BZR::GameObject* object, std::uint32_t& power) noexcept
		{
			__try
			{
				const auto* bytes = reinterpret_cast<const std::uint8_t*>(object);
				const int team = *reinterpret_cast<const int*>(bytes + kTeamOffset);
				power = CallFindPower(reinterpret_cast<const float*>(bytes + kPositionOffset), team, 0);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		// Called once the filter can no longer sanitize a planted self handle.
		// Swapping self for a real in-range plant keeps the tower powered, so
		// no on/off transition is skipped. With no plant in range the self
		// handle stays: writing 0 here would skip the stock off transition and
		// unbalance the comm tower team radar count.
		void ReleasePlanted() noexcept
		{
			for (const auto& [handle, field] : g_planted)
			{
				BZR::GameObject* object = BZR::GameObject::GetObj(handle);
				std::uint32_t value = 0;
				if (object == nullptr || !ReadFieldSeh(object, field, value) || value != handle)
					continue;
				std::uint32_t power = 0;
				if (FindRealPowerSeh(object, power) && power != 0 && power != handle)
					WriteFieldSeh(object, field, power);
				else
					Logging::LogMessage("exu: tower power override released while forced on with no plant in range");
			}
			g_planted.clear();
		}

		void PruneDead() noexcept
		{
			for (auto it = g_overrides.begin(); it != g_overrides.end();)
				it = BZR::GameObject::GetObj(it->first) == nullptr ? g_overrides.erase(it) : std::next(it);
			for (auto it = g_planted.begin(); it != g_planted.end();)
				it = BZR::GameObject::GetObj(it->first) == nullptr ? g_planted.erase(it) : std::next(it);
		}
	}

	bool Set(std::uint32_t handle, Field field, bool powered) noexcept
	{
		if (handle == 0 || !EnsureSites())
			return false;
		try
		{
			PruneDead();
			g_overrides[handle] = Override{ powered, field };
			if (powered)
				g_planted[handle] = field;
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	bool Clear(std::uint32_t handle) noexcept
	{
		// Installs the sites too, so releasing a tower loaded from a save made
		// while forced on works without a prior Set. The filter drops any self
		// handle on the tower's next refresh so the stock transition runs.
		g_overrides.erase(handle);
		return EnsureSites();
	}

	void Reset() noexcept
	{
		g_overrides.clear();
		if (g_sites[0] != nullptr)
			ReleasePlanted();
		g_planted.clear();
	}

	void Shutdown() noexcept
	{
		Reset();
		RemoveSites();
		g_failed = false;
	}
}
