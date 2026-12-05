/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "UnitAggression.h"

#include "bzr.h"
#include "InlinePatch.h"
#include "Game/GameObjectHandle.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"

#include <Windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <new>
#include <unordered_map>
#include <vector>

// UnitTask::Execute (released GOG 2.2.301 0x006002A0, BZ 1.5 PDB
// UnitTask::Execute 0x0046D84D) picks the task's effective difficulty every
// tick and stores it before running the state machine:
//   skill = (!netGame && team != userTeam) ? (float)difficulty : 4.0
//   006002FF  8B 4D FC                  mov   ecx, [ebp-4]      ; task
//   00600302  F3 0F 10 45 F0            movss xmm0, [ebp-10h]   ; effective
//   00600307  F3 0F 11 81 98 00 00 00   movss [ecx+98h], xmm0   ; task->skill
//   0060030F  8B 55 FC                  mov   edx, [ebp-4]
// The 8-byte store becomes call SkillStoreThunk + 3 NOPs. Entry contract:
// ECX = task (loaded at 006002FF), XMM0 = the stock value. Nothing branches
// into 00600308..0060030E (the only branches in the prologue land on
// 006002F2 and 006002FF). XMM registers need no saving: the next
// instructions call FUN_005FED30 before any XMM read.
// Every task-state consumer then reads task+0x98 (DoStand 0x006057E0:
// ordnance evasion at >= 4, target lead scale skill*0.5-0.5, aim noise
// amplitude 0.1-skill*0.025 below 4).

namespace ExtraUtilities::Patch::UnitAggression
{
	namespace
	{
		namespace Addr = EngineAddresses::UnitAggression;

		constexpr std::uintptr_t kTaskOwnerOffset = 0x10; // UnitTask::me
		constexpr std::uintptr_t kTaskSkillOffset = 0x98; // UnitTask::skill

		constexpr std::array<std::uint8_t, 8> kSkillStore = { 0xF3, 0x0F, 0x11, 0x81, 0x98, 0x00, 0x00, 0x00 };

		std::unordered_map<std::uint32_t, float> g_overrides;
		std::unordered_map<std::uint32_t, float> g_loggedApplies;
		InlinePatch* g_site = nullptr;
		bool g_failed = false;

		void __cdecl ApplyOverride(std::uint8_t* task)
		{
			if (g_overrides.empty() || task == nullptr)
				return;
			auto* owner = *reinterpret_cast<BZR::GameObject**>(task + kTaskOwnerOffset);
			BZR::handle handle = 0;
			if (owner == nullptr || !Lua::GameObject::Detail::TryGetHandleFromObject(owner, handle))
				return;
			const auto it = g_overrides.find(handle);
			if (it == g_overrides.end())
				return;
			float* skill = reinterpret_cast<float*>(task + kTaskSkillOffset);
			// Change-only decision log: first time each (handle, value) lands.
			const auto logged = g_loggedApplies.find(handle);
			if (logged == g_loggedApplies.end() || logged->second != it->second)
			{
				g_loggedApplies[handle] = it->second;
				Logging::LogMessage("exu: unit aggression applied handle=%08X skill %.2f -> %.2f",
					static_cast<unsigned>(handle), *skill, it->second);
			}
			*skill = it->second;
		}

		__declspec(naked) void SkillStoreThunk()
		{
			__asm
			{
				movss dword ptr [ecx + 0x98], xmm0 // stolen store
				pushad
				pushfd
				push ecx
				call ApplyOverride
				add esp, 4
				popfd
				popad
				ret
			}
		}

		std::vector<std::uint8_t> CallTo(std::uintptr_t site, const void* target)
		{
			const std::int32_t rel = static_cast<std::int32_t>(
				reinterpret_cast<std::uintptr_t>(target) - (site + 5u));
			std::vector<std::uint8_t> bytes(kSkillStore.size(), 0x90);
			bytes[0] = 0xE8;
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		void RemoveSite() noexcept
		{
			delete g_site; // restores the stock store
			g_site = nullptr;
		}

		bool EnsureSite() noexcept
		{
			if (g_failed)
				return false;
			if (g_site != nullptr)
				return true;
			try
			{
				if (!RuntimeGate::IsSupported())
				{
					g_failed = true;
					Logging::LogMessage("exu: unit aggression unavailable; unsupported build");
					return false;
				}
				g_site = new (std::nothrow) InlinePatch(
					Addr::SkillStore,
					CallTo(Addr::SkillStore, reinterpret_cast<const void*>(&SkillStoreThunk)),
					BasicPatch::Status::INACTIVE,
					std::vector<std::uint8_t>(kSkillStore.begin(), kSkillStore.end()));
				if (g_site == nullptr || (g_site->SetStatus(true), !g_site->IsActive()))
				{
					Logging::LogMessage("exu: unit aggression unavailable; UnitTask::Execute skill store did not qualify");
					RemoveSite();
					g_failed = true;
					return false;
				}
				Logging::LogMessage("exu: unit aggression skill store site active");
				return true;
			}
			catch (...)
			{
				RemoveSite();
				g_failed = true;
				return false;
			}
		}

		void PruneDead() noexcept
		{
			for (auto it = g_overrides.begin(); it != g_overrides.end();)
				it = BZR::GameObject::GetObj(it->first) == nullptr ? g_overrides.erase(it) : std::next(it);
		}
	}

	bool SetDifficulty(std::uint32_t handle, float difficulty) noexcept
	{
		if (handle == 0 || !(difficulty >= kMinDifficulty && difficulty <= kMaxDifficulty) || !EnsureSite())
			return false;
		try
		{
			PruneDead();
			g_overrides[handle] = difficulty;
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	bool TryGetDifficulty(std::uint32_t handle, float& difficulty) noexcept
	{
		const auto it = g_overrides.find(handle);
		if (it == g_overrides.end())
			return false;
		if (BZR::GameObject::GetObj(handle) == nullptr)
		{
			g_overrides.erase(it);
			return false;
		}
		difficulty = it->second;
		return true;
	}

	// The next Execute tick stores the stock value again.
	bool Clear(std::uint32_t handle) noexcept
	{
		return g_overrides.erase(handle) != 0;
	}

	void Reset() noexcept
	{
		g_overrides.clear();
		g_loggedApplies.clear();
	}

	void Shutdown() noexcept
	{
		Reset();
		RemoveSite();
		g_failed = false;
	}
}
