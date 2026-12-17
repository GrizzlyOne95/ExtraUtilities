/* Copyright (C) 2026 GrizzlyOne95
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

// The stock artillery process fires a mortar well but only from a deployed
// unit that never moves: ShouldAttack needs the deployed state, DoAttack gives
// up on a target out of reach. Four slots of the ArtilleryFriend and
// ArtilleryEnemy vtables are replaced. A unit whose ODF does not opt in gets
// the stock functions. One that does keeps the stock firing, and drives with
// the stock rocket tank attack task, which the engine creates, saves and frees
// like any other.

#include "Game/MobileArtillery.h"

#include "Game/MobileArtilleryCore.h"
#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/MsvcRtti.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "bzr.h"

#include <Windows.h>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ExtraUtilities::MobileArtillery
{
	namespace
	{
		namespace Addr = EngineAddresses::MobileArtillery;
		namespace Odf = EngineAddresses::PathBlock; // ParameterDB functions

		using ProcessFn = void(__thiscall*)(void* process);
		using ShouldAttackFn = bool(__thiscall*)(void* process, int state);
		using FriendFn = bool(__thiscall*)(void* me, void* him);

		// UnitProcess
		constexpr std::size_t kNextState = 0x20;
		constexpr std::size_t kOwner = 0x34;
		constexpr std::size_t kTask = 0x38;
		constexpr std::size_t kTargetHandle = 0x3C;
		constexpr std::size_t kAttackTimeout = 0x7C; // ArtilleryProcess
		constexpr int kStateWait = 3;
		constexpr int kStateAttack = 7;
		// Craft
		constexpr std::size_t kCarrier = 0x1A0;
		constexpr std::size_t kCarrierWeapons = 0x18; // five of them
		constexpr std::size_t kHitOnMeTime = 0x1E8;
		constexpr std::size_t kLastVictim = 0x1F8;
		constexpr std::size_t kLastVictimTime = 0x1FC;
		constexpr std::size_t kSim = 0x230;
		constexpr std::size_t kSteer = 0xC4; // then pitch, strafe, throttle, jump, turbo
		// AiTask virtuals
		constexpr int kTaskDone = 6;
		constexpr int kTaskExecute = 7;

		struct Config
		{
			bool mobile = false;
			float range = Core::kDefaultRange;
		};

		struct Unit
		{
			BZR::handle me = 0;
			std::uint32_t target = 0;
			Core::State state;
			bool outOfReach = false;
		};

		std::unordered_map<std::string, Config> g_odf;
		std::unordered_map<void*, Unit> g_units; // by process, gone when its attack ends

		template <class T> T& Field(void* p, std::size_t offset) noexcept
		{
			return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p) + offset);
		}

		const float* Position(void* object)
		{
			void* sub = static_cast<std::uint8_t*>(object) + 0x18;
			return reinterpret_cast<const float*(__thiscall*)(void*)>((*static_cast<void***>(sub))[3])(sub);
		}

		bool ReadOdfSeh(const char* fileName, char (&mobile)[16], char (&range)[16]) noexcept
		{
			__try
			{
				if (reinterpret_cast<int(__cdecl*)(const char*)>(Odf::ResourceFileSize)(fileName) <= 0)
					return false;
				const auto hash = reinterpret_cast<std::uint32_t(__cdecl*)(const char*, std::uint32_t)>(Odf::ParameterHash);
				constexpr std::uint32_t seed = 0x811C9DC5u;
				void* db = nullptr;
				reinterpret_cast<void*(__thiscall*)(void*, const char*)>(Odf::ParameterDbOpen)(&db, fileName);
				if (db == nullptr)
					return false;
				const auto get = reinterpret_cast<const char*(__thiscall*)(void*, std::uint32_t, std::uint32_t)>(Odf::ParameterDbGetString);
				const std::uint32_t section = hash("GameObjectClass", seed);
				if (const char* value = get(&db, section, hash("mobileArtillery", seed)))
					strncpy_s(mobile, value, _TRUNCATE);
				if (const char* value = get(&db, section, hash("mobileArtilleryRange", seed)))
					strncpy_s(range, value, _TRUNCATE);
				reinterpret_cast<void(__thiscall*)(void*)>(Odf::ParameterDbClose)(&db);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		const Config& Lookup(void* owner)
		{
			void* sub = static_cast<std::uint8_t*>(owner) + 0x18;
			const auto* cls = static_cast<const std::uint8_t*>(
				reinterpret_cast<void*(__thiscall*)(void*)>((*static_cast<void***>(sub))[0])(sub));
			char odf[9] = {};
			for (int i = 0; cls != nullptr && i < 8 && cls[0x30 + i] != 0; ++i)
				odf[i] = static_cast<char>(std::tolower(cls[0x30 + i]));
			const std::string key(odf);
			const auto found = g_odf.find(key);
			if (found != g_odf.end())
				return found->second;

			Config config;
			char fileName[16] = {}, mobile[16] = {}, range[16] = {};
			std::snprintf(fileName, sizeof(fileName), "%s.odf", odf);
			if (odf[0] != '\0' && ReadOdfSeh(fileName, mobile, range))
			{
				config.mobile = std::atoi(mobile) != 0 || _stricmp(mobile, "true") == 0;
				const float value = static_cast<float>(std::atof(range));
				if (std::isfinite(value) && value > Core::kCreepNearest)
					config.range = value;
			}
			if (config.mobile)
				Logging::LogMessage("exu: mobile artillery: %s.odf, range %.0f", odf, config.range);
			return g_odf.emplace(key, config).first->second;
		}

		// Null when the stock code should run.
		const Config* Mobile(void* process)
		{
			void* owner = Field<void*>(process, kOwner);
			if (owner == nullptr || *BZR::Multiplayer::isNetGame)
				return nullptr;
			const Config& config = Lookup(owner);
			return config.mobile && Field<void*>(owner, kSim) != nullptr ? &config : nullptr;
		}

		void DeleteTask(void* process)
		{
			void*& task = Field<void*>(process, kTask);
			if (task != nullptr)
				reinterpret_cast<void*(__thiscall*)(void*, int)>((*static_cast<void***>(task))[0])(task, 1);
			task = nullptr;
		}

		void ClearControls(void* owner)
		{
			float* controls = &Field<float>(Field<void*>(owner, kSim), kSteer);
			for (int i : { 0, 2, 3, 4, 5 }) // pitch is the aim, kept between ticks
				controls[i] = 0.0f;
		}

		// Stock DoAttack takes the first weapon without checking there is one.
		bool HasWeapon(void* owner) noexcept
		{
			void* carrier = Field<void*>(owner, kCarrier);
			if (carrier == nullptr)
				return false;
			for (std::size_t i = 0; i < 5; ++i)
				if (Field<void*>(carrier, kCarrierWeapons + i * 4) != nullptr)
					return true;
			return false;
		}

		void Attack(void* process, const Config& config)
		{
			const auto stock = reinterpret_cast<ProcessFn>(Addr::DoAttack);
			void* owner = Field<void*>(process, kOwner);
			const std::uint32_t targetHandle = Field<std::uint32_t>(process, kTargetHandle);
			void* target = BZR::GameObject::GetObj(targetHandle);
			const auto isFriend = reinterpret_cast<FriendFn>(Addr::IsFriend);
			if (!HasWeapon(owner))
			{
				DeleteTask(process);
				ClearControls(owner);
				Field<int>(process, kNextState) = kStateWait;
				return;
			}
			if (target == nullptr || isFriend(owner, target))
			{
				DeleteTask(process);
				ClearControls(owner);
				stock(process); // says so and goes back to waiting
				return;
			}

			const float now = *reinterpret_cast<const float*>(EngineAddresses::Time::SimTimeSeconds);
			const float* a = Position(owner);
			const float ax = a[0], az = a[2];
			const float* b = Position(target);
			Core::Input in;
			in.now = now;
			in.distance = std::hypot(b[0] - ax, b[2] - az);
			in.range = config.range;
			in.hitOnMeAt = Field<float>(owner, kHitOnMeTime);
			if (Field<std::uint32_t>(owner, kLastVictim) == targetHandle)
				in.hitOnHimAt = Field<float>(owner, kLastVictimTime);

			Unit& unit = g_units[process];
			const BZR::handle me = BZR::GameObject::GetHandle(static_cast<BZR::GameObject*>(owner));
			if (unit.me != me || unit.target != targetHandle)
			{
				unit = {};
				unit.me = me;
				unit.target = targetHandle;
				Core::Begin(unit.state, in);
				DeleteTask(process); // it may be after the last target, or from a save
			}
			in.outOfReach = unit.outOfReach;
			unit.outOfReach = false;

			Field<float>(process, kAttackTimeout) = now + 30.0f; // this code decides instead
			if (Core::Step(unit.state, in))
			{
				if (Field<void*>(process, kTask) == nullptr)
					reinterpret_cast<ProcessFn>(Addr::RocketTankInitAttack)(process);
				void* task = Field<void*>(process, kTask);
				if (task == nullptr)
					return;
				void** vtable = *static_cast<void***>(task);
				if (reinterpret_cast<bool(__thiscall*)(void*)>(vtable[kTaskDone])(task))
					DeleteTask(process);
				else
					reinterpret_cast<ProcessFn>(vtable[kTaskExecute])(task);
				return;
			}

			DeleteTask(process);
			ClearControls(owner);
			const int before = Field<int>(process, kNextState);
			stock(process);
			Field<float>(Field<void*>(owner, kSim), kSteer + 8) = Core::Strafe(unit.state, now);
			if (before == 0 && Field<int>(process, kNextState) == kStateWait)
			{
				// Too high or too far for this mortar: keep the order, move closer.
				Field<int>(process, kNextState) = 0;
				unit.outOfReach = true;
			}
		}

		std::uintptr_t Previous(void* process, std::size_t offset) noexcept;

		void __fastcall DoAttackStub(void* process, void*)
		{
			if (const Config* config = Mobile(process))
				Attack(process, *config);
			else
				reinterpret_cast<ProcessFn>(Previous(process, 0x68))(process);
		}

		// Stock artillery has no task to free here; a mobile one may. An entry
		// alone proves nothing: a dead unit leaves one and its address is reused.
		void Clean(void* process, std::size_t offset)
		{
			g_units.erase(process);
			if (Mobile(process) != nullptr)
				DeleteTask(process);
			else
				reinterpret_cast<ProcessFn>(Previous(process, offset))(process);
		}

		void __fastcall CleanAttackStub(void* process, void*)
		{
			Clean(process, 0x64);
		}

		void __fastcall CleanSubAttackStub(void* process, void*)
		{
			Clean(process, 0xC4);
		}

		bool __fastcall ShouldAttackStub(void* process, void*, int state)
		{
			if (Mobile(process) == nullptr)
				return reinterpret_cast<ShouldAttackFn>(Previous(process, 0xE8))(process, state);
			// The rule of every wingman, but an ordered attack is not interrupted.
			return state != kStateAttack && reinterpret_cast<ShouldAttackFn>(Addr::OffensiveShouldAttack)(process, state);
		}

		// Any unit that did not opt in goes on to what the slot held before:
		// stock, or OpenShim's howitzer approach.
		struct Slot
		{
			const char* rtti;
			std::uintptr_t vtable;
			std::size_t offset;
			std::uintptr_t stock;
			void* stub;
			std::uintptr_t previous = 0;
			std::unique_ptr<InlinePatch> patch;
		};

		Slot g_slots[] = {
			{ "ArtilleryFriend", Addr::ArtilleryFriendVtable, 0x64, Addr::CleanAttack, &CleanAttackStub },
			{ "ArtilleryFriend", Addr::ArtilleryFriendVtable, 0x68, Addr::DoAttack, &DoAttackStub },
			{ "ArtilleryFriend", Addr::ArtilleryFriendVtable, 0xC4, Addr::CleanAttack, &CleanSubAttackStub },
			{ "ArtilleryFriend", Addr::ArtilleryFriendVtable, 0xE8, Addr::ShouldAttack, &ShouldAttackStub },
			{ "ArtilleryEnemy", Addr::ArtilleryEnemyVtable, 0x64, Addr::CleanAttack, &CleanAttackStub },
			{ "ArtilleryEnemy", Addr::ArtilleryEnemyVtable, 0x68, Addr::DoAttack, &DoAttackStub },
			{ "ArtilleryEnemy", Addr::ArtilleryEnemyVtable, 0xC4, Addr::CleanAttack, &CleanSubAttackStub },
			{ "ArtilleryEnemy", Addr::ArtilleryEnemyVtable, 0xE8, Addr::ShouldAttack, &ShouldAttackStub },
		};

		std::uintptr_t Previous(void* process, std::size_t offset) noexcept
		{
			const std::uintptr_t vtable = Field<std::uintptr_t>(process, 0);
			for (const Slot& slot : g_slots)
				if (slot.vtable == vtable && slot.offset == offset)
					return slot.previous;
			return 0; // not reached: only these two vtables hold the stubs
		}

		// Stock, or a hook in another loaded module.
		bool ReadSlotSeh(Slot& slot) noexcept
		{
			__try
			{
				char name[80] = {};
				MsvcRtti::ClassNameUnsafe(reinterpret_cast<void*>(const_cast<std::uintptr_t*>(&slot.vtable)), name);
				if (std::strcmp(name, slot.rtti) != 0)
					return false;
				const std::uintptr_t current = *reinterpret_cast<const std::uintptr_t*>(slot.vtable + slot.offset);
				HMODULE owner = nullptr;
				// Hooked again since: that hook may lead back to these stubs.
				if (slot.previous != 0 && current != slot.previous)
					return false;
				if (current != slot.stock &&
					(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
						 reinterpret_cast<const char*>(current), &owner) ||
						owner == GetModuleHandleA(nullptr)))
					return false;
				slot.previous = current;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}
	}

	void ResetMissionState() noexcept
	{
		g_odf.clear();
		g_units.clear();
	}

	// All eight slots or none: a unit that drives needs its task freed.
	void OnInit() noexcept
	{
		try
		{
			ResetMissionState();
			if (!RuntimeGate::IsSupported())
				return;
			for (Slot& slot : g_slots)
			{
				if (slot.patch != nullptr && slot.patch->IsActive())
					continue;
				slot.patch.reset();
				if (!ReadSlotSeh(slot))
				{
					Logging::LogMessage("exu: mobile artillery: %s+0x%X holds an unknown function; off", slot.rtti, static_cast<unsigned>(slot.offset));
					return;
				}
				std::vector<std::uint8_t> expected(sizeof(slot.previous));
				std::memcpy(expected.data(), &slot.previous, sizeof(slot.previous));
				slot.patch = std::make_unique<InlinePatch>(slot.vtable + slot.offset, reinterpret_cast<std::uintptr_t>(slot.stub),
					BasicPatch::Status::INACTIVE, expected);
			}
			bool all = true;
			for (Slot& slot : g_slots)
			{
				slot.patch->SetStatus(true);
				all = all && slot.patch->IsActive();
			}
			if (!all)
			{
				for (Slot& slot : g_slots)
					slot.patch->SetStatus(false);
				Logging::LogMessage("exu: mobile artillery: not every slot could be patched; off");
				return;
			}
			Logging::LogMessage("exu: mobile artillery: ready%s",
				g_slots[1].previous != g_slots[1].stock ? ", in front of another module's artillery hook" : "");
		}
		catch (...)
		{
		}
	}
}
