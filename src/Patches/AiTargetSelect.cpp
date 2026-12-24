/* Copyright (C) 2023-2026 VTrider
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

// AI target-selection callback.
//
// UnitProcess target acquisition is a virtual: OffensiveProcess::
// ChooseAttackTarget(float* rangeLimit) -> GameObject*, overridden only by
// ScoutProcess in the wingman family. Instead of detouring instructions we
// swap the vtable slot (+0xE4, slot 57) of the five wingman-family process
// vtables. Slot index, vtable addresses, and both implementation addresses
// were validated against the live GOG exe via RTTI + slot diff on 2026-07-12
// (see BZR-OpenShim reverse_engineering notes); everything is re-verified at
// install time and a mismatch aborts the patch for that slot.

#include "AiTargetSelect.h"

#include "bzr.h"
#include "Game/AiTargetScoreCore.h"
#include "Game/GameObjectHandle.h"
#include "Util/MsvcRtti.h"
#include "InlinePatch.h"
#include "LuaHelpers.h"
#include "LuaState.h"
#include "Util/Logging.h"
#include "Util/SehGuard.h"
#include "Util/EngineAddresses.generated.h"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>

namespace ExtraUtilities::Patch::AiTargetSelect
{
	namespace
	{
		using ChooseAttackTargetFn = BZR::GameObject*(__thiscall*)(void* process, float* rangeLimit);
		using VectorMagnitudeFn = float(__cdecl*)(const float* vector);

		// Validated 2026-07-12 against GOG battlezone98redux.exe (image base 0x400000).
		constexpr uintptr_t kSlotByteOffset = 0xE4; // vtable slot 57
		const uintptr_t& kSharedImplAddr = EngineAddresses::AiTargetSelect::OffensiveProcess_ChooseAttackTarget; // OffensiveProcess::ChooseAttackTarget
		const uintptr_t& kScoutImplAddr = EngineAddresses::AiTargetSelect::ScoutProcess_ChooseAttackTarget; // ScoutProcess::ChooseAttackTarget

		// Offset of the searching GameObject inside the process, taken from the
		// verified disassembly of both implementations (mov edx,[ecx+0x34]).
		constexpr uintptr_t kProcessOwnerOffset = 0x34;
		const uintptr_t& kVectorMagnitudeAddr = EngineAddresses::AiTargetSelect::VectorMagnitude;

		// These are the six distance evaluations inside the two stock target
		// searches. Replacing only their call destinations lets us adjust the
		// comparison metric without replaying the engine's eligibility filters,
		// category precedence, range search, or result assignment.
		struct ScoreCallPatch
		{
			uintptr_t callSite;
			uint8_t lane;
			// Retargets the call's rel32 operand; created once the site is
			// verified to call kVectorMagnitudeAddr.
			std::unique_ptr<InlinePatch> patch;
		};

		ScoreCallPatch g_scoreCalls[] = {
			{ EngineAddresses::AiTargetSelect::ScoreCall0, 0 }, { EngineAddresses::AiTargetSelect::ScoreCall1, 1 }, { EngineAddresses::AiTargetSelect::ScoreCall2, 2 },
			{ EngineAddresses::AiTargetSelect::ScoreCall3, 0 }, { EngineAddresses::AiTargetSelect::ScoreCall4, 1 }, { EngineAddresses::AiTargetSelect::ScoreCall5, 2 },
		};

		BZR::GameObject* __fastcall HookShared(void* process, void* edx, float* rangeLimit);
		BZR::GameObject* __fastcall HookScout(void* process, void* edx, float* rangeLimit);

		struct SlotPatch
		{
			const char* rttiName;
			uintptr_t vftableVa;
			uintptr_t expectedImpl;
			void* hookFn;
			// Writes hookFn into the slot; created once RTTI and the current
			// implementation are verified.
			std::unique_ptr<InlinePatch> patch;
		};

		SlotPatch g_slots[] = {
			{ ".?AVWingmanProcess@@",    EngineAddresses::AiTargetSelect::WingmanProcess_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVRocketTankProcess@@", EngineAddresses::AiTargetSelect::RocketTankProcess_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVTankProcess@@",       EngineAddresses::AiTargetSelect::TankProcess_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVBomberProcess@@",     EngineAddresses::AiTargetSelect::BomberProcess_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVScoutProcess@@",      EngineAddresses::AiTargetSelect::ScoutProcess_vftable, kScoutImplAddr,  reinterpret_cast<void*>(&HookScout),  nullptr },
			// The classes live units use; each carries its own copy of the slot.
			{ ".?AVRocketTankEnemy@@",   EngineAddresses::AiTargetSelect::RocketTankEnemy_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVRocketTankFriend@@",  EngineAddresses::AiTargetSelect::RocketTankFriend_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVTankEnemy@@",         EngineAddresses::AiTargetSelect::TankEnemy_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVTankFriend@@",        EngineAddresses::AiTargetSelect::TankFriend_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVBomberEnemy@@",       EngineAddresses::AiTargetSelect::BomberEnemy_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVBomberFriend@@",      EngineAddresses::AiTargetSelect::BomberFriend_vftable, kSharedImplAddr, reinterpret_cast<void*>(&HookShared), nullptr },
			{ ".?AVScoutEnemy@@",        EngineAddresses::AiTargetSelect::ScoutEnemy_vftable, kScoutImplAddr,  reinterpret_cast<void*>(&HookScout),  nullptr },
			{ ".?AVScoutFriend@@",       EngineAddresses::AiTargetSelect::ScoutFriend_vftable, kScoutImplAddr,  reinterpret_cast<void*>(&HookScout),  nullptr },
		};

		bool g_inCallback = false;
		bool g_inScoreCallback = false;
		int g_scoreSearchDepth = 0;

		using Lua::GameObject::Detail::TryGetHandleFromObject;
		using Lua::GameObject::Detail::TryResolveHandleValue;

		float DispatchScore(const float* vector,
		                    BZR::GameObject* owner,
		                    BZR::GameObject* candidate,
		                    int lane,
		                    float maxRangeSq)
		{
			const float baseDistanceSq = reinterpret_cast<VectorMagnitudeFn>(
				kVectorMagnitudeAddr)(vector);
			if (!scoreDispatchEnabled || g_scoreSearchDepth <= 0 || g_inScoreCallback ||
				!std::isfinite(baseDistanceSq) ||
				owner == nullptr || candidate == nullptr)
			{
				return baseDistanceSq;
			}
			// Preserve the stock hard range gates. Lane 2 additionally has the
			// engine's explicit 70 m eligibility cap before its final comparison.
			if ((std::isfinite(maxRangeSq) && baseDistanceSq > maxRangeSq) ||
				(lane == 2 && baseDistanceSq > AiTargetScoreCore::kBuildingRangeSq))
			{
				return baseDistanceSq;
			}
			const float baseDistance = std::sqrt((std::max)(0.0f, baseDistanceSq));

			lua_State* L = Lua::state;
			if (L == nullptr)
			{
				return baseDistanceSq;
			}

			BZR::handle ownerHandle = 0;
			BZR::handle candidateHandle = 0;
			if (!TryGetHandleFromObject(owner, ownerHandle) ||
				!TryGetHandleFromObject(candidate, candidateHandle))
			{
				return baseDistanceSq;
			}

			StackGuard guard(L);
			lua_getglobal(L, "exu");
			if (!lua_istable(L, -1))
			{
				return baseDistanceSq;
			}
			lua_getfield(L, -1, "AiTargetScore");
			if (!lua_isfunction(L, -1))
			{
				return baseDistanceSq;
			}

			lua_pushlightuserdata(L, reinterpret_cast<void*>(ownerHandle));
			lua_pushlightuserdata(L, reinterpret_cast<void*>(candidateHandle));
			lua_pushnumber(L, baseDistance);
			lua_pushinteger(L, lane);

			g_inScoreCallback = true;
			const int status = lua_pcall(L, 4, 1, 0);
			g_inScoreCallback = false;
			if (status != 0)
			{
				LuaCheckStatus(status, L, "Extra Utilities AiTargetScore error:\n%s");
				return baseDistanceSq;
			}

			if (lua_isboolean(L, -1) && !lua_toboolean(L, -1))
			{
				return FLT_MAX;
			}
			if (!lua_isnumber(L, -1))
			{
				return baseDistanceSq;
			}

			const double adjusted = lua_tonumber(L, -1);
			if (!std::isfinite(adjusted))
			{
				return baseDistanceSq;
			}
			return AiTargetScoreCore::ToEngineScore(adjusted, maxRangeSq, lane);
		}

		// At each patched call site EBP is still the stock target-search frame:
		// [ebp+8] is the searching GameObject and [ebp-0x5C] is the candidate
		// ([ebp-0x60] is the best distance so far, a float).
		// The original vector argument remains on the caller's stack for its
		// post-call `add esp,4`, so each stub returns without consuming it.
		static void __declspec(naked) ScoreLane0Stub()
		{
			__asm
			{
				mov eax, dword ptr [ebp+0x0C]
				push dword ptr [eax]
				push 0
				push dword ptr [ebp-0x5C]
				push dword ptr [ebp+8]
				mov eax, dword ptr [esp+0x14]
				push eax
				call DispatchScore
				add esp, 0x14
				ret
			}
		}

		static void __declspec(naked) ScoreLane1Stub()
		{
			__asm
			{
				mov eax, dword ptr [ebp+0x0C]
				push dword ptr [eax]
				push 1
				push dword ptr [ebp-0x5C]
				push dword ptr [ebp+8]
				mov eax, dword ptr [esp+0x14]
				push eax
				call DispatchScore
				add esp, 0x14
				ret
			}
		}

		static void __declspec(naked) ScoreLane2Stub()
		{
			__asm
			{
				mov eax, dword ptr [ebp+0x0C]
				push dword ptr [eax]
				push 2
				push dword ptr [ebp-0x5C]
				push dword ptr [ebp+8]
				mov eax, dword ptr [esp+0x14]
				push eax
				call DispatchScore
				add esp, 0x14
				ret
			}
		}

		void* ScoreStubForLane(uint8_t lane)
		{
			switch (lane)
			{
			case 0: return reinterpret_cast<void*>(&ScoreLane0Stub);
			case 1: return reinterpret_cast<void*>(&ScoreLane1Stub);
			default: return reinterpret_cast<void*>(&ScoreLane2Stub);
			}
		}

		std::array<uint8_t, 4> ToBytes(uint32_t value)
		{
			std::array<uint8_t, 4> bytes{};
			std::memcpy(bytes.data(), &value, sizeof(value));
			return bytes;
		}

		// Reads the rel32 operand of an E8 call; plain data only, so it can sit
		// in an SEH frame.
		bool TryReadRelativeCall(uintptr_t callSite, int32_t& outRelative) noexcept
		{
			const auto* site = reinterpret_cast<const uint8_t*>(callSite);
			__try
			{
				if (site[0] != 0xE8)
				{
					return false;
				}
				std::memcpy(&outRelative, site + 1, sizeof(outRelative));
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		// Creates the rel32 retarget for one score call after checking the
		// site still calls the engine's vector magnitude.
		bool PrepareScoreCallPatch(ScoreCallPatch& call)
		{
			if (call.patch != nullptr)
			{
				return true;
			}

			int32_t existingRel = 0;
			if (!TryReadRelativeCall(call.callSite, existingRel) ||
				call.callSite + 5 + existingRel != kVectorMagnitudeAddr)
			{
				return false;
			}

			const intptr_t displacement =
				reinterpret_cast<uintptr_t>(ScoreStubForLane(call.lane)) - (call.callSite + 5);
			if (displacement < INT32_MIN || displacement > INT32_MAX)
			{
				return false;
			}

			const auto expected = ToBytes(static_cast<uint32_t>(existingRel));
			call.patch = std::make_unique<InlinePatch>(
				call.callSite + 1,
				static_cast<int32_t>(displacement),
				BasicPatch::Status::INACTIVE,
				std::vector<uint8_t>(expected.begin(), expected.end()));
			return true;
		}

		bool InstallScoreCalls()
		{
			if (!RuntimeGate::IsSupported())
			{
				return false;
			}

			int installed = 0;
			for (ScoreCallPatch& call : g_scoreCalls)
			{
				if (!PrepareScoreCallPatch(call))
				{
					break;
				}
				call.patch->SetStatus(true);
				if (!call.patch->IsActive())
				{
					break;
				}
				++installed;
			}

			const bool succeeded = installed == static_cast<int>(std::size(g_scoreCalls));
			if (!succeeded)
			{
				// All six evaluations must agree on the metric, or none.
				for (ScoreCallPatch& call : g_scoreCalls)
				{
					if (call.patch != nullptr)
					{
						call.patch->SetStatus(false);
					}
				}
			}
			Logging::LogMessage("[EXU::AiTargetSelect] installed %d/%d native candidate-score call hooks",
				succeeded ? installed : 0, static_cast<int>(std::size(g_scoreCalls)));
			return succeeded;
		}

		bool TryReadRttiName(uintptr_t vftableVa, char* buffer, size_t bufferLen)
		{
			__try
			{
				const auto* vftable = reinterpret_cast<const MsvcRtti::CompleteObjectLocator* const*>(vftableVa);
				const char* name = vftable[-1]->pTypeDescriptor->name;
				for (size_t i = 0; i + 1 < bufferLen; ++i)
				{
					buffer[i] = name[i];
					if (name[i] == '\0')
					{
						return true;
					}
				}
				buffer[bufferLen - 1] = '\0';
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool TryReadSlot(uintptr_t slotVa, uintptr_t& outValue)
		{
			__try
			{
				outValue = *reinterpret_cast<const uintptr_t*>(slotVa);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool TryGetProcessOwner(void* process, BZR::GameObject** outOwner)
		{
			__try
			{
				*outOwner = *reinterpret_cast<BZR::GameObject**>(
					reinterpret_cast<uint8_t*>(process) + kProcessOwnerOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool TryGetHorizontalDistanceSqSeh(BZR::GameObject* first,
		                                BZR::GameObject* second,
		                                float& outDistanceSq)
		{
			using GetPositionFn = const float*(__thiscall*)(void* attachable);
			__try
			{
				auto* firstAttachable = reinterpret_cast<uint8_t*>(first) + 0x18;
				auto* secondAttachable = reinterpret_cast<uint8_t*>(second) + 0x18;
				auto** firstVtable = *reinterpret_cast<void***>(firstAttachable);
				auto** secondVtable = *reinterpret_cast<void***>(secondAttachable);
				const auto firstGetPosition = reinterpret_cast<GetPositionFn>(firstVtable[3]);
				const auto secondGetPosition = reinterpret_cast<GetPositionFn>(secondVtable[3]);
				const float* firstPosition = firstGetPosition(firstAttachable);
				const float* secondPosition = secondGetPosition(secondAttachable);
				const float dx = firstPosition[0] - secondPosition[0];
				const float dz = firstPosition[2] - secondPosition[2];
				outDistanceSq = (dx * dx) + (dz * dz);
				return std::isfinite(outDistanceSq);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool TryGetHorizontalDistanceSq(BZR::GameObject* first,
		                                BZR::GameObject* second,
		                                float& outDistanceSq)
		{
			return Seh::CatchCpp("TryGetHorizontalDistanceSq", [&] { return TryGetHorizontalDistanceSqSeh(first, second, outDistanceSq); }, false);
		}

		BZR::GameObject* Dispatch(void* process, float* rangeLimit, ChooseAttackTargetFn original)
		{
			// Read once: the scorer may switch scoring off during the search.
			const bool scored = scoreDispatchEnabled;
			if (scored)
			{
				++g_scoreSearchDepth;
			}
			BZR::GameObject* candidate = original(process, rangeLimit);
			if (scored)
			{
				--g_scoreSearchDepth;
			}
			if (scored && candidate != nullptr && rangeLimit != nullptr)
			{
				BZR::GameObject* scoringOwner = nullptr;
				float physicalDistanceSq = 0.0f;
				if (TryGetProcessOwner(process, &scoringOwner) && scoringOwner != nullptr &&
					TryGetHorizontalDistanceSq(scoringOwner, candidate, physicalDistanceSq))
				{
					// The search compares adjusted scores, but downstream engine code
					// still receives the winner's real squared distance.
					*rangeLimit = physicalDistanceSq;
				}
			}

			if (!dispatchEnabled || g_inCallback)
			{
				return candidate;
			}

			lua_State* L = Lua::state;
			if (L == nullptr)
			{
				return candidate;
			}

			BZR::GameObject* owner = nullptr;
			BZR::handle ownerHandle = 0;
			if (!TryGetProcessOwner(process, &owner) || owner == nullptr ||
				!TryGetHandleFromObject(owner, ownerHandle))
			{
				return candidate;
			}

			BZR::handle candidateHandle = 0;
			if (candidate != nullptr && !TryGetHandleFromObject(candidate, candidateHandle))
			{
				return candidate;
			}

			StackGuard guard(L);
			lua_getglobal(L, "exu");
			if (!lua_istable(L, -1))
			{
				return candidate;
			}
			lua_getfield(L, -1, "AiTargetSelect");
			if (!lua_isfunction(L, -1))
			{
				return candidate;
			}

			lua_pushlightuserdata(L, reinterpret_cast<void*>(ownerHandle));
			if (candidateHandle != 0)
			{
				lua_pushlightuserdata(L, reinterpret_cast<void*>(candidateHandle));
			}
			else
			{
				lua_pushnil(L);
			}
			if (rangeLimit != nullptr)
			{
				lua_pushnumber(L, *rangeLimit);
			}
			else
			{
				lua_pushnil(L);
			}

			g_inCallback = true;
			const int status = lua_pcall(L, 3, 1, 0);
			g_inCallback = false;
			if (status != 0)
			{
				LuaCheckStatus(status, L, "Extra Utilities AiTargetSelect error:\n%s");
				return candidate;
			}

			BZR::GameObject* result = candidate;
			if (lua_isboolean(L, -1) && !lua_toboolean(L, -1))
			{
				// Explicit veto: report no target this scan.
				result = nullptr;
			}
			else if (lua_isuserdata(L, -1))
			{
				const BZR::handle overrideHandle =
					reinterpret_cast<BZR::handle>(lua_touserdata(L, -1));
				// Only a handle whose object round-trips back to the same
				// handle is accepted; anything else is ignored.
				BZR::handle resolvedHandle = 0;
				BZR::GameObject* overrideObject = nullptr;
				if (TryResolveHandleValue(overrideHandle, resolvedHandle, overrideObject))
				{
					result = overrideObject;
				}
			}

			return result;
		}

		BZR::GameObject* __fastcall HookShared(void* process, void* /*edx*/, float* rangeLimit)
		{
			return Dispatch(process, rangeLimit, reinterpret_cast<ChooseAttackTargetFn>(kSharedImplAddr));
		}

		BZR::GameObject* __fastcall HookScout(void* process, void* /*edx*/, float* rangeLimit)
		{
			return Dispatch(process, rangeLimit, reinterpret_cast<ChooseAttackTargetFn>(kScoutImplAddr));
		}
	}

	// exu.dll is unloaded whenever the mission Lua state closes, so patched
	// slots MUST be restored on detach: a vtable entry pointing into a freed
	// module crashes the next AI target scan, and a later reload would see an
	// unexpected slot value and refuse to re-patch, leaving the dangling
	// pointer permanent.
	void Uninstall()
	{
		dispatchEnabled = false;
		scoreDispatchEnabled = false;
		for (ScoreCallPatch& call : g_scoreCalls)
		{
			if (call.patch != nullptr)
			{
				call.patch->SetStatus(false);
			}
		}
		for (SlotPatch& slot : g_slots)
		{
			if (slot.patch != nullptr)
			{
				slot.patch->SetStatus(false);
			}
		}
	}

	// The patches are ordinary BasicPatch objects: build-gated, unloaded with
	// every other patch when the Lua state closes, reset to off by the mission
	// reset, and never restored over another module's later patch. They are
	// created on first use, after RTTI and the current slot value are checked.
	bool Install()
	{
		if (!RuntimeGate::IsSupported())
		{
			return false;
		}

		int patchedCount = 0;
		for (SlotPatch& slot : g_slots)
		{
			if (slot.patch == nullptr)
			{
				char rttiName[64] = {};
				if (!TryReadRttiName(slot.vftableVa, rttiName, sizeof(rttiName)) ||
					strcmp(rttiName, slot.rttiName) != 0)
				{
					Logging::LogMessage(
						"[EXU::AiTargetSelect] RTTI mismatch for %s at 0x%08X (got '%s'); slot skipped",
						slot.rttiName, static_cast<unsigned>(slot.vftableVa), rttiName);
					continue;
				}

				const uintptr_t slotVa = slot.vftableVa + kSlotByteOffset;
				uintptr_t current = 0;
				if (!TryReadSlot(slotVa, current) || current != slot.expectedImpl)
				{
					Logging::LogMessage(
						"[EXU::AiTargetSelect] slot value mismatch for %s (got 0x%08X expected 0x%08X); slot skipped",
						slot.rttiName, static_cast<unsigned>(current), static_cast<unsigned>(slot.expectedImpl));
					continue;
				}

				const auto expected = ToBytes(static_cast<uint32_t>(slot.expectedImpl));
				slot.patch = std::make_unique<InlinePatch>(
					slotVa,
					reinterpret_cast<uintptr_t>(slot.hookFn),
					BasicPatch::Status::INACTIVE,
					std::vector<uint8_t>(expected.begin(), expected.end()));
			}

			slot.patch->SetStatus(true);
			if (slot.patch->IsActive())
			{
				++patchedCount;
			}
		}

		const bool succeeded = patchedCount == static_cast<int>(std::size(g_slots));
		Logging::LogMessage(
			"[EXU::AiTargetSelect] installed %d/%d ChooseAttackTarget slot hooks",
			patchedCount, static_cast<int>(std::size(g_slots)));
		return succeeded;
	}
}

namespace ExtraUtilities::Lua::Patches
{
	int SetAiTargetSelectEnabled(lua_State* L)
	{
		const bool enabled = lua_toboolean(L, 1) != 0;
		bool ok = true;
		if (enabled)
		{
			ok = Patch::AiTargetSelect::Install();
		}
		Patch::AiTargetSelect::dispatchEnabled = enabled && ok;
		lua_pushboolean(L, (enabled ? (ok ? 1 : 0) : 1));
		return 1;
	}

	int GetAiTargetSelectEnabled(lua_State* L)
	{
		lua_pushboolean(L, Patch::AiTargetSelect::dispatchEnabled ? 1 : 0);
		return 1;
	}

	int SetAiTargetScoringEnabled(lua_State* L)
	{
		const bool enabled = lua_toboolean(L, 1) != 0;
		bool ok = true;
		if (enabled)
		{
			ok = Patch::AiTargetSelect::Install() &&
				 Patch::AiTargetSelect::InstallScoreCalls();
		}
		Patch::AiTargetSelect::scoreDispatchEnabled = enabled && ok;
		lua_pushboolean(L, enabled ? (ok ? 1 : 0) : 1);
		return 1;
	}

	int GetAiTargetScoringEnabled(lua_State* L)
	{
		lua_pushboolean(L, Patch::AiTargetSelect::scoreDispatchEnabled ? 1 : 0);
		return 1;
	}
}
