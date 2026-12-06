// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

// Producer build control (exu.CancelBuild/FinishBuild/Get|SetBuildTimeLeft/
// GetBuildingOdf), Scavenger scrap hold (exu.Get|Set{Cur,Max}ScrapHold) and the
// rest of the current AI command (exu.GetCurrentParam/When/Where).
//
// Engine facts, all confirmed in the GOG 2.2.301 executable (Ghidra project
// /battlezone98redux.exe-007c64) unless marked 1.5:
//
// Producer (RTTI .?AVProducer@@; Recycler, Factory, Armory, ConstructionRig derive from it)
//   +0x300 buildClass (GameObjectClass*), +0x304 build time left (float seconds)
//     StartBuild 0x5AECB0: "this[0xc0] = cls; this[0xc1] = *(cls + 0x54)" (buildTime)
//     UpdateBuild 0x5AEE30: "+0x304 -= dt; if (+0x304 < 0) (*(vtable + 0xA8))(this)"
//     CancelBuild 0x5AED80: "if (this[0xc0] == 0) return false;" then refunds via team +0x174, clears +0x300
//     FinishBuild 0x5AF160 (vtable +0xA8 of Producer/Recycler/Factory/ConstructionRig,
//       Armory overrides with 0x4732C0): creates the object, clears this[0xc0]
//     IsBusy 0x4723D0: deployedBuilder byte +0x308 && !IsDeployed() -> false; else buildClass != 0
//     Simulate 0x5AC580 (slot +0x3C of Producer/Factory/Armory/ConstructionRig; Recycler's
//       0x5B2E50 tail-calls it): "switch (+0x228) ... case 2: if (IsBusy()) UpdateBuild();"
//       ConstructionRig ctor 0x49C940 sets +0x308 = 0, and BuildGoto ctor 0x49DFA0 calls StartBuild.
//   GameObjectClass +0x54 buildTime: UpdateBuild 0x5AEE30 passes "+0x304 / *(+0x300 + 0x54)"
//     clamped to 1 to the ConstructionBlob render list (AddBlob 0x49C0A0).
//   No GameObject exists mid-build: UpdateBuild only feeds that blob; FinishBuild creates the
//     object (1.5 Producer::FinishBuild 004ab3f5 -> GameObjectClass::Build; 1.5
//     Producer::UpdateBuild 004ab2b0 -> ConstructionBlob::AddBlob). exu.IsUnderConstruction and
//     exu.GetActiveConstructions therefore report the producer, not the future object.
//   ConstructionRig +0x378 construction MAT_3D: GetConstructionMatrix 0x49D0B0 copies 0x40 bytes
//     from it; UpdateBuild/FinishBuild build at this matrix (vtable +0xAC / +0xA8).
//   Primary vtable slot +0xA8 read from the PE: Producer 0x8860C4, Recycler 0x886454,
//   Factory 0x879388, ConstructionRig 0x877994 -> 0x5AF160; Armory 0x875CB0 -> 0x4732C0.
//
// Scavenger (RTTI .?AVScavenger@@, vtable 0x886FE8)
//   +0x300 maxScrap (int), +0x304 scrapHeld (int)
//     ctor 0x5C1D90: "this[0xc0] = *(cls + 0x5F0); this[0xc1] = 0"
//     GetAmmoGauge 0x5C1D60: "(float)*(int*)(+0x304) / (float)*(int*)(+0x300)"
//     Save 0x5C2C30 writes only +0x304 ("scrapHeld"); Load 0x5C2BA0 reads only +0x304,
//     so maxScrap returns to the ODF value on load.
//   1.5: Scavenger::LoadScrap clamps to [0, maxScrap] (0x45a051).
//
// GameObject current command AiCmdInfo at +0xA8 (size 0x20; nextCmd at +0xC8)
//   SetCommand(AiCmdInfo*) 0x4DBAF0: "if (*(param_1 + 0xd4)) FUN_00460600(...); copy 8 dwords to param_1 + 200"
//   GetCurrentCommand 0x504130 -> 0x5CB5C0 reads +0xAC; GetCurrentWho 0x504170 -> 0x5CB5F0 reads +0xB0
//   Lua Build 0x504A70 -> 0x5CC660: what = 0x15, who = 0, where = 0, param = GameObjectClass*
//     sign-extended, when left unset (stack garbage)
//   Lua BuildAt -> 0x5CC6E0: what = 0x15, where = new anonymous AiPath (0x460490), param = class
//   Lua SetCommand 0x504230: a string param goes through GameObjectClass::Find (FUN_004ff060)
//   AiPath { const char* label @0; int count @4; float* points @8 ({x, z} pairs) }
//
// Build-menu selection (exu.GetSelectedBuildOption); ModeList layout in ModeListLayout.h.
//   ControlPanel::Render 0x4A08E0 copies the first selected object's 13 ModeList dwords to
//     its own panel+0x113C every frame (lines 796-802), so the panel highlight is that object's.
//   ConstructionRig::SetActiveMode 0x49D0E0 / Armory::SetActiveMode 0x472C10, class value
//     (> 0x1A): SetActive(FindMode(cls)) on the object's ModeList and return false, so the
//     panel stays open with the item highlighted until placement / target is confirmed.
//   Producer::SetActiveMode 0x5AEAB0 (Recycler, Factory): class value -> SetCommand(CMD_BUILD)
//     and return true, so the panel closes (SelectNone); no pending selection exists.
//   Deselect (vtable slot 9): rig 0x49CCD0 and Armory 0x472650 call SetActive(0); Armory
//     also resets its page +0x378 (0 main, 1..4 cannons/rockets/mortars/specials).

#include "Game/ProducerScrap.h"
#include "Game/ProducerScrapCore.h"
#include "Game/ModeListLayout.h"
#include "LuaCppBarrier.h"
#include "LuaHelpers.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/FeatureQualification.h"
#include "Util/MsvcRtti.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>

namespace ExtraUtilities::Lua::ProducerScrap
{
	namespace
	{
		namespace Core = ExtraUtilities::ProducerScrapCore;

		constexpr std::uintptr_t kBuildClassOffset = 0x300;     // Producer, see header comment
		constexpr std::uintptr_t kBuildTimeOffset = 0x304;      // Producer
		constexpr std::uintptr_t kMaxScrapOffset = 0x300;       // Scavenger
		constexpr std::uintptr_t kCurScrapOffset = 0x304;       // Scavenger
		constexpr std::uintptr_t kFinishBuildSlot = 0xA8;       // primary vtable
		constexpr std::uintptr_t kDeployStateOffset = 0x228;    // Craft deploy state (0=undeployed, 1=deploying, 2=deployed, 3=undeploying; Craft::IsDeployed 0x4AE300 / IsUndeployed 0x4AE380 / Producer::Simulate 0x5AC580)
		constexpr std::int32_t kDeployStateUndeployed = 0;
		constexpr std::int32_t kDeployStateDeploying = 1;
		constexpr std::int32_t kDeployStateDeployed = 2;        // the only case that calls UpdateBuild
		constexpr std::uintptr_t kClassOdfOffset = 0x30;        // GameObjectClass, 8 chars
		constexpr std::uintptr_t kClassBuildTimeOffset = 0x54;  // GameObjectClass buildTime (float seconds)
		constexpr std::uintptr_t kRigMatrixOffset = 0x378;      // ConstructionRig construction MAT_3D
		constexpr std::uintptr_t kCurrentCommandOffset = 0xA8;  // GameObject AiCmdInfo
		constexpr std::int32_t kCmdBuild = 0x15;
		constexpr std::size_t kMaxLabel = 64;
		constexpr std::uint32_t kLastNamedMode = 0x1A;          // ModeList values above are GameObjectClass*
		constexpr std::uintptr_t kArmoryPageOffset = 0x378;     // Armory::SetActiveMode 0x472C10

		struct AiCmdInfoLayout
		{
			std::int32_t priority;  // 0x00
			std::int32_t what;      // 0x04 (GetCurrentCommand reads obj +0xAC)
			std::uint32_t who;      // 0x08 (GetCurrentWho reads obj +0xB0)
			const void* where;      // 0x0C AiPath*
			float when;             // 0x10
			std::uint32_t pad;      // 0x14
			std::int64_t param;     // 0x18 GameObjectClass* sign-extended for Build/BuildAt
		};
		static_assert(offsetof(AiCmdInfoLayout, what) == 0x04);
		static_assert(offsetof(AiCmdInfoLayout, who) == 0x08);
		static_assert(offsetof(AiCmdInfoLayout, when) == 0x10);
		static_assert(offsetof(AiCmdInfoLayout, param) == 0x18);
		static_assert(sizeof(AiCmdInfoLayout) == 0x20);

		struct AiPathView
		{
			const char* label;      // 0x00 0 for an anonymous path
			std::int32_t count;     // 0x04
			const float* points;    // 0x08 {x, z} pairs
		};
		static_assert(offsetof(AiPathView, count) == 0x04);
		static_assert(offsetof(AiPathView, points) == 0x08);

		using CancelBuildFn = bool(__thiscall*)(void*);
		using FinishBuildFn = void*(__thiscall*)(void*);
		using IsBusyFn = bool(__thiscall*)(void*);
		using TerrainHeightAtFn = double(__cdecl*)(double x, double z);

		unsigned char* Bytes(void* p) noexcept { return static_cast<unsigned char*>(p); }
		template <typename T> T& Field(void* obj, std::uintptr_t offset) noexcept
		{
			return *reinterpret_cast<T*>(Bytes(obj) + offset);
		}

		// The build-event anchors cover the three producer entry points called here;
		// the result cannot change within a process.
		bool ProducerCallsQualified() noexcept
		{
			static int qualified = -1;
			if (qualified < 0) qualified = QualifyFeature("Build events ", 4) && QualifyFeature("Producer scrap ", 1) ? 1 : 0;
			return qualified == 1;
		}

		// Remote replicas in a net game must not create or refund: the owner does that.
		bool IsLocalAuthorityUnsafe(void* obj) noexcept
		{
			return !*BZR::Multiplayer::isNetGame ||
				Bytes(obj)[BZR::Ownership::distributedObjectOffset + BZR::Ownership::stateOffset] == BZR::Ownership::stateLocal;
		}

		bool IsCraftUnsafe(void* obj) { return MsvcRtti::HasBaseUnsafe(obj, ".?AVCraft@@"); }
		bool IsProducerUnsafe(void* obj) { return MsvcRtti::HasBaseUnsafe(obj, ".?AVProducer@@"); }
		bool IsRigUnsafe(void* obj) { return MsvcRtti::HasBaseUnsafe(obj, ".?AVConstructionRig@@"); }
		bool IsScavengerUnsafe(void* obj) { return MsvcRtti::HasBaseUnsafe(obj, ".?AVScavenger@@"); }

		bool ReadDeployStateSeh(void* obj, std::int32_t& deployState) noexcept
		{
			__try
			{
				if (!IsCraftUnsafe(obj)) return false;
				deployState = Field<std::int32_t>(obj, kDeployStateOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool ReadClassOdfUnsafe(const void* cls, char (&out)[9])
		{
			if (!cls || !MsvcRtti::HasBaseUnsafe(cls, ".?AVGameObjectClass@@")) return false;
			return Core::DecodeOdf8(static_cast<const unsigned char*>(cls) + kClassOdfOffset, out);
		}

		bool ReadBuildSeh(void* obj, void*& cls, float& timeLeft) noexcept
		{
			__try
			{
				if (!IsProducerUnsafe(obj)) return false;
				cls = Field<void*>(obj, kBuildClassOffset);
				timeLeft = Field<float>(obj, kBuildTimeOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool WriteBuildTimeSeh(void* obj, float seconds) noexcept
		{
			__try
			{
				if (!IsProducerUnsafe(obj) || !Field<void*>(obj, kBuildClassOffset)) return false;
				Field<float>(obj, kBuildTimeOffset) = seconds;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool ReadBuildingOdfSeh(void* obj, char (&out)[9]) noexcept
		{
			__try
			{
				if (!IsProducerUnsafe(obj)) return false;
				return ReadClassOdfUnsafe(Field<void*>(obj, kBuildClassOffset), out);
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool CancelBuildSeh(void* obj) noexcept
		{
			__try
			{
				if (!IsProducerUnsafe(obj) || !IsLocalAuthorityUnsafe(obj) || !Field<void*>(obj, kBuildClassOffset)) return false;
				return reinterpret_cast<CancelBuildFn>(EngineAddresses::ProducerEvents::CancelBuild)(obj);
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		// ok is false when nothing was finished; created is null for an Armory launch.
		bool FinishBuildSeh(void* obj, void*& created) noexcept
		{
			created = nullptr;
			__try
			{
				if (!IsProducerUnsafe(obj) || !IsLocalAuthorityUnsafe(obj)) return false;
				// Same gate as the engine's own completion: simulate 0x5AC580 calls UpdateBuild
				// (and so FinishBuild) only in deploy state 2 and when IsBusy. A rig is busy from
				// its BuildGoto ctor 0x49DFA0 while still driving, so state 2 is what keeps it from
				// building at a stale +0x378 construction matrix (0x49D0B0).
				if (Field<std::int32_t>(obj, kDeployStateOffset) != kDeployStateDeployed) return false;
				if (!reinterpret_cast<IsBusyFn>(EngineAddresses::ProducerEvents::IsBusy)(obj)) return false;
				const auto slot = reinterpret_cast<std::uintptr_t>((*reinterpret_cast<void***>(obj))[kFinishBuildSlot / sizeof(void*)]);
				if (slot != EngineAddresses::ProducerEvents::FinishBuild && slot != EngineAddresses::ProducerEvents::ArmoryFinishBuild) return false;
				created = reinterpret_cast<FinishBuildFn>(slot)(obj);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		// A build the engine is advancing this frame. Same gate as Simulate 0x5AC580:
		// UpdateBuild runs only in deploy state 2 and when IsBusy 0x4723D0.
		struct ActiveBuild
		{
			char odf[9];
			float timeLeft;
			float buildTime;
			bool hasSite;           // ConstructionRig only
			BZR::VECTOR_3D site;
		};

		bool ReadActiveBuildSeh(void* obj, ActiveBuild& out) noexcept
		{
			out = ActiveBuild{};
			__try
			{
				if (!IsProducerUnsafe(obj)) return false;
				const void* cls = Field<void*>(obj, kBuildClassOffset);
				if (!cls || Field<std::int32_t>(obj, kDeployStateOffset) != kDeployStateDeployed) return false;
				if (!reinterpret_cast<IsBusyFn>(EngineAddresses::ProducerEvents::IsBusy)(obj)) return false;
				if (!ReadClassOdfUnsafe(cls, out.odf)) return false;
				out.timeLeft = Field<float>(obj, kBuildTimeOffset);
				out.buildTime = *reinterpret_cast<const float*>(static_cast<const unsigned char*>(cls) + kClassBuildTimeOffset);
				if (IsRigUnsafe(obj))
				{
					const auto& m = Field<BZR::MAT_3D>(obj, kRigMatrixOffset);
					if (std::isfinite(m.posit_x) && std::isfinite(m.posit_y) && std::isfinite(m.posit_z))
					{
						out.site = BZR::VECTOR_3D(static_cast<float>(m.posit_x), static_cast<float>(m.posit_y), static_cast<float>(m.posit_z));
						out.hasSite = true;
					}
				}
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool IsUnderConstructionUnsafe(void* obj)
		{
			ActiveBuild build;
			return ProducerCallsQualified() && ReadActiveBuildSeh(obj, build);
		}

		// Calls a stock Lua global f(h) and leaves its single result on the stack (nil on error).
		void PushStockCall(lua_State* L, const char* name, BZR::handle h)
		{
			lua_getglobal(L, name);
			if (!lua_isfunction(L, -1))
			{
				lua_pop(L, 1);
				lua_pushnil(L);
				return;
			}
			lua_pushlightuserdata(L, reinterpret_cast<void*>(h));
			if (lua_pcall(L, 1, 1, 0) != 0)
			{
				lua_pop(L, 1);
				lua_pushnil(L);
			}
		}

		bool ReadScrapSeh(void* obj, std::int32_t& cur, std::int32_t& max) noexcept
		{
			__try
			{
				if (!IsScavengerUnsafe(obj)) return false;
				cur = Field<std::int32_t>(obj, kCurScrapOffset);
				max = Field<std::int32_t>(obj, kMaxScrapOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool WriteCurScrapSeh(void* obj, double amount) noexcept
		{
			__try
			{
				if (!IsScavengerUnsafe(obj)) return false;
				std::int32_t value = 0;
				if (!Core::TryClampScrap(amount, Field<std::int32_t>(obj, kMaxScrapOffset), value)) return false;
				Field<std::int32_t>(obj, kCurScrapOffset) = value;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool WriteMaxScrapSeh(void* obj, std::int32_t capacity) noexcept
		{
			__try
			{
				if (!IsScavengerUnsafe(obj)) return false;
				Field<std::int32_t>(obj, kMaxScrapOffset) = capacity;
				std::int32_t& cur = Field<std::int32_t>(obj, kCurScrapOffset);
				if (cur > capacity) cur = capacity;
				if (cur < 0) cur = 0;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool ReadCommandSeh(void* obj, AiCmdInfoLayout& out) noexcept
		{
			__try
			{
				out = Field<AiCmdInfoLayout>(obj, kCurrentCommandOffset);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool WriteCommandPrioritySeh(void* obj, std::int32_t priority) noexcept
		{
			__try
			{
				Field<AiCmdInfoLayout>(obj, kCurrentCommandOffset).priority = priority;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		int AllBuildingsEmpty(lua_State* L)
		{
			lua_pushnil(L);
			return 1;
		}

		int AllBuildingsNext(lua_State* L)
		{
			for (;;)
			{
				lua_pushvalue(L, lua_upvalueindex(1)); // AllObjects iterator fn
				lua_pushvalue(L, lua_upvalueindex(2)); // state
				lua_pushvalue(L, lua_upvalueindex(3)); // control var
				lua_call(L, 2, 1);
				if (lua_isnil(L, -1))
				{
					return 1;
				}
				lua_pushvalue(L, -1);
				lua_replace(L, lua_upvalueindex(3)); // advance control var

				lua_pushvalue(L, lua_upvalueindex(4)); // IsBuilding fn
				lua_pushvalue(L, -2);                  // candidate handle
				lua_call(L, 1, 1);
				const bool isBuilding = lua_toboolean(L, -1) != 0;
				lua_pop(L, 1); // pop IsBuilding result
				if (isBuilding)
				{
					return 1; // candidate handle is on top of stack
				}
				lua_pop(L, 1); // pop non-building handle
			}
		}

		bool ReadParamOdfSeh(std::int64_t param, char (&out)[9]) noexcept
		{
			__try
			{
				// A class pointer is a 32-bit address sign-extended by the setter.
				if (param == 0 || param < INT32_MIN || param > INT32_MAX) return false;
				const auto* cls = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(static_cast<std::uint32_t>(param)));
				return ReadClassOdfUnsafe(cls, out);
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool ReadPathSeh(const void* path, char (&label)[kMaxLabel], bool& hasLabel, float& x, float& z) noexcept
		{
			__try
			{
				const auto* view = static_cast<const AiPathView*>(path);
				const std::int32_t last = Core::PathDestinationIndex(view->count);
				if (last < 0 || !view->points) return false;
				x = view->points[last * 2];
				z = view->points[last * 2 + 1];
				if (!std::isfinite(x) || !std::isfinite(z)) return false;
				hasLabel = false;
				label[0] = 0;
				if (view->label)
				{
					std::size_t n = 0;
					while (n < kMaxLabel - 1 && view->label[n]) { label[n] = view->label[n]; ++n; }
					label[n] = 0;
					hasLabel = n > 0;
				}
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		bool TryTerrainHeight(float x, float z, float& y) noexcept
		{
			__try
			{
				const double h = reinterpret_cast<TerrainHeightAtFn>(EngineAddresses::Terrain::HeightAt)(x, z);
				if (!std::isfinite(h) || std::fabs(h) >= 1.0e6) return false;
				y = static_cast<float>(h);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		// The class a ConstructionRig or Armory has highlighted in its own ModeList, awaiting
		// placement or a target. Only the slots each class lists build items in are accepted
		// (see ModeListLayout.h). armoryPage is -1 for a ConstructionRig.
		bool ReadSelectedBuildOptionSeh(void* obj, std::uint32_t& slot, char (&odf)[9], std::int32_t& armoryPage) noexcept
		{
			namespace ML = ExtraUtilities::ModeListLayout;
			std::uint32_t enabledMask = 0, mode = 0;
			if (!ML::TryReadActive(obj, enabledMask, slot, mode) || mode <= kLastNamedMode) return false;
			__try
			{
				if (MsvcRtti::HasBaseUnsafe(obj, ".?AVConstructionRig@@"))
				{
					if (slot < ML::kRigBuildFirstSlot || slot > ML::kRigBuildLastSlot) return false;
					armoryPage = -1;
				}
				else if (MsvcRtti::HasBaseUnsafe(obj, ".?AVArmory@@"))
				{
					if (slot < ML::kArmoryBuildFirstSlot || slot > ML::kArmoryBuildLastSlot) return false;
					armoryPage = Field<std::int32_t>(obj, kArmoryPageOffset);
				}
				else
				{
					return false;
				}
				return ReadClassOdfUnsafe(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(mode)), odf) && odf[0];
			}
			__except (Seh::Filter(GetExceptionCode())) { return false; }
		}

		void* ObjectArg(lua_State* L)
		{
			const BZR::handle h = CheckHandle(L, 1);
			if (!RuntimeGate::IsSupported()) return nullptr;
			return BZR::GameObject::GetObj(h);
		}

		int PushOdf(lua_State* L, bool ok, const char (&odf)[9])
		{
			if (ok) lua_pushstring(L, odf); else lua_pushnil(L);
			return 1;
		}
	}

	int CancelBuild(lua_State* L)
	{
		void* obj = ObjectArg(L);
		lua_pushboolean(L, obj && ProducerCallsQualified() && CancelBuildSeh(obj));
		return 1;
	}

	int FinishBuild(lua_State* L)
	{
		void* obj = ObjectArg(L);
		void* created = nullptr;
		if (obj && ProducerCallsQualified() && FinishBuildSeh(obj, created) &&
			created && BZR::GameObject::IsLiveArenaObject(created))
		{
			const BZR::handle h = BZR::GameObject::GetHandle(static_cast<BZR::GameObject*>(created));
			if (h)
			{
				lua_pushlightuserdata(L, reinterpret_cast<void*>(h));
				return 1;
			}
		}
		lua_pushnil(L);
		return 1;
	}

	int GetBuildTimeLeft(lua_State* L)
	{
		void* obj = ObjectArg(L);
		void* cls = nullptr;
		float left = 0.0f;
		if (obj && ReadBuildSeh(obj, cls, left) && cls && std::isfinite(left))
			lua_pushnumber(L, left < 0.0f ? 0.0f : left);
		else
			lua_pushnil(L);
		return 1;
	}

	int SetBuildTimeLeft(lua_State* L)
	{
		void* obj = ObjectArg(L);
		const double seconds = luaL_checknumber(L, 2);
		lua_pushboolean(L, obj && Core::IsValidBuildSeconds(seconds) && WriteBuildTimeSeh(obj, static_cast<float>(seconds)));
		return 1;
	}

	int GetBuildingOdf(lua_State* L)
	{
		void* obj = ObjectArg(L);
		char odf[9]{};
		return PushOdf(L, obj && ReadBuildingOdfSeh(obj, odf), odf);
	}

	int IsUnderConstruction(lua_State* L)
	{
		void* obj = ObjectArg(L);
		lua_pushboolean(L, obj && IsUnderConstructionUnsafe(obj));
		return 1;
	}

	int GetActiveConstructions(lua_State* L)
	{
		lua_newtable(L);
		if (!RuntimeGate::IsSupported() || !ProducerCallsQualified()) return 1;
		const int list = lua_gettop(L);
		int n = 0;
		for (std::uint32_t i = 0; i < BZR::GameObject::kArenaSlotCount; ++i)
		{
			void* obj = reinterpret_cast<void*>(BZR::GameObject::kArenaBase + i * BZR::GameObject::kArenaSlotSize);
			if (!BZR::GameObject::IsLiveArenaObject(obj)) continue;
			ActiveBuild build;
			if (!ReadActiveBuildSeh(obj, build)) continue;
			const BZR::handle h = BZR::GameObject::GetHandle(static_cast<BZR::GameObject*>(obj));
			if (!h) continue;

			lua_createtable(L, 0, 6);
			lua_pushlightuserdata(L, reinterpret_cast<void*>(h));
			lua_setfield(L, -2, "producer");
			lua_pushstring(L, build.odf);
			lua_setfield(L, -2, "odf");
			if (build.hasSite) PushVector(L, build.site); else PushStockCall(L, "GetPosition", h);
			lua_setfield(L, -2, "position");
			PushStockCall(L, "GetTeamNum", h);
			lua_setfield(L, -2, "team");
			if (std::isfinite(build.timeLeft))
			{
				lua_pushnumber(L, build.timeLeft < 0.0f ? 0.0f : build.timeLeft);
				lua_setfield(L, -2, "timeLeft");
			}
			double progress = 0.0;
			if (Core::TryBuildProgress(build.timeLeft, build.buildTime, progress))
			{
				lua_pushnumber(L, progress);
				lua_setfield(L, -2, "progress");
			}
			lua_rawseti(L, list, ++n);
		}
		return 1;
	}

	int GetSelectedBuildOption(lua_State* L)
	{
		void* obj = ObjectArg(L);
		std::uint32_t slot = 0;
		char odf[9]{};
		std::int32_t armoryPage = -1;
		if (!obj || !ProducerCallsQualified() || !ReadSelectedBuildOptionSeh(obj, slot, odf, armoryPage))
		{
			lua_pushnil(L);
			return 1;
		}
		static constexpr const char* kArmoryPages[] = { "main", "cannons", "rockets", "mortars", "specials" };
		lua_createtable(L, 0, 4);
		lua_pushvalue(L, 1);
		lua_setfield(L, -2, "producer");
		lua_pushstring(L, odf);
		lua_setfield(L, -2, "odf");
		lua_pushinteger(L, static_cast<lua_Integer>(slot));
		lua_setfield(L, -2, "slot");
		if (armoryPage >= 0 && armoryPage < static_cast<std::int32_t>(std::size(kArmoryPages)))
		{
			lua_pushstring(L, kArmoryPages[armoryPage]);
			lua_setfield(L, -2, "menu");
		}
		return 1;
	}

	int IsDeploying(lua_State* L)
	{
		void* obj = ObjectArg(L);
		std::int32_t deployState = -1;
		lua_pushboolean(L, obj && ReadDeployStateSeh(obj, deployState) && deployState == kDeployStateDeploying);
		return 1;
	}

	int IsUndeployed(lua_State* L)
	{
		void* obj = ObjectArg(L);
		std::int32_t deployState = -1;
		lua_pushboolean(L, obj && ReadDeployStateSeh(obj, deployState) && deployState == kDeployStateUndeployed);
		return 1;
	}

	int GetCurScrapHold(lua_State* L)
	{
		void* obj = ObjectArg(L);
		std::int32_t cur = 0, max = 0;
		if (obj && ReadScrapSeh(obj, cur, max)) lua_pushinteger(L, cur); else lua_pushnil(L);
		return 1;
	}

	int GetMaxScrapHold(lua_State* L)
	{
		void* obj = ObjectArg(L);
		std::int32_t cur = 0, max = 0;
		if (obj && ReadScrapSeh(obj, cur, max)) lua_pushinteger(L, max); else lua_pushnil(L);
		return 1;
	}

	int SetCurScrapHold(lua_State* L)
	{
		void* obj = ObjectArg(L);
		const double amount = luaL_checknumber(L, 2);
		lua_pushboolean(L, obj && WriteCurScrapSeh(obj, amount));
		return 1;
	}

	int SetMaxScrapHold(lua_State* L)
	{
		void* obj = ObjectArg(L);
		const double value = luaL_checknumber(L, 2);
		std::int32_t capacity = 0;
		lua_pushboolean(L, obj && Core::TryScrapCapacity(value, capacity) && WriteMaxScrapSeh(obj, capacity));
		return 1;
	}

	int GetCurrentParam(lua_State* L)
	{
		void* obj = ObjectArg(L);
		AiCmdInfoLayout cmd{};
		char odf[9]{};
		return PushOdf(L, obj && ReadCommandSeh(obj, cmd) && cmd.what == kCmdBuild && ReadParamOdfSeh(cmd.param, odf), odf);
	}

	int GetCurrentWhen(lua_State* L)
	{
		void* obj = ObjectArg(L);
		AiCmdInfoLayout cmd{};
		if (obj && ReadCommandSeh(obj, cmd) && std::isfinite(cmd.when)) lua_pushnumber(L, cmd.when); else lua_pushnil(L);
		return 1;
	}

	int GetCurrentWhere(lua_State* L)
	{
		void* obj = ObjectArg(L);
		AiCmdInfoLayout cmd{};
		char label[kMaxLabel]{};
		bool hasLabel = false;
		float x = 0.0f, z = 0.0f;
		if (!obj || !ReadCommandSeh(obj, cmd) || !cmd.where || !ReadPathSeh(cmd.where, label, hasLabel, x, z))
		{
			lua_pushnil(L);
			return 1;
		}
		float y = 0.0f;
		if (!TryTerrainHeight(x, z, y))
		{
			lua_pushnil(L);
			return 1;
		}
		if (hasLabel) lua_pushstring(L, label); else lua_pushnil(L);
		PushVector(L, BZR::VECTOR_3D(x, y, z));
		return 2;
	}

	int GetCommandPriority(lua_State* L)
	{
		void* obj = ObjectArg(L);
		AiCmdInfoLayout cmd{};
		if (obj && ReadCommandSeh(obj, cmd)) lua_pushinteger(L, cmd.priority); else lua_pushnil(L);
		return 1;
	}

	int SetCommandPriority(lua_State* L)
	{
		void* obj = ObjectArg(L);
		const double value = luaL_checknumber(L, 2);
		std::int32_t priority = 0;
		lua_pushboolean(L, obj && Core::TryCommandPriority(value, priority) && WriteCommandPrioritySeh(obj, priority));
		return 1;
	}

	int AllBuildings(lua_State* L)
	{
		lua_getglobal(L, "AllObjects");
		if (!lua_isfunction(L, -1))
		{
			lua_pop(L, 1);
			lua_pushcfunction(L, &CppBarrier<AllBuildingsEmpty>);
			return 1;
		}
		lua_call(L, 0, 3); // pushes iterFn, state, initKey
		if (!lua_isfunction(L, -3))
		{
			lua_pop(L, 3);
			lua_pushcfunction(L, &CppBarrier<AllBuildingsEmpty>);
			return 1;
		}
		lua_getglobal(L, "IsBuilding");
		if (!lua_isfunction(L, -1))
		{
			lua_pop(L, 4);
			lua_pushcfunction(L, &CppBarrier<AllBuildingsEmpty>);
			return 1;
		}
		lua_pushcclosure(L, &CppBarrier<AllBuildingsNext>, 4);
		return 1;
	}
}
