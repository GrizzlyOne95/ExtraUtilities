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

/*--------------------------------
* Exported lua functions go here *
--------------------------------*/

#include "About.h"
#include "UI/InterfacePresentation.h"
#include "Game/ProjectionBindings.h"
#include "Game/BuildEvents.h"
#include "Game/GameObjectHandle.h"
#include "Game/ObjectiveListCore.h"
#include "Game/ProducerScrap.h"
#include "Game/ConstructionHologram.h"
#include "Game/TerrainPlacement.h"
#include "Game/ObjectBounds.h"
#include "Game/ConsoleRegistry.h"
#include "Game/Culling.h"
#include "Game/DamageResistance.h"
#include "Game/VehicleControl.h"
#include "Game/WeaponBarrels.h"
#include "Game/WeaponControl.h"
#include "Game/FirstPersonLayers.h"
#include "Game/DeathCamera.h"
#include "Game/PersonLongClips.h"
#include "Game/MissionPaths.h"
#include "Game/MobileArtillery.h"
#include "Game/PathBlock.h"
#include "Game/LaserSight.h"
#include "Game/BettyVoice.h"
#include "Game/Plant.h"
#include "Game/SmallCalls.h"
#include "Game/PersonAnimBlend.h"
#include "Game/PilotAnimationPolicy.h"
#include "Game/PilotFsmIntercept.h"
#include "Game/PlayerTrigger.h"
#include "Game/PlayerControls.h"
#include "Game/RenderEffects.h"
#include "Game/PointLights.h"
#include "Game/StaticGeometry.h"
#include "Game/ExplosionEvents.h"
#include "Patches/CraftDeathFire.h"
#include "Game/CommandCategory.h"
#include "Game/UnitEffects.h"
#include "Exports.h"
#include "Util/BuildValidation.h"
#include "Util/DiagnosticReportApi.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "Util/Soundtrack.h"
#include "LuaHelpers.h"
#include "LuaCppBarrier.h"
#include "LuaState.h"
#include "OpenShimBridge.h"
#include "Patches.h"
#include "UI/Renderer.h"
#include "UI/NativeHud.h"

#include "lua.hpp"
#include <Windows.h>
#include <algorithm>
#include <cstring>
#include <vector>

// Avoid name collision with winapi macro
#pragma push_macro("MessageBox")
#undef MessageBox

namespace ExtraUtilities::Lua
{
	namespace
	{
		struct SanitizedStockStringFunctionPatch
		{
			const char* name;
			int originalRef;
		};

		SanitizedStockStringFunctionPatch g_sanitizedStockStringFunctions[] = {
			{ "GetBase", LUA_NOREF },
			{ "GetClassSig", LUA_NOREF },
			{ "GetOdf", LUA_NOREF },
			{ "GetPilotClass", LUA_NOREF },
			{ "GetWeaponClass", LUA_NOREF },
		};

		int g_originalSetObjectiveOnRef = LUA_NOREF;
		int g_originalSetObjectiveOffRef = LUA_NOREF;
		int g_originalObjectiveObjectsRef = LUA_NOREF;
		std::vector<BZR::handle> g_activeObjectiveHandles;

		// The Lua state whose registry holds the refs above. Refs are only
		// meaningful in that state: they are never unref'd in another one, and
		// the wrappers are installed once per state (a second luaopen_exu on the
		// same state used to wrap the wrappers, which then called themselves).
		lua_State* g_stockBindingOwner = nullptr;

		// Drops refs that belong to a state other than L without touching L's
		// registry.
		void ForgetForeignStockBindings(lua_State* L)
		{
			if (g_stockBindingOwner == nullptr || g_stockBindingOwner == L)
			{
				return;
			}

			for (auto& patch : g_sanitizedStockStringFunctions)
			{
				patch.originalRef = LUA_NOREF;
			}
			g_originalSetObjectiveOnRef = LUA_NOREF;
			g_originalSetObjectiveOffRef = LUA_NOREF;
			g_originalObjectiveObjectsRef = LUA_NOREF;
			g_activeObjectiveHandles.clear();
			g_stockBindingOwner = nullptr;
		}

		void ResetSanitizedStockStringPatchState(lua_State* L)
		{
			for (auto& patch : g_sanitizedStockStringFunctions)
			{
				if (patch.originalRef != LUA_NOREF)
				{
					luaL_unref(L, LUA_REGISTRYINDEX, patch.originalRef);
					patch.originalRef = LUA_NOREF;
				}
			}
		}

		void ResetObjectiveObjectPatchState(lua_State* L)
		{
			if (g_originalSetObjectiveOnRef != LUA_NOREF)
			{
				luaL_unref(L, LUA_REGISTRYINDEX, g_originalSetObjectiveOnRef);
				g_originalSetObjectiveOnRef = LUA_NOREF;
			}

			if (g_originalSetObjectiveOffRef != LUA_NOREF)
			{
				luaL_unref(L, LUA_REGISTRYINDEX, g_originalSetObjectiveOffRef);
				g_originalSetObjectiveOffRef = LUA_NOREF;
			}

			if (g_originalObjectiveObjectsRef != LUA_NOREF)
			{
				luaL_unref(L, LUA_REGISTRYINDEX, g_originalObjectiveObjectsRef);
				g_originalObjectiveObjectsRef = LUA_NOREF;
			}

			g_activeObjectiveHandles.clear();
		}

		void TrackObjectiveHandleOn(BZR::handle h)
		{
			if (h == 0)
			{
				return;
			}

			if (std::find(g_activeObjectiveHandles.begin(), g_activeObjectiveHandles.end(), h) == g_activeObjectiveHandles.end())
			{
				g_activeObjectiveHandles.push_back(h);
			}
		}

		void TrackObjectiveHandleOff(BZR::handle h)
		{
			if (h == 0)
			{
				return;
			}

			g_activeObjectiveHandles.erase(
				std::remove(g_activeObjectiveHandles.begin(), g_activeObjectiveHandles.end(), h),
				g_activeObjectiveHandles.end());
		}

		int CallLuaRegistryFunction(lua_State* L, int functionRef, const char* errorMessage)
		{
			if (functionRef == LUA_NOREF)
			{
				return luaL_error(L, errorMessage);
			}

			const int argCount = lua_gettop(L);
			lua_rawgeti(L, LUA_REGISTRYINDEX, functionRef);
			lua_insert(L, 1);
			lua_call(L, argCount, LUA_MULTRET);
			return lua_gettop(L);
		}

		int PatchedSanitizedStockStringFunction(lua_State* L)
		{
			const int functionRef = static_cast<int>(lua_tointeger(L, lua_upvalueindex(1)));
			if (functionRef == LUA_NOREF)
			{
				return luaL_error(L, "String sanitization patch is not initialized");
			}

			const int resultCount = CallLuaRegistryFunction(L, functionRef, "String sanitization patch is not initialized");
			for (int i = 1; i <= resultCount; ++i)
			{
				if (lua_type(L, i) != LUA_TSTRING)
				{
					continue;
				}

				size_t length = 0;
				const char* value = lua_tolstring(L, i, &length);
				if (value == nullptr)
				{
					continue;
				}

				const void* firstNull = std::memchr(value, '\0', length);
				if (firstNull == nullptr)
				{
					continue;
				}

				const size_t trimmedLength = static_cast<const char*>(firstNull) - value;
				lua_pushlstring(L, value, trimmedLength);
				lua_replace(L, i);
			}

			return resultCount;
		}

		void InstallSanitizedStockStringPatches(lua_State* L)
		{
			ResetSanitizedStockStringPatchState(L);

			for (auto& patch : g_sanitizedStockStringFunctions)
			{
				lua_getglobal(L, patch.name);
				if (!lua_isfunction(L, -1))
				{
					lua_pop(L, 1);
					Logging::LogMessage("exu: %s not found; string sanitization patch skipped", patch.name);
					continue;
				}

				patch.originalRef = luaL_ref(L, LUA_REGISTRYINDEX);
				lua_pushinteger(L, patch.originalRef);
				lua_pushcclosure(L, &CppBarrier<&PatchedSanitizedStockStringFunction>, 1);
				lua_setglobal(L, patch.name);
			}
		}

		int PatchedSetObjectiveOn(lua_State* L)
		{
			if (lua_isuserdata(L, 1))
			{
				TrackObjectiveHandleOn(CheckHandle(L, 1));
			}

			return CallLuaRegistryFunction(L, g_originalSetObjectiveOnRef, "ObjectiveObjects patch is not initialized");
		}

		int PatchedSetObjectiveOff(lua_State* L)
		{
			if (lua_isuserdata(L, 1))
			{
				TrackObjectiveHandleOff(CheckHandle(L, 1));
			}

			return CallLuaRegistryFunction(L, g_originalSetObjectiveOffRef, "ObjectiveObjects patch is not initialized");
		}

		// Stock ObjectiveObjects() leaves out objects whose class has flag 0x200.
		// Also false for an object that faults or has no valid handle.
		bool TryGetListedObjectiveHandle(BZR::GameObject* object, uint32_t& outHandle)
		{
			using GetClassFn = const uint8_t*(__thiscall*)(void* attachable);
			constexpr uintptr_t kAttachableOffset = 0x18;
			constexpr uintptr_t kGetClassSlot = 0x30;
			constexpr uintptr_t kClassFlagsOffset = 0x14;
			constexpr uint32_t kUnlistedClassFlag = 0x200;
			__try
			{
				auto* attachable = reinterpret_cast<uint8_t*>(object) + kAttachableOffset;
				const auto* vtable = *reinterpret_cast<const uint8_t* const*>(attachable);
				const uint8_t* cls = (*reinterpret_cast<const GetClassFn*>(vtable + kGetClassSlot))(attachable);
				if (cls == nullptr || (*reinterpret_cast<const uint32_t*>(cls + kClassFlagsOffset) & kUnlistedClassFlag) != 0)
				{
					return false;
				}
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}

			BZR::handle h = 0;
			if (!Lua::GameObject::Detail::TryGetHandleFromObject(object, h))
			{
				return false;
			}
			outHandle = static_cast<uint32_t>(h);
			return true;
		}

		// The engine's own list also holds objectives set by the map, by the
		// engine and by a loaded save. On an unsupported build only the ones Lua
		// set since EXU loaded are known.
		std::vector<uint32_t> CopyObjectiveHandles()
		{
			const uintptr_t countAddress = EngineAddresses::Objectives::Count;
			const uintptr_t slotsAddress = EngineAddresses::Objectives::Slots;
			if (!RuntimeGate::IsSupported() || countAddress == 0 || slotsAddress == 0)
			{
				return std::vector<uint32_t>(g_activeObjectiveHandles.begin(), g_activeObjectiveHandles.end());
			}
			return ObjectiveListCore::Copy(*reinterpret_cast<const uint32_t*>(countAddress),
				reinterpret_cast<BZR::GameObject* const*>(slotsAddress), &TryGetListedObjectiveHandle);
		}

		// Upvalue 1: the copied handles. Upvalue 2: how many were visited.
		int PatchedObjectiveObjectsNext(lua_State* L)
		{
			int index = static_cast<int>(lua_tointeger(L, lua_upvalueindex(2)));
			for (;;)
			{
				lua_rawgeti(L, lua_upvalueindex(1), ++index);
				if (lua_isnil(L, -1))
				{
					return 1;
				}
				lua_pushinteger(L, index);
				lua_replace(L, lua_upvalueindex(2));

				// Skip objects that died during the loop. GetObj cannot answer
				// on an unsupported build, so keep every tracked handle there.
				const auto h = static_cast<BZR::handle>(reinterpret_cast<uintptr_t>(lua_touserdata(L, -1)));
				if (!RuntimeGate::IsSupported() || BZR::GameObject::GetObj(h) != nullptr)
				{
					return 1;
				}
				lua_pop(L, 1);
			}
		}

		int PatchedObjectiveObjects(lua_State* L)
		{
			// OpenShim repairs the stock iterator in place; use that one then.
			using IteratorFixedFn = int(__cdecl*)();
			static constinit OpenShimBridge::CachedExport<IteratorFixedFn> iteratorFixed("OpenShimGetObjectiveObjectsFix");
			const IteratorFixedFn isFixed = iteratorFixed.Get();
			if (g_originalObjectiveObjectsRef != LUA_NOREF && isFixed != nullptr && isFixed() == 1)
			{
				return CallLuaRegistryFunction(L, g_originalObjectiveObjectsRef, "ObjectiveObjects patch is not initialized");
			}

			const std::vector<uint32_t> handles = CopyObjectiveHandles();
			lua_createtable(L, static_cast<int>(handles.size()), 0);
			for (size_t i = 0; i < handles.size(); ++i)
			{
				lua_pushlightuserdata(L, reinterpret_cast<void*>(static_cast<uintptr_t>(handles[i])));
				lua_rawseti(L, -2, static_cast<int>(i + 1));
			}
			lua_pushinteger(L, 0);
			lua_pushcclosure(L, &CppBarrier<&PatchedObjectiveObjectsNext>, 2);
			return 1;
		}

		void InstallObjectiveObjectsPatch(lua_State* L)
		{
			ResetObjectiveObjectPatchState(L);

			lua_getglobal(L, "SetObjectiveOn");
			if (!lua_isfunction(L, -1))
			{
				lua_pop(L, 1);
				Logging::LogMessage("exu: SetObjectiveOn not found; ObjectiveObjects patch skipped");
				return;
			}
			g_originalSetObjectiveOnRef = luaL_ref(L, LUA_REGISTRYINDEX);

			lua_getglobal(L, "SetObjectiveOff");
			if (!lua_isfunction(L, -1))
			{
				lua_pop(L, 1);
				Logging::LogMessage("exu: SetObjectiveOff not found; ObjectiveObjects patch skipped");
				return;
			}
			g_originalSetObjectiveOffRef = luaL_ref(L, LUA_REGISTRYINDEX);

			lua_getglobal(L, "ObjectiveObjects");
			if (lua_isfunction(L, -1))
			{
				g_originalObjectiveObjectsRef = luaL_ref(L, LUA_REGISTRYINDEX);
			}
			else
			{
				lua_pop(L, 1);
			}

			lua_pushcfunction(L, &CppBarrier<&PatchedSetObjectiveOn>);
			lua_setglobal(L, "SetObjectiveOn");

			lua_pushcfunction(L, &CppBarrier<&PatchedSetObjectiveOff>);
			lua_setglobal(L, "SetObjectiveOff");

			lua_pushcfunction(L, &CppBarrier<&PatchedObjectiveObjects>);
			lua_setglobal(L, "ObjectiveObjects");

			Logging::LogMessage("exu: patched stock ObjectiveObjects iterator");
		}
	}

	void ReleaseLuaStateBindings(lua_State* L) noexcept
	{
		if (L == nullptr || g_stockBindingOwner != L)
		{
			return;
		}

		ResetSanitizedStockStringPatchState(L);
		ResetObjectiveObjectPatchState(L);
		g_stockBindingOwner = nullptr;
		Logging::LogMessage("exu: released Lua-owned stock function bindings");
	}

	void MakeEnums(lua_State* L, int exuIdx)
	{
		// Camera enum
		lua_newtable(L);

		lua_pushinteger(L, BZR::Camera::FIRST_PERSON);
		lua_setfield(L, -2, "FIRST_PERSON");

		lua_pushinteger(L, BZR::Camera::THIRD_PERSON);
		lua_setfield(L, -2, "THIRD_PERSON");

		lua_pushinteger(L, BZR::Camera::COCKPIT);
		lua_setfield(L, -2, "COCKPIT");

		lua_pushinteger(L, BZR::Camera::NO_COCKPIT);
		lua_setfield(L, -2, "NO_COCKPIT");

		lua_pushinteger(L, BZR::Camera::CHASE);
		lua_setfield(L, -2, "CHASE");

		lua_pushinteger(L, BZR::Camera::ORBIT);
		lua_setfield(L, -2, "ORBIT");

		lua_pushinteger(L, BZR::Camera::NO_HUD);
		lua_setfield(L, -2, "NO_HUD");

		lua_pushinteger(L, BZR::Camera::EDITOR);
		lua_setfield(L, -2, "EDITOR");

		lua_pushinteger(L, BZR::Camera::CHEAT_SATELLITE);
		lua_setfield(L, -2, "CHEAT_SATELLITE");

		lua_pushinteger(L, BZR::Camera::FREECAM);
		lua_setfield(L, -2, "FREECAM");

		lua_pushinteger(L, BZR::Camera::TOGGLE_SATELLITE);
		lua_setfield(L, -2, "TOGGLE_SATELLITE");

		lua_pushinteger(L, BZR::Camera::TERRAIN_EDIT);
		lua_setfield(L, -2, "TERRAIN_EDIT");

		lua_setfield(L, -2, "CAMERA"); // end camera enum

		// Defaults enum
		lua_newtable(L);

		lua_pushnumber(L, 0.99f);
		lua_setfield(L, -2, "CAMERA_MIN_ZOOM");

		lua_pushnumber(L, 1.60f);
		lua_setfield(L, -2, "CAMERA_MAX_ZOOM");

		lua_pushnumber(L, 4.9f);
		lua_setfield(L, -2, "COEFF_BALLISTIC");

		PushVector(L, { 0.f, -9.8f, 0.f });
		lua_setfield(L, -2, "GRAVITY_VECTOR");

		lua_pushnumber(L, 200.f);
		lua_setfield(L, -2, "RETICLE_RANGE");

		lua_pushnumber(L, 8.f);
		lua_setfield(L, -2, "SAT_MAX_ZOOM");

		lua_pushnumber(L, 2.f);
		lua_setfield(L, -2, "SAT_MIN_ZOOM");

		lua_pushnumber(L, 1250.f);
		lua_setfield(L, -2, "SAT_PAN_SPEED");

		lua_setfield(L, exuIdx, "DEFAULTS"); // Set the field inside the library table

		// Difficulty enum
		lua_newtable(L);

		lua_pushinteger(L, 0);
		lua_setfield(L, -2, "VERY_EASY");

		lua_pushinteger(L, 1);
		lua_setfield(L, -2, "EASY");

		lua_pushinteger(L, 2);
		lua_setfield(L, -2, "MEDIUM");

		lua_pushinteger(L, 3);
		lua_setfield(L, -2, "HARD");

		lua_pushinteger(L, 4);
		lua_setfield(L, -2, "VERY_HARD");

		lua_setfield(L, exuIdx, "DIFFICULTY");

		// Ogre
		lua_newtable(L);

		lua_newtable(L); // Default headlight color (diffuse and specular)

		lua_pushnumber(L, 1.0f);
		lua_setfield(L, -2, "R");

		lua_pushnumber(L, 1.0f);
		lua_setfield(L, -2, "G");

		lua_pushnumber(L, 1.0f);
		lua_setfield(L, -2, "B");

		lua_setfield(L, -2, "HEADLIGHT_COLOR"); // end color rable

		lua_newtable(L); // Default headlight range

		lua_pushnumber(L, 0.1745f);
		lua_setfield(L, -2, "INNER_ANGLE");

		lua_pushnumber(L, 0.3490f);
		lua_setfield(L, -2, "OUTER_ANGLE");

		lua_pushnumber(L, 1.0f);
		lua_setfield(L, -2, "FALLOFF");

		lua_setfield(L, -2, "HEADLIGHT_RANGE"); // end range table

		lua_setfield(L, -2, "OGRE"); // end ogre enum

		// Overlay metrics enum
		lua_newtable(L);

		lua_pushinteger(L, 0);
		lua_setfield(L, -2, "RELATIVE");

		lua_pushinteger(L, 1);
		lua_setfield(L, -2, "PIXELS");

		lua_pushinteger(L, 2);
		lua_setfield(L, -2, "RELATIVE_ASPECT_ADJUSTED");

		lua_setfield(L, exuIdx, "OVERLAY_METRICS");

		// Ordnance enum
		lua_newtable(L);

		lua_pushinteger(L, Ordnance::AttributeCode::ODF);
		lua_setfield(L, -2, "ODF");

		lua_pushinteger(L, Ordnance::AttributeCode::TRANSFORM);
		lua_setfield(L, -2, "TRANSFORM");

		lua_pushinteger(L, Ordnance::AttributeCode::INIT_TRANSFORM);
		lua_setfield(L, -2, "INIT_TRANSFORM");

		lua_pushinteger(L, Ordnance::AttributeCode::OWNER);
		lua_setfield(L, -2, "OWNER");

		lua_pushinteger(L, Ordnance::AttributeCode::INIT_TIME);
		lua_setfield(L, -2, "INIT_TIME");

		lua_pushinteger(L, Ordnance::AttributeCode::VELOCITY);
		lua_setfield(L, -2, "VELOCITY");

		lua_pushinteger(L, Ordnance::AttributeCode::LIFE_TIME);
		lua_setfield(L, -2, "LIFE_TIME");

		lua_setfield(L, exuIdx, "ORDNANCE"); // end ordnance enum

		// Radar state enum
		lua_newtable(L);

		lua_pushinteger(L, 0);
		lua_setfield(L, -2, "MINIMAP");

		lua_pushinteger(L, 1);
		lua_setfield(L, -2, "RADAR");

		lua_setfield(L, exuIdx, "RADAR"); // end radar state enum

		// Satellite state enum
		lua_newtable(L);

		lua_pushinteger(L, 0);
		lua_setfield(L, -2, "DISABLED");

		lua_pushinteger(L, 1);
		lua_setfield(L, -2, "ENABLED");

		lua_setfield(L, exuIdx, "SATELLITE"); // end satellite state enum

		// Unit voice message names (generated from the UnitMessage parser table)
		SmallCalls::PushUnitMessageTable(L);
		lua_setfield(L, exuIdx, "UNIT_MESSAGE");

		// Plain message colours as 0xAARRGGBB
		SmallCalls::PushChatColorTable(L);
		lua_setfield(L, exuIdx, "CHAT_COLOR");
	}

	int Init(lua_State* L)
	{
		StackGuard guard(L);

		// Decide once, before anything touches the engine, whether this is the
		// qualified executable. The same result gates native patches below and
		// every direct engine call or fixed-address write (RuntimeGate).
		const bool supportedBuild = BuildValidation::IsSupportedBuild();
		RuntimeGate::SetSupported(supportedBuild);
		if (const auto* build = EngineAddresses::SelectedBuildAddresses();
			build != nullptr && !EngineAddresses::IsComplete(*build))
		{
			char summary[768];
			Logging::LogMessage("exu: %s", EngineAddresses::FormatMissingSummary(*build, summary, sizeof(summary)));
		}
		Soundtrack::ResetMissionState();
		PlayerControls::ResetMissionState();
		GameObject::ResetObjectSurfaceRaycast();
        Radar::ResetTerrainState();

		state = L; // save the state pointer to use in callbacks
		CommandReplacement::ResetState(L);
		PilotFsmIntercept::ResetStats();
		PilotAnimationPolicy::ResetMissionState();
		FirstPersonLayers::ResetMissionState();
		PersonAnimBlend::ResetMissionState();
		DeathCamera::ResetMissionState();
		PersonLongClips::ResetMissionState();
		Logging::LogMessage("exu: Init starting");
		Patches::ResetOpenShimMissionOverrides();
		// Scripted content gets the legacy jump-snipe crouch fix on by default.
		// OpenShim keeps it off for stock/MP; a mission can opt out with
		// exu.SetJumpSnipeCrouch(false).
		Patches::ApplyJumpSnipeCrouchDefault();
		Patch::InstallUnitVoQueueHooks();
		CommandReplacement::InstallNativeHooks();
		const bool openShimOwnsHudColor = ControlPanel::ApplyHudColorOwnership();

		// The build was validated above; do not scan .text a second time.
		if (supportedBuild && BasicPatch::EnableDeferredPatchActivation(false))
		{
			Logging::LogMessage("exu: deferred patches activated");
			PilotFsmIntercept::Install();
			Plant::Install();
			PlayerTrigger::Qualify();
			// Re-applies ODF-flagged buildings the map load already blocked
			// (EXU usually loads after AiUtilFeature::PostLoad).
			PathBlock::OnInit();
			MobileArtillery::OnInit();
		}
		else
		{
			Logging::LogMessage(
				"exu: unsupported or modified BZR build; native patches and direct engine calls are disabled for this session");
		}
		// Which module owns the scrap/pilot HUD text colour. The colour hooks
		// stand themselves down at construction when OpenShim is present, and
		// that is otherwise completely silent -- which is how "the legacy HUD
		// text went white" became a debugging session rather than one grep.
		Logging::LogMessage(
			openShimOwnsHudColor
				? "exu: scrap/pilot colour hooks stood down; OpenShim owns HUD text colour"
				: "exu: scrap/pilot colour hooks active; no OpenShim HUD text bridge present");

		// Register all this stuff inside the library table
		lua_getglobal(L, "exu");

		int exuIdx = lua_gettop(L);

		// Version string
		lua_pushstring(L, version.c_str());
		lua_setfield(L, exuIdx, "VERSION");
		// Announce that version to other players through OpenShim's version
		// handshake (exu.AllPeersMatchExu). A no-op on an older OpenShim.
		Patches::AnnounceExuVersionToOpenShim();

		// exu.EXPERIMENTAL: functions that shipped without an in-game test
		// (offline RE and host checks only), as a set of names. Each one's entry
		// in Definitions/ExtraUtils.lua starts with "--- Experimental:", and
		// tools/validate_hardening.py checks that the lists agree. Remove a name
		// once its live test passes.
		static const char* const experimentalApis[] = {
			"SetUnitTint",
			"ClearUnitTint",
			"SetTeamColor",
			"ClearTeamColor",
			"IsUnderConstruction",
			"GetActiveConstructions",
			"SetUnitAggression",
			"GetUnitAggression",
			"ClearUnitAggression",
			"GetSelectedBuildOption",
			"SetTechBuildingNetworkEnabled",
		};
		constexpr int experimentalCount = static_cast<int>(sizeof(experimentalApis) / sizeof(experimentalApis[0]));
		lua_createtable(L, 0, experimentalCount);
		for (const char* name : experimentalApis)
		{
			lua_pushboolean(L, 1);
			lua_setfield(L, -2, name);
		}
		lua_setfield(L, exuIdx, "EXPERIMENTAL");

		MakeEnums(L, exuIdx);
		PlayerControls::RegisterConstants(L, exuIdx);
		ForgetForeignStockBindings(L);
		if (g_stockBindingOwner != L)
		{
			InstallSanitizedStockStringPatches(L);
			InstallObjectiveObjectsPatch(L);
			g_stockBindingOwner = L;
		}
		Radar::InstallRefreshLayoutHooks();
		Environment::InstallGameViewportSchemeHooks();
		// This runs once per Lua state, i.e. once per mission load. The scene
		// manager and terrain master light from the previous mission are gone
		// by now, so drop the cached binding and let TryInitializeOgre pick up
		// the incoming scene.
		Patch::ResetOgreInitialization();

		return 0;
	}

	extern "C" int __declspec(dllexport) luaopen_exu(lua_State* L)
	{
		static bool announced = false;
		const luaL_Reg exuExports[] = {
			// Opt-in local player control suppression
			{ "SetPlayerControlMask", &PlayerControls::SetMask },
			{ "ClearPlayerControlMask", &PlayerControls::ClearMask },
			{ "GetPlayerControlState", &PlayerControls::GetState },
			{ "SetPlayerInputs", &PlayerControls::SetInputs },
			{ "ClearPlayerInputs", &PlayerControls::ClearInputs },
			// Camera
			{ "GetCameraOrigins", &Camera::GetOrigins },
			{ "GetCameraTransformMatrix", &Camera::GetTransformMatrix },
			{ "GetCameraViewMatrix", &Camera::GetViewMatrix },
			{ "GetCameraMaxZoom", &Camera::GetMaxZoom },
			{ "SetCameraMaxZoom", &Camera::SetMaxZoom },
			{ "GetCameraMinZoom", &Camera::GetMinZoom },
			{ "SetCameraMinZoom", &Camera::SetMinZoom },
			{ "GetCameraView", &Camera::GetView },
			{ "SetCameraView", &Camera::SetView },
			{ "GetCameraFOV", &Camera::GetFOV },
			{ "GetCameraClipDistances", &Camera::GetClipDistances },
			{ "SetCameraClipDistances", &Camera::SetClipDistances },
			{ "GetCameraAspectRatio", &Camera::GetAspectRatio },
			{ "SetCameraAspectRatio", &Camera::SetAspectRatio },
			{ "GetCameraProjectionType", &Camera::GetProjectionType },
			{ "SetCameraProjectionType", &Camera::SetProjectionType },
			{ "GetCameraPolygonMode", &Camera::GetPolygonMode },
			{ "SetCameraPolygonMode", &Camera::SetPolygonMode },
			{ "GetCameraZoom", &Camera::GetZoom },
			{ "SetCameraZoom", &Camera::SetZoom },

			// Command replacement
			{ "ReplaceStockCmd", &CommandReplacement::ReplaceStockCmd },
			{ "RemoveStockCmdReplacement", &CommandReplacement::RemoveStockCmdReplacement },
			{ "HasStockCmdReplacement", &CommandReplacement::HasStockCmdReplacement },
			{ "GetStockCmdReplacement", &CommandReplacement::GetStockCmdReplacement },
			{ "TriggerStockCmdReplacement", &CommandReplacement::TriggerStockCmdReplacement },
			{ "UpdateCommandReplacements", &CommandReplacement::UpdateCommandReplacements },

			// Native player meters (optional OpenShim provider)
			{ "IsNativeHudLayoutAvailable", &NativeHud::IsNativeHudLayoutAvailable },
			{ "GetNativeHudMeterRect", &NativeHud::GetNativeHudMeterRect },
			{ "GetNativeHudMeterDefaultRect", &NativeHud::GetNativeHudMeterDefaultRect },
			{ "SetNativeHudMeterRect", &NativeHud::SetNativeHudMeterRect },
			{ "SetNativeHudMeterVisible", &NativeHud::SetNativeHudMeterVisible },
			{ "RestoreNativeHudMeter", &NativeHud::RestoreNativeHudMeter },
			{ "RestoreAllNativeHudMeters", &NativeHud::RestoreAllNativeHudMeters },

			// OpenShim laser sight (optional export)
			{ "SetLaserSightMode", &LaserSight::SetMode },
			{ "GetLaserSightMode", &LaserSight::GetMode },

			// Control Panel
			{ "GetScrapPilotHudOffset", &ControlPanel::GetScrapPilotHudOffset },
			{ "SetScrapPilotHudOffset", &ControlPanel::SetScrapPilotHudOffset },
			{ "RestoreScrapPilotHudDefault", &ControlPanel::RestoreScrapPilotHudDefault },
			{ "GetScrapPilotHudTopLeft", &ControlPanel::GetScrapPilotHudTopLeft },
			{ "SetScrapPilotHudTopLeft", &ControlPanel::SetScrapPilotHudTopLeft },
			{ "GetScrapHudTopLeft", &ControlPanel::GetScrapHudTopLeft },
			{ "SetScrapHudTopLeft", &ControlPanel::SetScrapHudTopLeft },
			{ "GetPilotHudTopLeft", &ControlPanel::GetPilotHudTopLeft },
			{ "SetPilotHudTopLeft", &ControlPanel::SetPilotHudTopLeft },
			{ "GetScrapHudColor", &ControlPanel::GetScrapHudColor },
			{ "SetScrapHudColor", &ControlPanel::SetScrapHudColor },
			{ "GetPilotHudColor", &ControlPanel::GetPilotHudColor },
			{ "SetPilotHudColor", &ControlPanel::SetPilotHudColor },
			{ "GetCommandMenuRect", &ControlPanel::GetCommandMenuRect },
			{ "GetHudSpriteRect", &ControlPanel::GetHudSpriteRect },
			{ "SetHudSpriteRect", &ControlPanel::SetHudSpriteRect },
			{ "SetHudSpriteVisible", &ControlPanel::SetHudSpriteVisible },
			{ "RestoreHudSprite", &ControlPanel::RestoreHudSprite },
			{ "RestoreAllHudSprites", &ControlPanel::RestoreAllHudSprites },
			{ "SelectAdd",  &ControlPanel::SelectAdd },
			{ "SelectNone", &ControlPanel::SelectNone },
			{ "SelectOne",  &ControlPanel::SelectOne },
			{ "PressCommandMenuKey", &ControlPanel::PressCommandMenuKey },
			{ "GetCommandMenuItems", &ControlPanel::GetCommandMenuItems },

			// Environment
			{ "GetFog",		   &Environment::GetFog },
			{ "SetFog",		   &Environment::SetFog },
			{ "GetGravity",    &Environment::GetGravity },
			{ "SetGravity",    &Environment::SetGravity },
			{ "GetAmbientLight", &Environment::GetAmbientLight },
			{ "SetAmbientLight", &Environment::SetAmbientLight },
			{ "GetSunAmbient", &Environment::GetSunAmbient },
			{ "SetSunAmbient", &Environment::SetSunAmbient },
			{ "GetSunDiffuse", &Environment::GetSunDiffuse },
			{ "SetSunDiffuse", &Environment::SetSunDiffuse },
			{ "GetSunSpecular", &Environment::GetSunSpecular },
			{ "SetSunSpecular", &Environment::SetSunSpecular },
			{ "GetSunDirection", &Environment::GetSunDirection },
			{ "SetSunDirection", &Environment::SetSunDirection },
			{ "SetOgreSunDirection", &Environment::SetOgreSunDirection },
			{ "SetTimeOfDay", &Environment::SetTimeOfDay },
			{ "GetSunPowerScale", &Environment::GetSunPowerScale },
			{ "SetSunPowerScale", &Environment::SetSunPowerScale },
			{ "GetSunShadowFarDistance", &Environment::GetSunShadowFarDistance },
			{ "SetSunShadowFarDistance", &Environment::SetSunShadowFarDistance },
			{ "GetSkyBoxParams", &Environment::GetSkyBoxParams },
			{ "GetSkyDomeParams", &Environment::GetSkyDomeParams },
			{ "GetSkyPlaneParams", &Environment::GetSkyPlaneParams },
			{ "GetSkyBoxEnabled", &Environment::GetSkyBoxEnabled },
			{ "SetSkyBoxEnabled", &Environment::SetSkyBoxEnabled },
			{ "SetSkyBox", &Environment::SetSkyBox },
			{ "GetSkyDomeEnabled", &Environment::GetSkyDomeEnabled },
			{ "SetSkyDomeEnabled", &Environment::SetSkyDomeEnabled },
			{ "SetSkyDome", &Environment::SetSkyDome },
			{ "GetSkyPlaneEnabled", &Environment::GetSkyPlaneEnabled },
			{ "SetSkyPlaneEnabled", &Environment::SetSkyPlaneEnabled },
			{ "SetSkyPlane", &Environment::SetSkyPlane },
			{ "GetSkyClearColor", &Environment::GetSkyClearColor },
			{ "SetSkyClearColor", &Environment::SetSkyClearColor },
			{ "ResetSkyClearColor", &Environment::ResetSkyClearColor },
			{ "HasParticleSystem", &Environment::HasParticleSystem },
			{ "ParseResourceScript", &Environment::ParseResourceScript },
			{ "HasParticleTemplate", &Environment::HasParticleTemplate },
			{ "CreateParticleSystem", &Environment::CreateParticleSystem },
			{ "DestroyParticleSystem", &Environment::DestroyParticleSystem },
			{ "SetParticleSystemPosition", &Environment::SetParticleSystemPosition },
			{ "SetParticleSystemDirection", &Environment::SetParticleSystemDirection },
			{ "SetParticleSystemEmitting", &Environment::SetParticleSystemEmitting },
			{ "SetParticleSystemVisible", &Environment::SetParticleSystemVisible },
			{ "SetParticleSystemSpeedFactor", &Environment::SetParticleSystemSpeedFactor },
			{ "SetParticleSystemKeepLocalSpace", &Environment::SetParticleSystemKeepLocalSpace },
			{ "SetParticleSystemMaterial", &Environment::SetParticleSystemMaterial },
			{ "SetParticleSystemRenderQueueGroup", &Environment::SetParticleSystemRenderQueueGroup },
			{ "SetParticleSystemParticleQuota", &Environment::SetParticleSystemParticleQuota },
			{ "SetParticleSystemDefaultDimensions", &Environment::SetParticleSystemDefaultDimensions },
			{ "SetParticleSystemNonVisibleUpdateTimeout", &Environment::SetParticleSystemNonVisibleUpdateTimeout },
			{ "AttachParticleSystemToCamera", &Environment::AttachParticleSystemToCamera },
			{ "AttachParticleSystemToObject", &Environment::AttachParticleSystemToObject },
			{ "AttachParticleSystemToBone", &Environment::AttachParticleSystemToBone },
			{ "DetachParticleSystem", &Environment::DetachParticleSystem },
			{ "UpdateParticleFollowers", &Environment::UpdateParticleFollowers },
			{ "GetParticleSystemEmitterCount", &Environment::GetParticleSystemEmitterCount },
			{ "GetParticleEmitterEmissionRate", &Environment::GetParticleEmitterEmissionRate },
			{ "SetParticleEmitterEnabled", &Environment::SetParticleEmitterEnabled },
			{ "SetParticleEmitterEmissionRate", &Environment::SetParticleEmitterEmissionRate },
			{ "SetParticleEmitterDirection", &Environment::SetParticleEmitterDirection },
			{ "SetParticleEmitterPosition", &Environment::SetParticleEmitterPosition },
			{ "SetParticleEmitterVelocity", &Environment::SetParticleEmitterVelocity },
			{ "SetParticleEmitterAngle", &Environment::SetParticleEmitterAngle },
			{ "SetParticleEmitterTimeToLive", &Environment::SetParticleEmitterTimeToLive },
			{ "SetParticleEmitterColor", &Environment::SetParticleEmitterColor },
			// Environment hazards
			{ "GetLightningBolts", &Environment::GetLightningBolts },
			{ "GetLightningColor", &Environment::GetLightningColor },
			{ "SetLightningColor", &Environment::SetLightningColor },
			{ "GetLightningDistance", &Environment::GetLightningDistance },
			{ "SetLightningDistance", &Environment::SetLightningDistance },
			{ "GetLightningDuration", &Environment::GetLightningDuration },
			{ "SetLightningDuration", &Environment::SetLightningDuration },
			{ "GetLightningMaxDelay", &Environment::GetLightningMaxDelay },
			{ "SetLightningMaxDelay", &Environment::SetLightningMaxDelay },
			{ "GetLightningMinDelay", &Environment::GetLightningMinDelay },
			{ "SetLightningMinDelay", &Environment::SetLightningMinDelay },
			{ "GetLightningSound", &Environment::GetLightningSound },
			{ "SetLightningSound", &Environment::SetLightningSound },
			{ "StartLightning", &Environment::StartLightning },
			{ "StopLightning", &Environment::StopLightning },
			{ "FireLightning", &Environment::FireLightning },
			{ "StartLava", &Environment::StartLava },
			{ "StopLava", &Environment::StopLava },
			{ "SetLava", &Environment::SetLava },
			{ "SetGlare", &Environment::SetGlare },
			{ "GetParticleEmitterType", &Environment::GetParticleEmitterType },
			{ "GetParticleEmitterParameterNames", &Environment::GetParticleEmitterParameterNames },
			{ "GetParticleEmitterParameter", &Environment::GetParticleEmitterParameter },
			{ "SetParticleEmitterParameter", &Environment::SetParticleEmitterParameter },
			{ "GetParticleSystemAffectorCount", &Environment::GetParticleSystemAffectorCount },
			{ "GetParticleAffectorType", &Environment::GetParticleAffectorType },
			{ "GetParticleAffectorParameterNames", &Environment::GetParticleAffectorParameterNames },
			{ "GetParticleAffectorParameter", &Environment::GetParticleAffectorParameter },
			{ "SetParticleAffectorParameter", &Environment::SetParticleAffectorParameter },
			{ "GetShowBoundingBoxes", &Environment::GetShowBoundingBoxes },
			{ "SetShowBoundingBoxes", &Environment::SetShowBoundingBoxes },
			{ "GetShowDebugShadows", &Environment::GetShowDebugShadows },
			{ "SetShowDebugShadows", &Environment::SetShowDebugShadows },
			{ "GetViewportShadowsEnabled", &Environment::GetViewportShadowsEnabled },
			{ "SetViewportShadowsEnabled", &Environment::SetViewportShadowsEnabled },
			{ "GetViewportOverlaysEnabled", &Environment::GetViewportOverlaysEnabled },
			{ "SetViewportOverlaysEnabled", &Environment::SetViewportOverlaysEnabled },
			{ "GetLightingMode", &Environment::GetLightingMode },
			{ "SetLightingMode", &Environment::SetLightingMode },
			{ "GetRetroLightingMode", &Environment::GetRetroLightingMode },
			{ "SetRetroLightingMode", &Environment::SetRetroLightingMode },
			{ "EnforceLightingMode", &Environment::EnforceLightingMode },
			{ "RequestRenderProfile", &Environment::RequestRenderProfile },
			{ "GetRequestedRenderProfile", &Environment::GetRequestedRenderProfile },
			{ "GetEffectiveRenderProfile", &Environment::GetEffectiveRenderProfile },
			{ "GetUserRenderProfile", &Environment::GetUserRenderProfile },
			{ "SupportsRenderProfile", &Environment::SupportsRenderProfile },
			{ "GetRenderCapabilities", &Environment::GetRenderCapabilities },
			// Optional renderer-effect intent. Fails closed when OpenShim is
			// absent or predates the render-effect ABI.
			{ "SetRenderEffectEnabled", &Render::SetRenderEffectEnabled },
			{ "SetRenderEffectFloat", &Render::SetRenderEffectFloat },
			{ "GetRenderEffectStatus", &Render::GetRenderEffectStatus },
			{ "ResetRenderEffects", &Render::ResetRenderEffects },
			{ "GetSceneVisibilityMask", &Environment::GetSceneVisibilityMask },
			{ "SetSceneVisibilityMask", &Environment::SetSceneVisibilityMask },
			{ "HasSkyBoxNode", &Environment::HasSkyBoxNode },
			{ "HasSkyDomeNode", &Environment::HasSkyDomeNode },
			{ "HasSkyPlaneNode", &Environment::HasSkyPlaneNode },

			// Mission-scoped Ogre StaticGeometry. Create performs a bulk build so
			// Lua never needs one native call per instance per frame.
			{ "SetExplosionEventsEnabled", &ExplosionEvents::SetEnabled },
			{ "DrainExplosionEvents", &ExplosionEvents::Drain },
			{ "SetCraftDeathFire", &Patch::CraftDeathFire::Set },
			{ "SetCommandCategory", &CommandCategory::Set },
			{ "CreateStaticGeometry", &StaticGeometry::Create },
			{ "DestroyStaticGeometry", &StaticGeometry::Destroy },
			{ "DestroyAllStaticGeometry", &StaticGeometry::DestroyAll },
			{ "GetStaticGeometryInfo", &StaticGeometry::GetInfo },
			{ "SetStaticGeometryVisible", &StaticGeometry::SetVisible },

			// Mission-scoped free-standing point lights (Docs/POINT_LIGHTS.md).
			// Capped at 8; every light competes for per-renderable light slots.
			{ "CreatePointLight", &PointLights::Create },
			{ "SetPointLightPosition", &PointLights::SetPosition },
			{ "SetPointLightColour", &PointLights::SetColour },
			{ "SetPointLightRange", &PointLights::SetRange },
			{ "SetPointLightAttenuation", &PointLights::SetAttenuation },
			{ "SetPointLightPowerScale", &PointLights::SetPowerScale },
			{ "SetPointLightVisible", &PointLights::SetVisible },
			{ "DestroyPointLight", &PointLights::Destroy },
			{ "DestroyAllPointLights", &PointLights::DestroyAll },
			{ "HasPointLight", &PointLights::Has },
			{ "GetPointLightInfo", &PointLights::GetInfo },
			{ "GetPointLightStats", &PointLights::GetStats },

			// Culling
			{ "GetCullDistance", &Culling::GetCullDistance },
			{ "SetCullDistance", &Culling::SetCullDistance },
			{ "GetCullingEnabled", &Culling::GetCullingEnabled },
			{ "SetCullingEnabled", &Culling::SetCullingEnabled },

			// Overlay
			{ "ResetOverlaySupport", &Overlay::ResetOverlaySupport },
			{ "CreateOverlay", &Overlay::CreateOverlay },
			{ "DestroyOverlay", &Overlay::DestroyOverlay },
			{ "ShowOverlay", &Overlay::ShowOverlay },
			{ "HideOverlay", &Overlay::HideOverlay },
			{ "SetOverlayZOrder", &Overlay::SetOverlayZOrder },
			{ "SetOverlayScroll", &Overlay::SetOverlayScroll },
			{ "CreateOverlayElement", &Overlay::CreateOverlayElement },
			{ "DestroyOverlayElement", &Overlay::DestroyOverlayElement },
			{ "HasOverlayElement", &Overlay::HasOverlayElement },
			{ "AddOverlay2D", &Overlay::AddOverlay2D },
			{ "RemoveOverlay2D", &Overlay::RemoveOverlay2D },
			{ "AddOverlayElementChild", &Overlay::AddOverlayElementChild },
			{ "RemoveOverlayElementChild", &Overlay::RemoveOverlayElementChild },
			{ "ShowOverlayElement", &Overlay::ShowOverlayElement },
			{ "HideOverlayElement", &Overlay::HideOverlayElement },
			{ "SetOverlayMetricsMode", &Overlay::SetOverlayMetricsMode },
			{ "SetOverlayPosition", &Overlay::SetOverlayPosition },
			{ "SetOverlayDimensions", &Overlay::SetOverlayDimensions },
			{ "SetOverlayMaterial", &Overlay::SetOverlayMaterial },
			{ "SetOverlayParameter", &Overlay::SetOverlayParameter },
			{ "SetOverlayColor", &Overlay::SetOverlayColor },
			{ "SetOverlayCaption", &Overlay::SetOverlayCaption },
			{ "SetOverlayTextFont", &Overlay::SetOverlayTextFont },
			{ "AddOverlayFontDirectory", &Overlay::AddOverlayFontDirectory },
			{ "SetOverlayTextColor", &Overlay::SetOverlayTextColor },
			{ "SetOverlayTextCharHeight", &Overlay::SetOverlayTextCharHeight },

			// GameObject
			{ "SetAsUser",		&GameObject::SetAsUser },
			{ "IsCommTowerPowered", &GameObject::IsCommTowerPowered },
            { "IsGunTowerPowered", &GameObject::IsGunTowerPowered },
            { "IsPowered", &GameObject::IsPowered },
            { "TogglePower", &GameObject::TogglePower },
            { "SetUnitAggression", &GameObject::SetUnitAggression },
            { "GetUnitAggression", &GameObject::GetUnitAggression },
            { "ClearUnitAggression", &GameObject::ClearUnitAggression },
			{ "IsObjectiveOn",	&GameObject::IsObjectiveOn },
			{ "GetHandle",		&GameObject::GetHandle },
			{ "GetEntityVisible", &GameObject::GetEntityVisible },
			{ "GetEntityCastShadows", &GameObject::GetEntityCastShadows },
			{ "GetEntityRenderingDistance", &GameObject::GetEntityRenderingDistance },
			{ "GetEntityVisibilityFlags", &GameObject::GetEntityVisibilityFlags },
			{ "GetEntityQueryFlags", &GameObject::GetEntityQueryFlags },
			{ "GetEntityRenderQueueGroup", &GameObject::GetEntityRenderQueueGroup },
			{ "SetEntityVisible", &GameObject::SetEntityVisible },
			{ "SetEntityCastShadows", &GameObject::SetEntityCastShadows },
			{ "SetEntityRenderingDistance", &GameObject::SetEntityRenderingDistance },
			{ "SetEntityVisibilityFlags", &GameObject::SetEntityVisibilityFlags },
			{ "SetEntityQueryFlags", &GameObject::SetEntityQueryFlags },
			{ "SetEntityRenderQueueGroup", &GameObject::SetEntityRenderQueueGroup },
			{ "SetSubEntityVisible", &GameObject::SetSubEntityVisible },
			{ "SetSubEntityRenderQueueGroup", &GameObject::SetSubEntityRenderQueueGroup },
			{ "GetSubEntityRenderQueueGroup", &GameObject::GetSubEntityRenderQueueGroup },
			{ "GetSubEntityCount", &GameObject::GetSubEntityCount },
			{ "GetSubEntityMaterial", &GameObject::GetSubEntityMaterial },
			{ "SetSubEntityMaterial", &GameObject::SetSubEntityMaterial },
			{ "SetEntityMaterial", &GameObject::SetEntityMaterial },
			{ "GetNumSubEntities", &GameObject::GetNumSubEntities },
			{ "GetMaterialName", &GameObject::GetMaterialName },
			{ "SetMaterialName", &GameObject::SetMaterialName },
			{ "MaterialExists", &GameObject::MaterialExists },
			{ "CloneMaterial", &GameObject::CloneMaterial },
			{ "SetMaterialTexture", &GameObject::SetMaterialTexture },
			{ "SetMaterialTextureScroll", &GameObject::SetMaterialTextureScroll },
			{ "SetMaterialTextureScale", &GameObject::SetMaterialTextureScale },
			{ "SetMaterialTextureWindow", &GameObject::SetMaterialTextureWindow },
			{ "SetMaterialTextureRotate", &GameObject::SetMaterialTextureRotate },
			{ "SetMaterialTextureScrollAnimation", &GameObject::SetMaterialTextureScrollAnimation },
			{ "SetMaterialTextureRotateAnimation", &GameObject::SetMaterialTextureRotateAnimation },
			{ "GetTerrainMaterialName", &GameObject::GetTerrainMaterialName },
			{ "SetTerrainTextureSet", &GameObject::SetTerrainTextureSet },
			{ "GetMaterialPassColors", &GameObject::GetMaterialPassColors },
			{ "SetMaterialPassColors", &GameObject::SetMaterialPassColors },
            { "SetMaterialShaderVector", &GameObject::SetMaterialShaderVector },
            { "SetUnitTint", &GameObject::SetUnitTint },
            { "ClearUnitTint", &GameObject::ClearUnitTint },
            { "SetTeamColor", &GameObject::SetTeamColor },
            { "ClearTeamColor", &GameObject::ClearTeamColor },
            { "EntityLocalPoint", &GameObject::EntityLocalPoint },
            { "RaycastObjectSurface", &GameObject::RaycastObjectSurface },
            { "RaycastTerrain", &GameObject::RaycastTerrain },
            { "HasLineOfSight", &GameObject::HasLineOfSight },
            { "ComputeFiringSolution", &GameObject::ComputeFiringSolution },
            { "CloneSurfaceMaterial", &GameObject::CloneSurfaceMaterial },
            { "ReleaseSurfaceMaterial", &GameObject::ReleaseSurfaceMaterial },
            { "SetSurfaceTexture", &GameObject::SetSurfaceTexture },
            { "SetMaterialTextureAlias", &GameObject::SetMaterialTextureAlias },
            { "SetSurfaceFragmentProgram", &GameObject::SetSurfaceFragmentProgram },
            { "SetReactiveChunksEnabled", &GameObject::SetReactiveChunksEnabled },
            { "SetSurfaceMaterial", &GameObject::SetSurfaceMaterial },
            { "GetWeaponMuzzlePosition", &GameObject::GetWeaponMuzzlePosition },
            { "GetHardpointTransform", &GameObject::GetHardpointTransform },
            { "GetBoneTransform", &GameObject::GetBoneTransform },
			{ "SetHeadlightDiffuse", &GameObject::SetHeadlightDiffuse },
			{ "SetHeadlightSpecular", &GameObject::SetHeadlightSpecular },
			{ "SetHeadlightRange", &GameObject::SetHeadlightRange },
			{ "SetHeadlightVisible", &GameObject::SetHeadlightVisible },
			{ "GetLightPowerScale", &GameObject::GetLightPowerScale },
			{ "SetLightPowerScale", &GameObject::SetLightPowerScale },
			{ "GetLightPosition", &GameObject::GetLightPosition },
			{ "SetLightPosition", &GameObject::SetLightPosition },
			{ "GetLightDirection", &GameObject::GetLightDirection },
			{ "SetLightDirection", &GameObject::SetLightDirection },
			{ "SetLightAttenuation", &GameObject::SetLightAttenuation },
			{ "HasEntityAnimation", &GameObject::HasEntityAnimation },
			{ "GetEntityAnimationInfo", &GameObject::GetEntityAnimationInfo },
			{ "SetEntityAnimationEnabled", &GameObject::SetEntityAnimationEnabled },
			{ "SetEntityAnimationLoop", &GameObject::SetEntityAnimationLoop },
			{ "SetEntityAnimationWeight", &GameObject::SetEntityAnimationWeight },
			{ "SetEntityAnimationTime", &GameObject::SetEntityAnimationTime },
			{ "GetMass", &GameObject::GetMass },
			{ "SetMass", &GameObject::SetMass },
			{ "GetObj",			&GameObject::GetObj },
			{ "GetConstructionRigSelectionInfo", &GameObject::GetConstructionRigSelectionInfo },
			{ "GetSelectedWeaponMask", &GameObject::GetSelectedWeaponMask },
			{ "GetWeaponSelectionInfo", &GameObject::GetWeaponSelectionInfo },
			{ "GetAiProcess", &GameObject::GetAiProcess },
			{ "GetAiProcessTypeName", &GameObject::GetAiProcessTypeName },
			{ "GetAiProcessInfo", &GameObject::GetAiProcessInfo },
			{ "GetAiProcessState", &GameObject::GetAiProcessState },
			{ "GetAiTaskInfo", &GameObject::GetAiTaskInfo },
			{ "GetAiTaskFieldScan", &GameObject::GetAiTaskFieldScan },
			{ "GetAiTaskState", &GameObject::GetAiTaskState },
			{ "GetAiState", &GameObject::GetAiState },
			{ "GetAiPath", &GameObject::GetAiPath },
			{ "GetPathCell", &GameObject::GetPathCell },
			{ "GetPathRegion", &GameObject::GetPathRegion },
			{ "IsPathReachable", &GameObject::IsPathReachable },
			{ "FindPath", &GameObject::FindPath },
			{ "PathOverObject", &PathBlock::PathOverObject },
			{ "GetAiGridCell", &GameObject::GetAiGridCell },
			// Mission paths
			{ "AllPaths", &MissionPaths::AllPaths },
			{ "BuildPath", &MissionPaths::BuildPath },
			{ "AddPathPoint", &MissionPaths::AddPathPoint },
			{ "RemovePath", &MissionPaths::RemovePath },
			{ "RemovePathPoint", &MissionPaths::RemovePathPoint },
			{ "SetAiTaskState", &GameObject::SetAiTaskState },
			{ "GetAiRecycleTaskState", &GameObject::GetAiRecycleTaskState },
			{ "GetRadarRange",	&GameObject::GetRadarRange },
			{ "SetRadarRange",	&GameObject::SetRadarRange },
			{ "GetRadarPeriod", &GameObject::GetRadarPeriod },
			{ "SetRadarPeriod", &GameObject::SetRadarPeriod },
			{ "GetVelocJam",	&GameObject::GetVelocJam },
			{ "SetVelocJam",	&GameObject::SetVelocJam },

			// Weapon control
			{ "FireWeapons",		&WeaponControl::FireWeapons },
			{ "FireSpecialWeapon",	&WeaponControl::FireSpecialWeapon },
			{ "CeaseFire",		&WeaponControl::CeaseFire },
			{ "GetWeaponEnabled",	&WeaponControl::GetWeaponEnabled },
			{ "SetWeaponEnabled",	&WeaponControl::SetWeaponEnabled },
			{ "IsSpecialActive",	&WeaponControl::IsSpecialActive },
			{ "GetHardpoint",		&WeaponControl::GetHardpoint },
			{ "SetWeaponBarrels",	&WeaponBarrels::SetWeaponBarrels },
			{ "GetWeaponBarrels",	&WeaponBarrels::GetWeaponBarrels },

			// Graphics Options
			{ "GetFullscreen", &GraphicsOptions::GetFullscreen },
			{ "GetGameResolution", &GraphicsOptions::GetGameResolution },
			{ "GetUIScaling", &GraphicsOptions::GetUIScaling },

			// Renderer
			{ "SetWireframe", &Renderer::SetWireframe },
			{ "GetWireframe", &Renderer::GetWireframe },
			{ "DrawLine", &Renderer::DrawLine },
			{ "DrawBox", &Renderer::DrawBox },
			{ "ClearVisuals", &Renderer::ClearVisuals },

			// IO
			{ "GetGameKey", &IO::GetGameKey },
			{ "IsGameUiOpen", &IO::IsGameUiOpen },
			{ "IsPauseMenuOpen", &IO::IsPauseMenuOpen },
			{ "GetPauseMenuDebugState", &IO::GetPauseMenuDebugState },
			{ "IsTextEntryActive", &IO::IsTextEntryActive },
			{ "IsAllyPromptOpen", &IO::IsAllyPromptOpen },
			{ "SetChatOnEnter", &IO::SetChatOnEnter },
			{ "GetTextEntryDebugState", &IO::GetTextEntryDebugState },

			// Multiplayer
			{ "BuildAsyncObject", &Multiplayer::BuildAsyncObject },
			{ "BuildSyncObject", &Multiplayer::BuildSyncObject },
			{ "GetShowKillMessages", &Patches::GetShowKillMessages },
			{ "SetShowKillMessages", &Patches::SetShowKillMessages },
			{ "GetPlayerNetworkStats", &Multiplayer::GetPlayerNetworkStats },
			{ "GetNetworkTrafficStats", &Multiplayer::GetNetworkTrafficStats },
			{ "GetCustomKillMessage", &Patches::GetCustomKillMessage },
			{ "SetCustomKillMessage", &Patches::SetCustomKillMessage },
			{ "GetLives", &Multiplayer::GetLives },
			{ "SetLives", &Multiplayer::SetLives },
			{ "GetMyNetID", &Multiplayer::GetMyNetID },
			{ "GetShowScoreboard", &Multiplayer::GetShowScoreboard },
			{ "SetShowScoreboard", &Multiplayer::SetShowScoreboard },
			{ "DisableStartingRecycler", &Multiplayer::DisableStartingRecycler },
			{ "AdoptObject", &Multiplayer::AdoptObject },
			// Net identity
			{ "GetNetworkID", &Multiplayer::GetNetworkID },
			{ "GetHandleFromNetworkID", &Multiplayer::GetHandleFromNetworkID },
			{ "GetOwnerID", &Multiplayer::GetOwnerID },
			{ "AllPlayers", &Multiplayer::AllPlayers },
			{ "IsDeathmatch", &Multiplayer::IsDeathmatch },
			{ "GetNetGameOptions", &Multiplayer::GetNetGameOptions },
			{ "GetStartLocation", &Multiplayer::GetStartLocation },
			{ "SetStartLocation", &Multiplayer::SetStartLocation },

			// Ordnance
			{ "BuildOrdnance", &Ordnance::BuildOrdnance },
			{ "GetOrdnanceAttribute", &Ordnance::GetOrdnanceAttribute },
			{ "GetCoeffBallistic", &Ordnance::GetCoeffBallistic },
			{ "SetCoeffBallistic", &Ordnance::SetCoeffBallistic },

			// OS
			{ "GetClock", &OS::GetClock },
			{ "GetClockMs", &OS::GetClockMs },
			{ "GetScreenResolution", &OS::GetScreenResolution },
			{ "MessageBox",			 &OS::MessageBox },
			{ "SaveGame",			 &OS::SaveGame },

			// Radar
			{ "SetRadarPresentation", &Radar::SetPresentation },
            { "SetBz2HudPresentationEnabled", &InterfacePresentation::SetEnabled },
            { "SetRadarTerrain", &Radar::SetTerrain },
            { "SetRadarMesh", &Radar::SetMesh },
            { "IsRadarMeshDrawing", &Radar::IsMeshDrawing },
            { "GetRadarLayout", &Radar::GetLayout },
			{ "GetRadarState", &Radar::GetState },
			{ "SetRadarState", &Radar::SetState },
			{ "GetRadarSizeScale", &Radar::GetSizeScale },
			{ "SetRadarSizeScale", &Radar::SetSizeScale },
			{ "RefreshEdgePathBounds", &Radar::RefreshEdgePathBounds },
			{ "SetEdgePathCoords", &Radar::SetEdgePathCoords },

			// Patches
			{ "AddScrapSilent",     &Patches::AddScrapSilent },
			{ "GetTeamEngineFlameColor", &Patches::GetTeamEngineFlameColor },
			{ "SetTeamEngineFlameColor", &Patches::SetTeamEngineFlameColor },
			{ "ClearTeamEngineFlameColor", &Patches::ClearTeamEngineFlameColor },
			{ "GetDamageFlashEnabled", &Patches::GetDamageFlashEnabled },
			{ "SetDamageFlashEnabled", &Patches::SetDamageFlashEnabled },
			{ "GetHeatFlashEnabled", &Patches::GetHeatFlashEnabled },
			{ "SetHeatFlashEnabled", &Patches::SetHeatFlashEnabled },
			{ "GetStockStatusHudVisible", &Patches::GetStockStatusHudVisible },
			{ "SetStockStatusHudVisible", &Patches::SetStockStatusHudVisible },
			{ "GetStockHudVisible", &Patches::GetStockHudVisible },
			{ "SetStockHudVisible", &Patches::SetStockHudVisible },
			{ "GetInfiniteAmmo", &Patches::GetInfiniteAmmo },
			{ "SetInfiniteAmmo", &Patches::SetInfiniteAmmo },
			{ "GetInfiniteScrap", &Patches::GetInfiniteScrap },
			{ "SetInfiniteScrap", &Patches::SetInfiniteScrap },
			{ "GetGlobalTurbo",     &Patches::GetGlobalTurbo },
			{ "SetGlobalTurbo",     &Patches::SetGlobalTurbo },
			{ "GetUnitTurbo", &Patches::GetUnitTurbo },
			{ "SetUnitTurbo", &Patches::SetUnitTurbo },
			{ "GetOrdnanceVelocInheritance", &Patches::GetOrdnanceVelocInheritance },
			{ "SetOrdnanceVelocInheritance", &Patches::SetOrdnanceVelocInheritance },
			{ "GetOrdnanceVelocMode", Patches::GetOrdnanceVelocMode },
			{ "SetOrdnanceVelocMode", Patches::SetOrdnanceVelocMode },
			{ "GetShotConvergence", &Patches::GetShotConvergence },
			{ "SetShotConvergence", &Patches::SetShotConvergence },
			{ "GetPlayerReticleShotConvergence", &Patches::GetPlayerReticleShotConvergence },
			{ "SetPlayerReticleShotConvergence", &Patches::SetPlayerReticleShotConvergence },
			{ "GetWeaponMask", &Patches::GetWeaponMask },
			{ "GetUnitVoThrottle", &Patches::GetUnitVoThrottle },
			{ "SetUnitVoThrottle", &Patches::SetUnitVoThrottle },
			{ "GetUnitVoQueueDepthLimit", &Patches::GetUnitVoQueueDepthLimit },
			{ "SetUnitVoQueueDepthLimit", &Patches::SetUnitVoQueueDepthLimit },
			{ "GetUnitVoQueueStaleMs", &Patches::GetUnitVoQueueStaleMs },
			{ "SetUnitVoQueueStaleMs", &Patches::SetUnitVoQueueStaleMs },
			{ "GetUnitVoMuted", &Patches::GetUnitVoMuted },
			{ "SetUnitVoMuted", &Patches::SetUnitVoMuted },
			{ "GetUnitVoAlternates", &Patches::GetUnitVoAlternates },
			{ "SetUnitVoAlternates", &Patches::SetUnitVoAlternates },
			{ "SetUnderAttackAlertMode", &Patches::SetUnderAttackAlertMode },
			{ "SetTargetReticlePopupMode", &Patches::SetTargetReticlePopupMode },
			{ "SetBomberAiRangeEnabled", &Patches::SetBomberAiRangeEnabled },
			{ "SetLegacyTankAiEnabled", &Patches::SetLegacyTankAiEnabled },
			{ "SetLegacyTankAiMode", &Patches::SetLegacyTankAiMode },
			{ "SetFollowEngageEnabled", &Patches::SetFollowEngageEnabled },
			{ "SetDefendRefreshEnabled", &Patches::SetDefendRefreshEnabled },
			{ "SetAiHold", &Patches::SetAiHold },
			{ "SetHowitzerVolleyEnabled", &Patches::SetHowitzerVolleyEnabled },
			{ "SetWeaponMaskCarrierBiasEnabled", &Patches::SetWeaponMaskCarrierBiasEnabled },
			{ "SetAiOdfGameplayTuningEnabled", &Patches::SetAiOdfGameplayTuningEnabled },
			{ "SetAiUnitTuning", &Patches::SetAiUnitTuning },
			{ "HasNativeDamageResistance", &DamageResistance::HasNativeDamageResistance },
			{ "HasVehicleControl", &VehicleControl::HasVehicleControl },
			{ "ClaimVehicleControl", &VehicleControl::ClaimVehicleControl },
			{ "SetVehicleControls", &VehicleControl::SetVehicleControls },
			{ "GetVehicleControlState", &VehicleControl::GetVehicleControlState },
			{ "ReleaseVehicleControl", &VehicleControl::ReleaseVehicleControl },
			{ "ResetVehicleControls", &VehicleControl::ResetVehicleControls },
			{ "SetUnitDamageMultiplier", &DamageResistance::SetUnitDamageMultiplier },
			{ "ClearUnitDamageMultiplier", &DamageResistance::ClearUnitDamageMultiplier },
			{ "ResetUnitDamageMultipliers", &DamageResistance::ResetUnitDamageMultipliers },
			{ "SetUnitPerformance", &UnitEffects::SetUnitPerformance },
			{ "GetUnitPerformance", &UnitEffects::GetUnitPerformance },
			{ "SetRedField", &UnitEffects::SetRedField },
			{ "IsRedFieldActive", &UnitEffects::IsRedFieldActive },
			{ "SetPhantomVir", &UnitEffects::SetPhantomVir },
			{ "IsPhantomVirActive", &UnitEffects::IsPhantomVirActive },
			{ "GetAiUnitTuning", &Patches::GetAiUnitTuning },
			{ "ClearAiUnitTuning", &Patches::ClearAiUnitTuning },
			{ "ClearAllAiUnitTuning", &Patches::ClearAllAiUnitTuning },
			{ "SetAiTargetSelectEnabled", &Patches::SetAiTargetSelectEnabled },
			{ "GetAiTargetSelectEnabled", &Patches::GetAiTargetSelectEnabled },
			{ "SetAiTargetScoringEnabled", &Patches::SetAiTargetScoringEnabled },
			{ "GetAiTargetScoringEnabled", &Patches::GetAiTargetScoringEnabled },
			{ "SetTurretAimPitchEnabled", &Patches::SetTurretAimPitchEnabled },
			{ "AllowRallyPoints", &Patches::AllowRallyPoints },
			{ "AllowCoopProductionSharing", &Patches::AllowCoopProductionSharing },
			{ "AllowAiStrandedCredit", &Patches::AllowAiStrandedCredit },
			{ "AllowDepotMultiUnitService", &Patches::AllowDepotMultiUnitService },
			{ "SetTechBuildingNetworkEnabled", &Patches::SetTechBuildingNetworkEnabled },
			{ "OpenShimAllPeersMatch", &Patches::OpenShimAllPeersMatch },
			{ "OpenShimMpGateLiftActive", &Patches::OpenShimMpGateLiftActive },
			{ "AllPeersMatchExu", &Patches::AllPeersMatchExu },
			{ "SetMruNetworkEnabled", &Patches::SetMruNetworkEnabled },
			{ "PollMruDeployChange", &Patches::PollMruDeployChange },
			{ "SetMruDeployed", &Patches::SetMruDeployed },
			{ "GetMruDeployStates", &Patches::GetMruDeployStates },
			{ "HoldRemotePose", &Patches::HoldRemotePose },
			{ "SetCraftPaint", &Patches::SetCraftPaint },
			{ "GetLocalCraftPaint", &Patches::GetLocalCraftPaint },
			{ "SetAttackRevealEnabled", &Patches::SetAttackRevealEnabled },
			{ "SetJumpSnipeCrouch", &Patches::SetJumpSnipeCrouch },
			{ "SetPlant", &Plant::SetPlant },
			{ "IsPlant", &Plant::IsPlant },
			{ "SetUserAmmoWarning", &BettyVoice::SetUserAmmoWarning },
			{ "GetUserAmmoWarning", &BettyVoice::GetUserAmmoWarning },
			{ "PlayUserAmmoWarning", &BettyVoice::PlayUserAmmoWarning },
			{ "ResetMissionHookOverrides", &Patches::ResetMissionHookOverrides },

			// Small calls
			{ "ClearMessages", &SmallCalls::ClearMessages },
			{ "DisplayMessage", &SmallCalls::DisplayMessage },
			{ "GetEjectSound", &SmallCalls::GetEjectSound },
			{ "SetEjectSound", &SmallCalls::SetEjectSound },
			{ "GetHopOutSound", &SmallCalls::GetHopOutSound },
			{ "SetHopOutSound", &SmallCalls::SetHopOutSound },
			{ "GetPersonEjectRatio", &SmallCalls::GetPersonEjectRatio },
			{ "SetPersonEjectRatio", &SmallCalls::SetPersonEjectRatio },
			{ "IsPortable", &SmallCalls::IsPortable },
			{ "SetPortable", &SmallCalls::SetPortable },
			{ "MakeScrapField", &SmallCalls::MakeScrapField },
			{ "HasSatellite", &SmallCalls::HasSatellite },
			{ "ActivateSatellite", &SmallCalls::ActivateSatellite },
			{ "DeactivateSatellite", &SmallCalls::DeactivateSatellite },
			{ "EnableSatellite", &SmallCalls::EnableSatellite },
			{ "DisableSatellite", &SmallCalls::DisableSatellite },
			{ "ResetSatellite", &SmallCalls::ResetSatellite },
			{ "UnitMessage", &SmallCalls::UnitMessage },
			{ "UnitMessageDirect", &SmallCalls::UnitMessageDirect },
			{ "GetUnitMessage", &SmallCalls::GetUnitMessage },
			{ "StopUnitMessage", &SmallCalls::StopUnitMessage },
			{ "IsUnitMessagePlaying", &SmallCalls::IsUnitMessagePlaying },
			{ "GetSettingBool", &SmallCalls::GetSettingBool },
			{ "GetSettingInt", &SmallCalls::GetSettingInt },
			{ "GetSettingFloat", &SmallCalls::GetSettingFloat },
			{ "GetSettingString", &SmallCalls::GetSettingString },
			{ "SaveSettingBool", &SmallCalls::SaveSettingBool },
			{ "SaveSettingInt", &SmallCalls::SaveSettingInt },
			{ "SaveSettingFloat", &SmallCalls::SaveSettingFloat },
			{ "SaveSettingString", &SmallCalls::SaveSettingString },
			{ "DeleteSetting", &SmallCalls::DeleteSetting },
			{ "FileExists", &SmallCalls::FileExists },
			{ "GetCurDate", &SmallCalls::GetCurDate },
			{ "GetCurTime", &SmallCalls::GetCurTime },
			{ "GetTimeDiff", &SmallCalls::GetTimeDiff },
			{ "GetAIMapBorder", &SmallCalls::GetAIMapBorder },
			{ "SetAIMapBorder", &SmallCalls::SetAIMapBorder },

			// Diagnostics: logs\exu_selftest.txt only (Util/DiagnosticReport.h)
			{ "WriteDiagnosticReport", &DiagnosticReportApi::WriteDiagnosticReport },

			// Play Options
			{ "GetAutoLevel",	 &PlayOption::GetAutoLevel },
			{ "SetAutoLevel",	 &PlayOption::SetAutoLevel },
			{ "GetDifficulty",   &PlayOption::GetDifficulty },
			{ "SetDifficulty",   &PlayOption::SetDifficulty },
			{ "GetTLI",			 &PlayOption::GetTLI },
			{ "SetTLI",			 &PlayOption::SetTLI },
			{ "GetReverseMouse", &PlayOption::GetReverseMouse },
			{ "SetReverseMouse", &PlayOption::SetReverseMouse },

			// Radar
			// Reticle
			{ "GetReticleMatrix", &Reticle::GetMatrix },
			{ "GetReticleObject", &Reticle::GetObject },
			{ "GetReticlePos",    &Reticle::GetPosition },
			{ "GetReticleHit",    &Reticle::GetHit },
			{ "GetReticleRange",  &Reticle::GetRange },
			{ "SetReticleRange",  &Reticle::SetRange },

			// Satellite

			{ "GetSatCameraPos", &Satellite::GetCameraPos },
			{ "GetSatClickPos",  &Satellite::GetClickPos },
			{ "GetSatCursorPos", &Satellite::GetCursorPos },
			{ "GetSatMaxZoom",	 &Satellite::GetMaxZoom },
			{ "SetSatMaxZoom",	 &Satellite::SetMaxZoom },
			{ "GetSatMinZoom",	 &Satellite::GetMinZoom },
			{ "SetSatMinZoom",	 &Satellite::SetMinZoom },
			{ "GetSatPanSpeed",	 &Satellite::GetPanSpeed },
			{ "SetSatPanSpeed",	 &Satellite::SetPanSpeed },
			{ "GetSatState",     &Satellite::GetState },
			{ "GetSatZoom",		 &Satellite::GetZoom },
			{ "SetSatZoom",		 &Satellite::SetZoom },

			// Sound Options
			{ "GetMusicVolume",   &SoundOptions::GetMusicVolume },
			{ "SetMusicTrack",    &SoundOptions::SetMusicTrack },
			{ "PlayMusic",        &SoundOptions::SetMusicTrack },
			{ "StopMusic",        &SoundOptions::StopMusic },
			{ "PauseMusic",       &SoundOptions::PauseMusic },
			{ "ResumeMusic",      &SoundOptions::ResumeMusic },
			{ "GetMusicTrack",    &SoundOptions::GetMusicTrack },
			{ "GetMusicState", &SoundOptions::GetMusicState },
			{ "FadeMusic", &SoundOptions::FadeMusic },
			{ "ChangeMusicTrack", &SoundOptions::ChangeMusicTrack },
			{ "UpdateMusic", &SoundOptions::UpdateMusic },
			{ "ResetMusic", &SoundOptions::ResetMusic },

			// Steam
			{ "GetSteam64", &Steam::GetSteam64 },
            { "GetPlayerSteam64", &Steam::GetPlayerSteam64 },

			// Stock Extensions
			{ "DoString", &StockExtensions::DoString },
			{ "MatrixInverse", &StockExtensions::MatrixInverse },
			{ "ScreenToWorld", &StockExtensions::ScreenToWorld },
            { "SetConstructionHologramEnabled", &ConstructionHologram::SetEnabled },
            { "SetBuildEventsEnabled", &BuildEvents::SetEnabled },
            { "DrainBuildEvents", &BuildEvents::Drain },
            // Producer + scrap
            { "CancelBuild", &ProducerScrap::CancelBuild },
            { "FinishBuild", &ProducerScrap::FinishBuild },
            { "GetBuildTimeLeft", &ProducerScrap::GetBuildTimeLeft },
            { "SetBuildTimeLeft", &ProducerScrap::SetBuildTimeLeft },
            { "GetBuildingOdf", &ProducerScrap::GetBuildingOdf },
            { "GetSelectedBuildOption", &ProducerScrap::GetSelectedBuildOption },
            { "IsUnderConstruction", &ProducerScrap::IsUnderConstruction },
            { "GetActiveConstructions", &ProducerScrap::GetActiveConstructions },
            { "GetCurScrapHold", &ProducerScrap::GetCurScrapHold },
            { "SetCurScrapHold", &ProducerScrap::SetCurScrapHold },
            { "GetMaxScrapHold", &ProducerScrap::GetMaxScrapHold },
            { "SetMaxScrapHold", &ProducerScrap::SetMaxScrapHold },
            { "GetCurrentParam", &ProducerScrap::GetCurrentParam },
            { "GetCurrentWhen", &ProducerScrap::GetCurrentWhen },
            { "GetCurrentWhere", &ProducerScrap::GetCurrentWhere },
            { "IsDeploying", &ProducerScrap::IsDeploying },
            { "IsUndeployed", &ProducerScrap::IsUndeployed },
            { "GetCommandPriority", &ProducerScrap::GetCommandPriority },
            { "SetCommandPriority", &ProducerScrap::SetCommandPriority },
            { "AllBuildings", &ProducerScrap::AllBuildings },
            { "IsTerrainBuildable", &TerrainPlacementBindings::IsTerrainBuildable },
            { "GetObjectBounds", &ObjectBounds::GetObjectBounds },
            { "GetObjectRadius", &ObjectBounds::GetObjectRadius },
            { "IsAreaClear", &ObjectBounds::IsAreaClear },
            { "RegisterConsoleCommand", &ConsoleRegistry::RegisterCommand },
            { "RegisterConsoleVariable", &ConsoleRegistry::RegisterVariable },
            { "UnregisterConsoleItem", &ConsoleRegistry::Unregister },
            { "ExecuteConsoleCommand", &ConsoleRegistry::Execute },
            { "GetConsoleVariable", &ConsoleRegistry::GetVariable },
            { "SetConsoleVariable", &ConsoleRegistry::SetVariable },
            { "ListConsoleItems", &ConsoleRegistry::List },
            { "WorldToScreen", &ProjectionBindings::WorldToScreen },
            { "IsPointInView", &ProjectionBindings::IsPointInView },
			{ "VectorUnrotate", &StockExtensions::VectorUnrotate },

			// Function register table must end with a zero entry
			{ 0, 0 }
		};

		Logging::LogMessage("exu: luaopen_exu called");

		// EXU's own Lua core shares the executable's dummynode; on a build where
		// it moved, the first table EXU creates and resizes would free the host's
		// static node. Check before RegisterFunctions creates any table. luaL_error
		// only builds strings.
		if (!BuildValidation::IsLuaCoreCompatible())
		{
			Logging::LogMessage("exu: refusing to load; the executable's Lua dummynode does not match this EXU build");
			return luaL_error(L, "Extra Utilities does not support this Battlezone 98 Redux build (Lua core mismatch)");
		}

		// Every binding runs behind the C++ exception barrier (LuaCppBarrier.h).
		RegisterFunctions(L, "exu", exuExports);
		Init(L);

		if (!announced)
		{
			announced = true;
			lua_getglobal(L, "print");
			if (lua_isfunction(L, -1))
			{
				lua_pushstring(L, "exu.dll loaded");
				if (lua_pcall(L, 1, 0, 0) != 0)
				{
					lua_pop(L, 1);
				}
			}
			else
			{
				lua_pop(L, 1);
			}
		}

		Logging::LogMessage("exu: luaopen_exu finished");

		return 0;
	}
}

#pragma pop_macro("MessageBox")
