/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "UnitPerformance.h"

#include "Game/GameObjectHandle.h"
#include "Game/UnitDamagePolicy.h"
#include "Game/UnitPerformanceCore.h"
#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/MsvcRtti.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <Windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>

// Each simulation step a moving unit asks HealthPerformance(healthRatio) for a
// factor (1 at half health or more, down to 0.5) and multiplies its class's
// speeds, accelerations and turn rates by it. The value is a local of that step:
// nothing stores it, so there is no field to write. This redirects the calls to
// a thunk that asks the engine's function and multiplies the answer.
//
// Only the four rel32 bytes of each call change. The function itself is left
// alone, because OpenShim's NoDamageSlowdown checks and patches its bytes; the
// thunk calls it, so that option keeps working.

namespace ExtraUtilities::Patch::UnitPerformance
{
	namespace
	{
		namespace Addr = EngineAddresses::UnitPerformance;
		namespace Core = ExtraUtilities::UnitPerformance;
		using HealthPerformanceFn = float(__cdecl*)(float);

		constexpr std::size_t kSiteCount = 10;

		struct Site
		{
			std::uint32_t returnAddress = 0;
			std::int32_t unitFrameOffset = 0;
		};

		ExtraUtilities::UnitDamage::Policy g_policy{ Core::kMinimum, Core::kMaximum };
		std::array<Site, kSiteCount> g_sites;
		std::array<std::unique_ptr<InlinePatch>, kSiteCount> g_patches;
		bool g_siteChecked = false;
		bool g_siteQualified = false;

		std::array<std::uintptr_t, kSiteCount> SiteAddresses() noexcept
		{
			return { Addr::HoverCall, Addr::ProducerCall, Addr::ProducerDeployedCall, Addr::SavCall, Addr::TurretCraftCall,
				Addr::TurretTankDeployingCall, Addr::TurretTankDeployedCall, Addr::TurretTankPackingCall,
				Addr::TurretTankPackingAimCall, Addr::WalkerCall };
		}

		bool CheckSites() noexcept
		{
			const auto addresses = SiteAddresses();
			for (std::size_t i = 0; i < kSiteCount; ++i)
			{
				std::uint8_t window[Core::kWindow];
				const auto call = static_cast<std::uint32_t>(addresses[i]);
				if (call == 0 || !Seh::TryCopy(window, reinterpret_cast<const void*>(addresses[i] - Core::kBeforeCall), sizeof(window)) ||
					!Core::DecodeSite(window, call, static_cast<std::uint32_t>(Addr::HealthPerformance), g_sites[i].unitFrameOffset))
				{
					Logging::LogMessage("exu: unit performance unavailable; the call at %p did not qualify", reinterpret_cast<void*>(addresses[i]));
					return false;
				}
				g_sites[i].returnAddress = call + static_cast<std::uint32_t>(Core::kCallLength);
			}
			return true;
		}

		// The unit in the caller's frame, or null if its health is not the value
		// the caller just passed.
		BZR::GameObject* UnitFromFrame(const std::uint8_t* frame, std::int32_t offset, float health) noexcept
		{
			constexpr std::size_t kHealthRatioOffset = 0x200;
			__try
			{
				auto* const unit = *reinterpret_cast<std::uint8_t* const*>(frame + offset);
				if (unit == nullptr || std::memcmp(unit + kHealthRatioOffset, &health, sizeof(health)) != 0)
					return nullptr;
				return reinterpret_cast<BZR::GameObject*>(unit);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return nullptr;
			}
		}

		float __cdecl ScaledPerformance(float health, const std::uint8_t* frame, std::uint32_t returnAddress) noexcept
		{
			const float stock = reinterpret_cast<HealthPerformanceFn>(Addr::HealthPerformance)(health);
			if (g_policy.Empty())
				return stock;
			for (const Site& site : g_sites)
			{
				if (site.returnAddress != returnAddress)
					continue;
				BZR::GameObject* const unit = UnitFromFrame(frame, site.unitFrameOffset, health);
				BZR::handle handle = 0;
				if (unit == nullptr || !Lua::GameObject::Detail::TryGetHandleFromObject(unit, handle))
					return stock;
				return stock * g_policy.Get(reinterpret_cast<std::uintptr_t>(unit), static_cast<std::uint32_t>(handle));
			}
			return stock;
		}

		// Entered by the engine's own call, so [esp] is the return address,
		// [esp+4] the health argument and ebp still the caller's frame. cdecl: the
		// caller pops its argument, takes the result from st(0) and reloads eax,
		// ecx and edx from its frame.
		void __declspec(naked) PerformanceThunk()
		{
			__asm
			{
				mov eax, [esp]
				push eax
				push ebp
				push dword ptr [esp+12]
				call ScaledPerformance
				add esp, 12
				ret
			}
		}

		void RemovePatches() noexcept
		{
			for (auto& patch : g_patches)
				patch.reset(); // restores the engine's bytes
		}

		bool Installed() noexcept
		{
			for (const auto& patch : g_patches)
				if (!patch || !patch->IsActive())
					return false;
			return true;
		}

		bool Install() noexcept
		{
			try
			{
				if (Installed())
					return true;
				RemovePatches();
				if (!g_siteChecked)
				{
					g_siteChecked = true;
					g_siteQualified = RuntimeGate::IsSupported() && CheckSites();
				}
				if (!g_siteQualified)
					return false;

				const auto thunk = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&PerformanceThunk));
				for (std::size_t i = 0; i < kSiteCount; ++i)
				{
					const std::uint32_t next = g_sites[i].returnAddress;
					const std::uint32_t stockRel = static_cast<std::uint32_t>(Addr::HealthPerformance) - next;
					std::vector<std::uint8_t> expected(sizeof(stockRel));
					std::memcpy(expected.data(), &stockRel, sizeof(stockRel));
					g_patches[i] = std::make_unique<InlinePatch>(
						next - sizeof(stockRel), static_cast<std::uint32_t>(thunk - next), BasicPatch::Status::INACTIVE, std::move(expected));
					g_patches[i]->SetStatus(true);
				}
				if (!Installed())
				{
					Logging::LogMessage("exu: unit performance hooks could not activate");
					RemovePatches();
					return false;
				}
				Logging::LogMessage("exu: unit performance hooks active");
				return true;
			}
			catch (...)
			{
				RemovePatches();
				return false;
			}
		}

		// The classes whose simulation reads the value. Every other mover derives
		// from HoverCraft.
		bool IsAffected(const BZR::GameObject* object) noexcept
		{
			__try
			{
				return MsvcRtti::HasBaseUnsafe(object, ".?AVHoverCraft@@") || MsvcRtti::HasBaseUnsafe(object, ".?AVWalker@@") ||
					MsvcRtti::HasBaseUnsafe(object, ".?AVTurretCraft@@");
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}
	}

	bool Set(BZR::GameObject* object, uint32_t handle, float multiplier) noexcept
	{
		if (!RuntimeGate::IsSupported() || !IsAffected(object))
			return false;
		if (multiplier != 1.0f && !Install())
			return false;
		try
		{
			return g_policy.Set(reinterpret_cast<std::uintptr_t>(object), handle, multiplier);
		}
		catch (...)
		{
			return false;
		}
	}

	float Get(const BZR::GameObject* object, uint32_t handle) noexcept
	{
		return g_policy.Get(reinterpret_cast<std::uintptr_t>(object), handle);
	}

	void Reset() noexcept
	{
		g_policy.Reset();
	}

	void Shutdown() noexcept
	{
		RemovePatches();
		g_policy.Reset();
		g_siteChecked = false;
		g_siteQualified = false;
	}
}
