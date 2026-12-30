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

/*
 * PublicAPI.cpp — Implements the stable C-linkage exports declared in
 * include/ExtraUtils.h and owns EXU's Lua-state lifecycle bridge.
 */

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <algorithm>
#include <limits>

#include "About.h"
#include "Patches/StatusHud.h"
#include "Ogre/OgreCameraRuntime.h"
#include "Game/TerrainPlacement.h"
#include "Game/Steam.h"
#include "BasicPatch.h"
#include "Game/AnimationApi.h"
#include "Ogre/OgreSurfaceParameters.h"
#include "Game/CommandReplacement.h"
#include "Game/ContinuityApi.h"
#include "Game/Environment.h"
#include "Game/FirstPersonLayers.h"
#include "Game/DeathCamera.h"
#include "Game/MobileArtillery.h"
#include "Game/PathBlock.h"
#include "Game/Multiplayer.h"
#include "Game/BettyVoice.h"
#include "Game/SmallCalls.h"
#include "Game/Plant.h"
#include "Game/PlayerControls.h"
#include "Game/PointLights.h"
#include "Game/PersonAnimBlend.h"
#include "Game/PilotAnimationPolicy.h"
#include "Game/PilotFsmIntercept.h"
#include "Game/MuzzleFlash.h"
#include "Game/OdfRecoilAnimation.h"
#include "Game/ShellCasings.h"
#include "Gibs/SkinnedGibs.h"
#include "Game/StaticGeometry.h"
#include "Game/ExplosionEvents.h"
#include "Game/BuildEvents.h"
#include "Game/ConstructionHologram.h"
#include "LuaState.h"
#include "LuaCppBarrier.h"
#include "OpenShimBridge.h"
#include "UI/Overlay.h"
#include "Util/PlayOption.h"
#include "Game/Culling.h"
#include "Game/DamageResistance.h"
#include "Game/VehicleControl.h"
#include "Game/WeaponBarrels.h"
#include "Game/GameObject.h"
#include "Patches/AiTargetSelect.h"
#include "Patches/EngineFlameColor.h"
#include "Patches/GlobalTurbo.h"
#include "Patches/KillMessages.h"
#include "Patches/TargetChangedCallback.h"
#include "Patches/UnitDamage.h"
#include "Patches/UnitPerformance.h"
#include "Patches/SunKeep.h"
#include "Patches/TowerPower.h"
#include "Patches/UnitAggression.h"
#include "Patches/CraftDeathFire.h"
#include "Game/CommandCategory.h"
#include "Patches/UnitVo.h"
#include "Scanner.h"
#include "UI/ControlPanel.h"
#include "UI/NativeHud.h"
#include "UI/HudOwnership.h"
#include "UI/InterfacePresentation.h"
#include "UI/Renderer.h"
#include "UI/Radar.h"
#include "Util/Logging.h"
#include "Util/StorageApi.h"
#include "Util/Soundtrack.h"

#include <Windows.h>

#include <cstdio>
#include <cstdint>

namespace ExtraUtilities::Lua
{
	namespace
	{
		constexpr const char* kLifecycleMetatable = "ExtraUtilities.LuaStateLifecycle";
		constexpr const char* kLifecycleRegistryKey = "ExtraUtilities.LuaStateLifecycle.instance";

		int LuaStateLifecycleGc(lua_State* L)
		{
			HandleLuaStateClosing(L);
			return 0;
		}

		void InstallLifecycleSentinel(lua_State* L)
		{
			if (L == nullptr)
			{
				return;
			}

			lua_newuserdata(L, 1);
			if (luaL_newmetatable(L, kLifecycleMetatable) != 0)
			{
				lua_pushcfunction(L, &CppBarrier<&LuaStateLifecycleGc>);
				lua_setfield(L, -2, "__gc");
			}
			lua_setmetatable(L, -2);
			lua_setfield(L, LUA_REGISTRYINDEX, kLifecycleRegistryKey);
		}

		void InitializeDebugConsole()
		{
#ifdef _DEBUG
			static bool initialized = false;
			if (initialized)
			{
				return;
			}

			if (AllocConsole() != FALSE)
			{
				FILE* stream = nullptr;
				freopen_s(&stream, "CONOUT$", "w", stdout);
				SetConsoleTitleA("Extra Utilities Console");
			}
			initialized = true;
#endif
		}
	}

	void HandleLuaStateAttached(lua_State* L)
	{
		if (L == nullptr)
		{
			return;
		}

		// File-system, CRT, mutex, and console work is deliberately performed here
		// rather than from DllMain while the Windows loader lock is held.
		Logging::ResetLogFileForCurrentProcess("exu.log");
		Logging::ResetLogFileForCurrentProcess("exu_native_save.log");
		Logging::ResetLogFileForCurrentProcess("exu_environment_debug.log");
		Logging::ResetLogFileForCurrentProcess("exu_material_debug.log");
		InitializeDebugConsole();
		DamageResistance::ResetMissionState();
		Patch::UnitPerformance::Reset();
		VehicleControl::ResetMissionState();
		ExtraUtilities::WeaponBarrels::Reset();
		Patch::TargetChanged::HandleLuaStateAttached();
		Patch::PreAction::HandleLuaStateAttached();
		InstallLifecycleSentinel(L);
		AnimationApi::Install(L);
		StorageApi::Install(L);
		ContinuityApi::Install(L);
		ShellCasings::Install(L);
		SkinnedGibs::Install(L);
		MuzzleFlash::Install(L);
		PathBlock::Install(L);
		Logging::LogMessage(
			"exu: attached Lua state %p generation=%llu",
			static_cast<void*>(L),
			static_cast<unsigned long long>(state.Generation()));
	}

	// Everything a mission can change through EXU goes back to its default
	// here. The DLL usually unloads right after, which used to be the only
	// reset; a consumer that keeps it loaded would otherwise carry cheats,
	// overrides and engine values into the next mission.
	void ResetMissionScopedState() noexcept
	{
        InterfacePresentation::Reset();
        HudOwnership::Reset();
		OdfRecoilAnimation::Reset();
		Soundtrack::ResetMissionState();
		BasicPatch::ResetRequestedStatusesToDefaults();
		BasicScanner::RestoreAllWritten();
		Radar::ResetProjectionScale();
		PlayOption::RestoreScriptChanges();
		ExtraUtilities::NativeHud::ResetMissionState();
		ControlPanel::ResetMissionState();
		Lua::Patches::ResetStockHudVisibility();
		Renderer::ResetMissionState();
		GameObject::ResetUnitTints();
		OgreSurfaceParameters::Clear();
		GameObject::ClearMaterialCache();
		GameObject::ResetObjectSurfaceRaycast();
		ExtraUtilities::Culling::ResetMissionState();
		Patch::ResetTurboMissionState();
		DamageResistance::ResetMissionState();
		Patch::UnitPerformance::Reset();
		VehicleControl::ResetMissionState();
		ExtraUtilities::WeaponBarrels::Reset();
		Patch::ResetUnitVoMissionState();
		Patch::ResetKillMessages();
		Patch::ResetEngineFlameColors();
		PilotAnimationPolicy::ResetMissionState();
		FirstPersonLayers::ResetMissionState();
		PersonAnimBlend::ResetMissionState();
		DeathCamera::ResetMissionState();
		MobileArtillery::ResetMissionState();
		PathBlock::ResetMissionState();
		Multiplayer::ResetMissionState();
		Plant::ResetMissionState();
		Patch::TowerPower::Reset();
		Patch::UnitAggression::Reset();
		Patch::CraftDeathFire::Reset();
		CommandCategory::ResetMissionState();
		Patch::AiTargetSelect::dispatchEnabled = false;
		Patch::AiTargetSelect::scoreDispatchEnabled = false;
	}

	void HandleLuaStateClosing(lua_State* L) noexcept
	{
		if (L == nullptr || state.Get() != L)
		{
			return;
		}

		try
		{
			// Release all registry references while the originating VM is still
			// valid, then disable native callbacks before invalidating the pointer.
			ReleaseLuaStateBindings(L);
			CommandReplacement::ReleaseState(L);
			PlayerControls::Shutdown();
			Radar::ResetTerrainState();
            InterfacePresentation::Reset();
            HudOwnership::Reset();
            ConstructionHologram::Shutdown();
            BasicPatch::UnloadAllPatches();
			PilotFsmIntercept::Shutdown();
			VehicleControl::Shutdown();
			Plant::Shutdown();
			ExplosionEvents::Shutdown();
			BuildEvents::Shutdown();
			BettyVoice::Shutdown();
			SmallCalls::ShutdownSatelliteOverride();
			Patch::UnitDamage::Shutdown();
			Patch::UnitPerformance::Shutdown();
			Patch::TowerPower::Shutdown();
			Patch::SunKeep::Shutdown();
			Patch::UnitAggression::Shutdown();
			Patch::CraftDeathFire::Shutdown();
			ResetMissionScopedState();
			Overlay::ShutdownOverlaySupport();
			StaticGeometry::Shutdown();
			PointLights::Shutdown();
			// Before the DLL can unload: removes the Ogre frame listener.
			ShellCasings::Shutdown();
			// Removes the death detour and its frame listener as well.
			SkinnedGibs::Shutdown();
			MuzzleFlash::Shutdown();
			Environment::Shutdown();
			state.Clear(L);
			Logging::LogMessage("exu: Lua state closed; native state invalidated");
		}
		catch (...)
		{
			// The frame listener must never outlive the DLL.
            InterfacePresentation::Reset();
			Radar::ResetTerrainState();
            HudOwnership::Reset();
            ConstructionHologram::Shutdown();
			try { BasicPatch::UnloadAllPatches(); } catch (...) {}
			SmallCalls::ShutdownSatelliteOverride();
			Patch::TowerPower::Shutdown();
			Patch::SunKeep::Shutdown();
			Patch::UnitAggression::Shutdown();
			Patch::CraftDeathFire::Shutdown();
			ResetMissionScopedState();
			VehicleControl::Shutdown();
			PlayerControls::Shutdown();
			DamageResistance::ResetMissionState();
			Patch::UnitPerformance::Reset();
			ShellCasings::Shutdown();
			SkinnedGibs::Shutdown();
			MuzzleFlash::Shutdown();
			state.Clear(L);
			OutputDebugStringA("ExtraUtilities: exception during Lua-state shutdown\n");
		}
	}
}

extern "C"
{
    __declspec(dllexport) int __cdecl EXU_WorldToScreen(float x, float y, float z,
        double* screenX, double* screenY, double* depth) noexcept
    {
        if (!screenX || !screenY || !depth) return 0;
        *screenX = *screenY = *depth = 0;
        ExtraUtilities::CameraProjection::Result result;
        if (!ExtraUtilities::OgreCameraRuntime::Project(BZR::VECTOR_3D{x,y,z}, result)) return 0;
        *screenX = result.x; *screenY = result.y; *depth = result.depth; return 1;
    }

    __declspec(dllexport) int __cdecl EXU_IsPointInView(float x, float y, float z, int* visible) noexcept
    {
        if (!visible) return 0;
        *visible = 0; bool result = false;
        if (!ExtraUtilities::OgreCameraRuntime::IsPointInView(BZR::VECTOR_3D{x,y,z}, result)) return 0;
        *visible = result ? 1 : 0; return 1;
    }

    __declspec(dllexport) int __cdecl EXU_IsTerrainBuildable(int team, const char* odf,
        const float* position, const float* facing, float* adjusted) noexcept
    {
        if (!position || !facing || !adjusted) return 6;
        // Copy before writing adjusted so an in-place input/output is valid.
        const BZR::VECTOR_3D p{position[0],position[1],position[2]};
        const BZR::VECTOR_3D f{facing[0],facing[1],facing[2]};
        BZR::VECTOR_3D out;
        const auto result = ExtraUtilities::TerrainPlacement::Query(team, odf, p, f, out);
        adjusted[0] = out.x; adjusted[1] = out.y; adjusted[2] = out.z;
        return static_cast<int>(result);
    }

    __declspec(dllexport) int __cdecl EXU_GetPlayerSteam64(std::uint16_t id, std::uint64_t* value) noexcept
    {
        if (!value) return 0;
        return ExtraUtilities::Lua::Steam::TryGetPlayerSteam64(id, *value) ? 1 : 0;
    }

    __declspec(dllexport) const char* EXU_GetVersion()
    {
        return ExtraUtilities::version.c_str();
    }

    __declspec(dllexport) lua_State* EXU_GetLuaState()
    {
        return ExtraUtilities::Lua::state.Get();
    }

    __declspec(dllexport) std::uint64_t EXU_GetLuaStateGeneration()
    {
        return ExtraUtilities::Lua::state.Generation();
    }

    __declspec(dllexport) std::uint32_t EXU_SetMultiplayerNickname(const char* nickname)
    {
        // EXU deliberately owns no BZRNet pointers, process addresses, or
        // native string ABI. The optional winmm.dll export is the entire seam.
        return static_cast<std::uint32_t>(
            ExtraUtilities::OpenShimBridge::SetBzrNetNickname(nickname));
    }
}
