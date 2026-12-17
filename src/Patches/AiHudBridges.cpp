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

#include "AiHudBridges.h"

#include "About.h"
#include "LuaHelpers.h"
#include "OpenShimBridge.h"
#include "Util/Logging.h"
#include "Util/VersionHash.h"
#include "bzr.h"

#include <Windows.h>
#include <cstdint>

namespace ExtraUtilities::Lua::Patches
{
	namespace
	{
		using OpenShimSetUnderAttackAlertModeFn = BOOL(WINAPI*)(int);
		using OpenShimSetTargetReticlePopupModeFn = BOOL(WINAPI*)(int);
		using OpenShimSetBomberAiRangeEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimSetLegacyTankAiEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimSetLegacyTankAiModeFn = BOOL(WINAPI*)(int);
		using OpenShimSetAiFollowEngageEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimSetAiDefendRefreshEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimSetAiHoldFn = BOOL(WINAPI*)(int, BOOL);
		using OpenShimSetHowitzerVolleyEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimSetWeaponMaskCarrierBiasEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetAiOdfGameplayTuningEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetAiUnitTuningFn = BOOL(WINAPI*)(void*, float, float, float);
        using OpenShimSetAiUnitTuningV2Fn = BOOL(WINAPI*)(void*, float, float, float,
                                                          float, float, float, BOOL);
        using OpenShimSetAiUnitTuningV3Fn = BOOL(WINAPI*)(void*, float, float, float,
                                                          float, float, float, BOOL,
                                                          float, float);
        using OpenShimClearAiUnitTuningFn = BOOL(WINAPI*)(void*);
        using OpenShimClearAllAiUnitTuningFn = BOOL(WINAPI*)();
        using OpenShimSetTurretAimPitchEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetRallyPointsAllowedInNetworkFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetCoopProductionSharingAllowedInNetworkFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetAiStrandedCreditAllowedInNetworkFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetDepotMultiUnitServiceNetworkEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetTechBuildingNetworkEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetMruNetworkEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimPollMruDeployChangeFn = BOOL(WINAPI*)(DWORD*, BOOL*);
        using OpenShimSetMruRemoteDeployedFn = int(WINAPI*)(DWORD, BOOL);
        using OpenShimGetLocalMruDeployStatesFn = int(WINAPI*)(DWORD*, int*, int);
        using OpenShimHoldRemotePoseFn = BOOL(WINAPI*)(DWORD, const double*, const float*);
        using OpenShimSetCraftPaintFn = BOOL(WINAPI*)(DWORD, const char*);
        using OpenShimGetLocalCraftPaintFn = BOOL(WINAPI*)(DWORD*, char*, DWORD);
        using OpenShimSetAttackRevealEnabledFn = BOOL(WINAPI*)(BOOL);
        using OpenShimSetJumpSnipeCrouchEnabledFn = BOOL(WINAPI*)(BOOL);
		using OpenShimResetMissionHookOverridesFn = BOOL(WINAPI*)();

		OpenShimSetUnderAttackAlertModeFn ResolveUnderAttackAlertBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetUnderAttackAlertModeFn> bridge{
				"OpenShimSetUnderAttackAlertMode",
				"[EXU::UnitVo] OpenShim under-attack alert bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetTargetReticlePopupModeFn ResolveTargetReticlePopupBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetTargetReticlePopupModeFn> bridge{
				"OpenShimSetTargetReticlePopupMode",
				"[EXU::UnitVo] OpenShim target reticle popup bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetBomberAiRangeEnabledFn ResolveBomberAiRangeBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetBomberAiRangeEnabledFn> bridge{
				"OpenShimSetBomberAiRangeEnabled",
				"[EXU::UnitVo] OpenShim bomber AI range bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetLegacyTankAiEnabledFn ResolveLegacyTankAiBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetLegacyTankAiEnabledFn> bridge{
				"OpenShimSetLegacyTankAiEnabled",
				"[EXU::UnitVo] OpenShim legacy tank AI bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetLegacyTankAiModeFn ResolveLegacyTankAiModeBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetLegacyTankAiModeFn> bridge{
				"OpenShimSetLegacyTankAiMode",
				"[EXU::UnitVo] OpenShim legacy tank AI mode bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetAiFollowEngageEnabledFn ResolveAiFollowEngageBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetAiFollowEngageEnabledFn> bridge{
				"OpenShimSetAiFollowEngageEnabled",
				"[EXU::UnitVo] OpenShim AI follow engage bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetAiDefendRefreshEnabledFn ResolveAiDefendRefreshBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetAiDefendRefreshEnabledFn> bridge{
				"OpenShimSetAiDefendRefreshEnabled",
				"[EXU::UnitVo] OpenShim AI defend refresh bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetAiHoldFn ResolveAiHoldBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetAiHoldFn> bridge{
				"OpenShimSetAiHold",
				"[EXU::UnitVo] OpenShim AI hold bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetHowitzerVolleyEnabledFn ResolveHowitzerVolleyBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetHowitzerVolleyEnabledFn> bridge{
				"OpenShimSetHowitzerVolleyEnabled",
				"[EXU::UnitVo] OpenShim howitzer volley bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetWeaponMaskCarrierBiasEnabledFn ResolveWeaponMaskCarrierBiasBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetWeaponMaskCarrierBiasEnabledFn> bridge{
				"OpenShimSetWeaponMaskCarrierBiasEnabled",
				"[EXU::UnitVo] OpenShim weapon-mask carrier bias bridge unavailable" };
			return bridge.Get();
		}

        OpenShimSetAiOdfGameplayTuningEnabledFn ResolveAiOdfGameplayTuningBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAiOdfGameplayTuningEnabledFn> bridge{
                "OpenShimSetAiOdfGameplayTuningEnabled",
                "[EXU::UnitVo] OpenShim AI ODF gameplay tuning bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetAiUnitTuningFn ResolveAiUnitTuningSetBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAiUnitTuningFn> bridge{
                "OpenShimSetAiUnitTuning",
                "[EXU::UnitVo] OpenShim per-unit AI tuning bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetAiUnitTuningV2Fn ResolveAiUnitTuningSetV2Bridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAiUnitTuningV2Fn> bridge{
                "OpenShimSetAiUnitTuningV2" };
            return bridge.Get();
        }

        OpenShimSetAiUnitTuningV3Fn ResolveAiUnitTuningSetV3Bridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAiUnitTuningV3Fn> bridge{
                "OpenShimSetAiUnitTuningV3" };
            return bridge.Get();
        }

        OpenShimClearAiUnitTuningFn ResolveAiUnitTuningClearBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimClearAiUnitTuningFn> bridge{
                "OpenShimClearAiUnitTuning",
                "[EXU::UnitVo] OpenShim per-unit AI tuning clear bridge unavailable" };
            return bridge.Get();
        }

        OpenShimClearAllAiUnitTuningFn ResolveAiUnitTuningClearAllBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimClearAllAiUnitTuningFn> bridge{
                "OpenShimClearAllAiUnitTuning",
                "[EXU::UnitVo] OpenShim per-unit AI tuning clear-all bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetTurretAimPitchEnabledFn ResolveTurretAimPitchBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetTurretAimPitchEnabledFn> bridge{
                "OpenShimSetTurretAimPitchEnabled",
                "[EXU::UnitVo] OpenShim turret aim pitch bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetRallyPointsAllowedInNetworkFn ResolveRallyNetworkBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetRallyPointsAllowedInNetworkFn> bridge{
                "OpenShimSetRallyPointsAllowedInNetwork",
                "[EXU::UnitVo] OpenShim rally-point network opt-in bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetCoopProductionSharingAllowedInNetworkFn ResolveCoopProductionSharingNetworkBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetCoopProductionSharingAllowedInNetworkFn> bridge{
                "OpenShimSetCoopProductionSharingAllowedInNetwork",
                "[EXU::Coop] OpenShim co-op production-sharing bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetAiStrandedCreditAllowedInNetworkFn ResolveAiStrandedCreditNetworkBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAiStrandedCreditAllowedInNetworkFn> bridge{
                "OpenShimSetAiStrandedCreditAllowedInNetwork",
                "[EXU::UnitVo] OpenShim AI stranded-credit network opt-in bridge unavailable" };
            return bridge.Get();
        }

        using OpenShimQueryBoolFn = BOOL(WINAPI*)();

        OpenShimQueryBoolFn ResolveAllPeersMatchBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimQueryBoolFn> bridge{
                "OpenShimAllPeersMatch",
                "[EXU::UnitVo] OpenShim all-peers-match query unavailable" };
            return bridge.Get();
        }

        OpenShimQueryBoolFn ResolveMpGateLiftBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimQueryBoolFn> bridge{
                "OpenShimMpGateLiftActive",
                "[EXU::UnitVo] OpenShim MP gate-lift query unavailable" };
            return bridge.Get();
        }

        using OpenShimSetCompanionVersionHashFn = BOOL(WINAPI*)(DWORD hash);

        // OpenShim builds before #1320 have neither export: the EXU match is
        // then unknown (nil in Lua), never a guess.
        OpenShimSetCompanionVersionHashFn ResolveCompanionVersionSetBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetCompanionVersionHashFn> bridge{
                "OpenShimSetCompanionVersionHash",
                "[EXU] OpenShim companion version handshake unavailable (older OpenShim); exu.AllPeersMatchExu returns nil" };
            return bridge.Get();
        }

        OpenShimQueryBoolFn ResolveAllPeersMatchCompanionBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimQueryBoolFn> bridge{
                "OpenShimAllPeersMatchCompanion" };
            return bridge.Get();
        }

        OpenShimSetMruNetworkEnabledFn ResolveMruNetworkBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetMruNetworkEnabledFn> bridge{
                "OpenShimSetMruNetworkEnabled",
                "[EXU::UnitVo] OpenShim MRU network opt-in bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetDepotMultiUnitServiceNetworkEnabledFn ResolveDepotMultiServiceBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetDepotMultiUnitServiceNetworkEnabledFn> bridge{
                "OpenShimSetDepotMultiUnitServiceNetworkEnabled",
                "[EXU::UnitVo] OpenShim depot multi-unit service bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetTechBuildingNetworkEnabledFn ResolveTechBuildingBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetTechBuildingNetworkEnabledFn> bridge{
                "OpenShimSetTechBuildingNetworkEnabled",
                "[EXU::UnitVo] OpenShim tech building network opt-in bridge unavailable" };
            return bridge.Get();
        }

        OpenShimPollMruDeployChangeFn ResolveMruPollBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimPollMruDeployChangeFn> bridge{
                "OpenShimPollMruDeployChange",
                "[EXU::UnitVo] OpenShim MRU deploy poll bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetMruRemoteDeployedFn ResolveMruSetDeployedBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetMruRemoteDeployedFn> bridge{
                "OpenShimSetMruRemoteDeployed",
                "[EXU::UnitVo] OpenShim MRU deploy relay bridge unavailable" };
            return bridge.Get();
        }

        OpenShimGetLocalMruDeployStatesFn ResolveMruStatesBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimGetLocalMruDeployStatesFn> bridge{
                "OpenShimGetLocalMruDeployStates",
                "[EXU::UnitVo] OpenShim MRU deploy states bridge unavailable" };
            return bridge.Get();
        }

        OpenShimHoldRemotePoseFn ResolveHoldRemotePoseBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimHoldRemotePoseFn> bridge{
                "OpenShimHoldRemotePose",
                "[EXU::UnitVo] OpenShim remote pose hold bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetCraftPaintFn ResolveSetCraftPaintBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetCraftPaintFn> bridge{
                "OpenShimSetCraftPaint",
                "[EXU::UnitVo] OpenShim craft paint bridge unavailable" };
            return bridge.Get();
        }

        OpenShimGetLocalCraftPaintFn ResolveLocalCraftPaintBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimGetLocalCraftPaintFn> bridge{
                "OpenShimGetLocalCraftPaint",
                "[EXU::UnitVo] OpenShim local craft paint bridge unavailable" };
            return bridge.Get();
        }

        void PushMruHandle(lua_State* L, DWORD handle)
        {
            lua_pushlightuserdata(L, reinterpret_cast<void*>(static_cast<uintptr_t>(handle)));
        }

        OpenShimSetAttackRevealEnabledFn ResolveAttackRevealBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetAttackRevealEnabledFn> bridge{
                "OpenShimSetAttackRevealEnabled",
                "[EXU::UnitVo] OpenShim attack reveal bridge unavailable" };
            return bridge.Get();
        }

        OpenShimSetJumpSnipeCrouchEnabledFn ResolveJumpSnipeCrouchBridge()
        {
            static constinit OpenShimBridge::CachedExport<OpenShimSetJumpSnipeCrouchEnabledFn> bridge{
                "OpenShimSetJumpSnipeCrouchEnabled",
                "[EXU::UnitVo] OpenShim jump-snipe crouch bridge unavailable" };
            return bridge.Get();
        }

		OpenShimResetMissionHookOverridesFn ResolveMissionHookResetBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimResetMissionHookOverridesFn> bridge{
				"OpenShimResetMissionHookOverrides",
				"[EXU::UnitVo] OpenShim mission-hook reset bridge unavailable" };
			return bridge.Get();
		}
	}

	int SetUnderAttackAlertMode(lua_State* L)
	{
		lua_Integer requested = luaL_checkinteger(L, 1);
		if (requested < 1 || requested > 3)
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: under-attack alert mode must be 1-3");
		}

		if (OpenShimSetUnderAttackAlertModeFn fn = ResolveUnderAttackAlertBridge())
		{
			lua_pushboolean(L, fn(static_cast<int>(requested)) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetTargetReticlePopupMode(lua_State* L)
	{
		lua_Integer requested = luaL_checkinteger(L, 1);
		if (requested < 1 || requested > 3)
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: target reticle popup mode must be 1-3");
		}

		if (OpenShimSetTargetReticlePopupModeFn fn = ResolveTargetReticlePopupBridge())
		{
			lua_pushboolean(L, fn(static_cast<int>(requested)) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetBomberAiRangeEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetBomberAiRangeEnabledFn fn = ResolveBomberAiRangeBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetLegacyTankAiEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetLegacyTankAiEnabledFn fn = ResolveLegacyTankAiBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetLegacyTankAiMode(lua_State* L)
	{
		lua_Integer requested = luaL_checkinteger(L, 1);
		if (requested < 0 || requested > 2)
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: legacy tank AI mode must be 0-2");
		}

		if (OpenShimSetLegacyTankAiModeFn fn = ResolveLegacyTankAiModeBridge())
		{
			lua_pushboolean(L, fn(static_cast<int>(requested)) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetFollowEngageEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetAiFollowEngageEnabledFn fn = ResolveAiFollowEngageBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetDefendRefreshEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetAiDefendRefreshEnabledFn fn = ResolveAiDefendRefreshBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetAiHold(lua_State* L)
	{
		const BZR::handle h = CheckHandle(L, 1);
		const BOOL requested = lua_toboolean(L, 2) ? TRUE : FALSE;
		if (OpenShimSetAiHoldFn fn = ResolveAiHoldBridge())
		{
			lua_pushboolean(L, fn(static_cast<int>(h), requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetHowitzerVolleyEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetHowitzerVolleyEnabledFn fn = ResolveHowitzerVolleyBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SetWeaponMaskCarrierBiasEnabled(lua_State* L)
	{
		const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
		if (OpenShimSetWeaponMaskCarrierBiasEnabledFn fn = ResolveWeaponMaskCarrierBiasBridge())
		{
			lua_pushboolean(L, fn(requested) ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

    int SetAiOdfGameplayTuningEnabled(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetAiOdfGameplayTuningEnabledFn fn = ResolveAiOdfGameplayTuningBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    // exu.SetAiUnitTuning(handle, { engageRange = m, weaponRangeMin = m,
    //   retargetPeriod = s, kiteDesiredRange = m, kiteEnterRange = m,
    //   kiteExitRange = m, kitePreserveLos = bool })
    // Values act as per-unit floors applied by the OpenShim CalcRange/retarget hooks;
    // they win over ODF-level tuning. Omitted/nil keys are unset; an empty table clears.
    int SetAiUnitTuning(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);

        float engageRange = -1.0f;
        float weaponRangeMin = -1.0f;
        float retargetPeriod = -1.0f;
        float kiteDesiredRange = -1.0f;
        float kiteEnterRange = -1.0f;
        float kiteExitRange = -1.0f;
        BOOL kitePreserveLos = FALSE;
        float kiteStrafe = -1.0f;
        float kiteSwitchPeriod = -1.0f;

        if (!lua_isnoneornil(L, 2))
        {
            luaL_checktype(L, 2, LUA_TTABLE);

            lua_getfield(L, 2, "engageRange");
            if (lua_isnumber(L, -1))
            {
                engageRange = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "weaponRangeMin");
            if (lua_isnumber(L, -1))
            {
                weaponRangeMin = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "retargetPeriod");
            if (lua_isnumber(L, -1))
            {
                retargetPeriod = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kiteDesiredRange");
            if (lua_isnumber(L, -1))
            {
                kiteDesiredRange = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kiteEnterRange");
            if (lua_isnumber(L, -1))
            {
                kiteEnterRange = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kiteExitRange");
            if (lua_isnumber(L, -1))
            {
                kiteExitRange = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kitePreserveLos");
            if (lua_isboolean(L, -1))
            {
                kitePreserveLos = lua_toboolean(L, -1) ? TRUE : FALSE;
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kiteStrafe");
            if (lua_isnumber(L, -1))
            {
                kiteStrafe = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);

            lua_getfield(L, 2, "kiteSwitchPeriod");
            if (lua_isnumber(L, -1))
            {
                kiteSwitchPeriod = static_cast<float>(lua_tonumber(L, -1));
            }
            lua_pop(L, 1);
        }

        OpenShimSetAiUnitTuningV3Fn fnV3 = ResolveAiUnitTuningSetV3Bridge();
        OpenShimSetAiUnitTuningV2Fn fnV2 = ResolveAiUnitTuningSetV2Bridge();
        OpenShimSetAiUnitTuningFn fn = ResolveAiUnitTuningSetBridge();
        const bool requestedKite = kiteDesiredRange > 0.0f ||
                                   kiteEnterRange > 0.0f ||
                                   kiteExitRange > 0.0f;
        const bool requestedStrafe = kiteStrafe > 0.0f || kiteSwitchPeriod > 0.0f;
        if (!fnV3 && requestedStrafe)
        {
            lua_pushboolean(L, 0);
            return 1;
        }
        if (!fnV3 && !fnV2 && (!fn || requestedKite))
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        BZR::GameObject* obj = BZR::GameObject::GetObj(h);
        if (obj == nullptr)
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        const BOOL ok = fnV3
            ? fnV3(obj,
                   engageRange,
                   weaponRangeMin,
                   retargetPeriod,
                   kiteDesiredRange,
                   kiteEnterRange,
                   kiteExitRange,
                   kitePreserveLos,
                   kiteStrafe,
                   kiteSwitchPeriod)
            : fnV2
            ? fnV2(obj,
                   engageRange,
                   weaponRangeMin,
                   retargetPeriod,
                   kiteDesiredRange,
                   kiteEnterRange,
                   kiteExitRange,
                   kitePreserveLos)
            : fn(obj, engageRange, weaponRangeMin, retargetPeriod);
        if (ok)
        {
            const bool hasEngage = engageRange > 0.0f;
            const bool hasWeaponMin = weaponRangeMin > 0.0f;
            const bool hasRetarget = retargetPeriod > 0.0f;
            const bool hasKite = kiteDesiredRange > 0.0f &&
                                 kiteEnterRange > 0.0f &&
                                 kiteExitRange > kiteEnterRange &&
                                 kiteDesiredRange > kiteEnterRange &&
                                 kiteDesiredRange < kiteExitRange;
            if (hasEngage || hasWeaponMin || hasRetarget || hasKite)
            {
                Patch::AiUnitTuningMirror mirror = {};
                mirror.hasEngageRange = hasEngage;
                mirror.engageRange = hasEngage ? engageRange : 0.0f;
                mirror.hasWeaponRangeMin = hasWeaponMin;
                mirror.weaponRangeMin = hasWeaponMin ? weaponRangeMin : 0.0f;
                mirror.hasRetargetPeriod = hasRetarget;
                mirror.retargetPeriod = hasRetarget ? retargetPeriod : 0.0f;
                mirror.hasKiteRanges = hasKite;
                mirror.kiteDesiredRange = hasKite ? kiteDesiredRange : 0.0f;
                mirror.kiteEnterRange = hasKite ? kiteEnterRange : 0.0f;
                mirror.kiteExitRange = hasKite ? kiteExitRange : 0.0f;
                mirror.kitePreserveLos = hasKite && kitePreserveLos != FALSE;
                mirror.kiteStrafe = hasKite && kiteStrafe > 0.0f ? kiteStrafe : 0.0f;
                mirror.kiteSwitchPeriod = hasKite && kiteSwitchPeriod > 0.0f ? kiteSwitchPeriod : 0.0f;
                Patch::aiUnitTuning[static_cast<uint32_t>(h)] = mirror;
            }
            else
            {
                Patch::aiUnitTuning.erase(static_cast<uint32_t>(h));
            }
        }
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    }

    int GetAiUnitTuning(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);
        const auto it = Patch::aiUnitTuning.find(static_cast<uint32_t>(h));
        if (it == Patch::aiUnitTuning.end())
        {
            lua_pushnil(L);
            return 1;
        }

        lua_createtable(L, 0, 9);
        if (it->second.hasEngageRange)
        {
            lua_pushnumber(L, it->second.engageRange);
            lua_setfield(L, -2, "engageRange");
        }
        if (it->second.hasWeaponRangeMin)
        {
            lua_pushnumber(L, it->second.weaponRangeMin);
            lua_setfield(L, -2, "weaponRangeMin");
        }
        if (it->second.hasRetargetPeriod)
        {
            lua_pushnumber(L, it->second.retargetPeriod);
            lua_setfield(L, -2, "retargetPeriod");
        }
        if (it->second.hasKiteRanges)
        {
            lua_pushnumber(L, it->second.kiteDesiredRange);
            lua_setfield(L, -2, "kiteDesiredRange");
            lua_pushnumber(L, it->second.kiteEnterRange);
            lua_setfield(L, -2, "kiteEnterRange");
            lua_pushnumber(L, it->second.kiteExitRange);
            lua_setfield(L, -2, "kiteExitRange");
            lua_pushboolean(L, it->second.kitePreserveLos ? 1 : 0);
            lua_setfield(L, -2, "kitePreserveLos");
            if (it->second.kiteStrafe > 0.0f)
            {
                lua_pushnumber(L, it->second.kiteStrafe);
                lua_setfield(L, -2, "kiteStrafe");
            }
            if (it->second.kiteSwitchPeriod > 0.0f)
            {
                lua_pushnumber(L, it->second.kiteSwitchPeriod);
                lua_setfield(L, -2, "kiteSwitchPeriod");
            }
        }
        return 1;
    }

    int ClearAiUnitTuning(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);
        Patch::aiUnitTuning.erase(static_cast<uint32_t>(h));

        OpenShimClearAiUnitTuningFn fn = ResolveAiUnitTuningClearBridge();
        if (!fn)
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        BZR::GameObject* obj = BZR::GameObject::GetObj(h);
        if (obj == nullptr)
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        lua_pushboolean(L, fn(obj) ? 1 : 0);
        return 1;
    }

    int ClearAllAiUnitTuning(lua_State* L)
    {
        Patch::aiUnitTuning.clear();
        if (OpenShimClearAllAiUnitTuningFn fn = ResolveAiUnitTuningClearAllBridge())
        {
            lua_pushboolean(L, fn() ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    int SetTurretAimPitchEnabled(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetTurretAimPitchEnabledFn fn = ResolveTurretAimPitchBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    // Lets a co-op mission use producer rally points in a network game. OpenShim
    // clears the opt-in on every mission reset, and the player's setting still
    // decides. Returns false when OpenShim is missing or refuses.
    int AllowRallyPoints(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetRallyPointsAllowedInNetworkFn fn = ResolveRallyNetworkBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    int AllowCoopProductionSharing(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetCoopProductionSharingAllowedInNetworkFn fn = ResolveCoopProductionSharingNetworkBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    // Lets a co-op mission run OpenShim's AIStrandedCredit AI build-stall fix in
    // a network game. Every machine must call it (AI planning runs on each peer).
    // Once opted in, the mission decides (each player's [Fixes] AIStrandedCredit
    // is ignored in a network game). Each call restarts every team's stall clock;
    // OpenShim clears the opt-in on every mission reset. Returns false when
    // OpenShim is missing or refuses.
    int AllowAiStrandedCredit(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetAiStrandedCreditAllowedInNetworkFn fn = ResolveAiStrandedCreditNetworkBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    // Read-only: true only in a network game where every peer runs the same
    // OpenShim build. False when OpenShim is missing (older build).
    int OpenShimAllPeersMatch(lua_State* L)
    {
        OpenShimQueryBoolFn fn = ResolveAllPeersMatchBridge();
        lua_pushboolean(L, (fn && fn()) ? 1 : 0);
        return 1;
    }

    bool AnnounceExuVersionToOpenShim()
    {
        // Same string as exu.VERSION. Idempotent: OpenShim only re-announces
        // when the hash changes, so calling it on every library load is fine.
        static const std::uint32_t hash = VersionHash::Fnv1a(ExtraUtilities::version.c_str());
        OpenShimSetCompanionVersionHashFn fn = ResolveCompanionVersionSetBridge();
        return fn && fn(static_cast<DWORD>(hash));
    }

    // Read-only: true in a network game where every remote player announced
    // the same EXU version as this one, false otherwise, nil when OpenShim
    // has no companion handshake (older build or not loaded).
    int AllPeersMatchExu(lua_State* L)
    {
        OpenShimQueryBoolFn query = ResolveAllPeersMatchCompanionBridge();
        if (!query || !AnnounceExuVersionToOpenShim())
        {
            lua_pushnil(L);
            return 1;
        }
        lua_pushboolean(L, query() ? 1 : 0);
        return 1;
    }

    // Read-only: true while the host-announced OpenShim MP gate lift is active.
    // False when OpenShim is missing (older build).
    int OpenShimMpGateLiftActive(lua_State* L)
    {
        OpenShimQueryBoolFn fn = ResolveMpGateLiftBridge();
        lua_pushboolean(L, (fn && fn()) ? 1 : 0);
        return 1;
    }

    // Lets the MRU class run in this network-game mission (co-op). Every
    // machine must opt in. OpenShim clears it on every mission reset.
    // Returns false when OpenShim is missing or refuses.
    int SetMruNetworkEnabled(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetMruNetworkEnabledFn fn = ResolveMruNetworkBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    int AllowDepotMultiUnitService(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetDepotMultiUnitServiceNetworkEnabledFn fn = ResolveDepotMultiServiceBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    int SetTechBuildingNetworkEnabled(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetTechBuildingNetworkEnabledFn fn = ResolveTechBuildingBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    // Next deploy change of this machine's own MRUs: handle, deployed; or nil.
    int PollMruDeployChange(lua_State* L)
    {
        if (OpenShimPollMruDeployChangeFn fn = ResolveMruPollBridge())
        {
            DWORD handle = 0;
            BOOL deployed = FALSE;
            if (fn(&handle, &deployed))
            {
                PushMruHandle(L, handle);
                lua_pushboolean(L, deployed ? 1 : 0);
                return 2;
            }
        }

        lua_pushnil(L);
        return 1;
    }

    // Applies an owner's relayed deploy state to the local copy of its MRU.
    // 1 changed, 0 unchanged, -1 not resolved (retry a bounded number of
    // times), -2 refused or OpenShim missing.
    int SetMruDeployed(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);
        const BOOL requested = lua_toboolean(L, 2) ? TRUE : FALSE;
        if (OpenShimSetMruRemoteDeployedFn fn = ResolveMruSetDeployedBridge())
        {
            lua_pushinteger(L, fn(static_cast<DWORD>(h), requested));
            return 1;
        }

        lua_pushinteger(L, -2);
        return 1;
    }

    // This machine's own MRUs: { { handle = h, deployed = bool }, ... }.
    int GetMruDeployStates(lua_State* L)
    {
        constexpr int kCapacity = 64;
        DWORD handles[kCapacity] = {};
        int deployed[kCapacity] = {};
        int count = 0;
        if (OpenShimGetLocalMruDeployStatesFn fn = ResolveMruStatesBridge())
            count = fn(handles, deployed, kCapacity);
        if (count < 0)
            count = 0;
        if (count > kCapacity)
            count = kCapacity;

        lua_createtable(L, count, 0);
        for (int i = 0; i < count; ++i)
        {
            lua_createtable(L, 0, 2);
            PushMruHandle(L, handles[i]);
            lua_setfield(L, -2, "handle");
            lua_pushboolean(L, deployed[i] ? 1 : 0);
            lua_setfield(L, -2, "deployed");
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    }

    // Holds another machine's (remote) object at `matrix` through this frame
    // and the next; call it every frame to keep holding. OpenShim refuses
    // outside a network game and for an object this machine owns. Returns
    // false then, for a dead handle, or when OpenShim lacks the export.
    // OpenShim resolves the handle itself and re-checks it every frame.
    int HoldRemotePose(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);
        const BZR::MAT_3D m = CheckMatrix(L, 2);
        OpenShimHoldRemotePoseFn fn = ResolveHoldRemotePoseBridge();
        if (!fn)
        {
            lua_pushboolean(L, 0);
            return 1;
        }

        const double pos[3] = { m.posit_x, m.posit_y, m.posit_z };
        const float rot[9] = { m.right_x, m.right_y, m.right_z, m.up_x, m.up_y, m.up_z,
                               m.front_x, m.front_y, m.front_z };
        lua_pushboolean(L, fn(static_cast<DWORD>(h), pos, rot) ? 1 : 0);
        return 1;
    }

    // Co-op map: shows a paint (an OpenShim paint name) on a craft on this
    // machine only; nil or "stock" gives the craft its own material back.
    // OpenShim re-resolves the handle every frame. False outside a co-op map,
    // for a paint it does not know, or when OpenShim lacks the export.
    int SetCraftPaint(lua_State* L)
    {
        const BZR::handle h = CheckHandle(L, 1);
        const char* const paint = luaL_optstring(L, 2, nullptr);
        OpenShimSetCraftPaintFn fn = ResolveSetCraftPaintBridge();
        lua_pushboolean(L, fn && fn(static_cast<DWORD>(h), paint) ? 1 : 0);
        return 1;
    }

    // Co-op map: the craft the local player is in and the paint they chose for
    // it ("stock" when none); nil while there is no answer.
    int GetLocalCraftPaint(lua_State* L)
    {
        DWORD handle = 0;
        char paint[64] = {};
        OpenShimGetLocalCraftPaintFn fn = ResolveLocalCraftPaintBridge();
        if (!fn || !fn(&handle, paint, sizeof(paint)))
        {
            lua_pushnil(L);
            return 1;
        }
        PushMruHandle(L, handle);
        lua_pushstring(L, paint);
        return 2;
    }

    int SetAttackRevealEnabled(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetAttackRevealEnabledFn fn = ResolveAttackRevealBridge())
        {
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    int SetJumpSnipeCrouch(lua_State* L)
    {
        const BOOL requested = lua_toboolean(L, 1) ? TRUE : FALSE;
        if (OpenShimSetJumpSnipeCrouchEnabledFn fn = ResolveJumpSnipeCrouchBridge())
        {
            // Returns the effective state; false means the shim suppressed it
            // (e.g. multiplayer, or the patch site did not match this build).
            lua_pushboolean(L, fn(requested) ? 1 : 0);
            return 1;
        }

        lua_pushboolean(L, 0);
        return 1;
    }

    void ApplyJumpSnipeCrouchDefault()
    {
        if (OpenShimSetJumpSnipeCrouchEnabledFn fn = ResolveJumpSnipeCrouchBridge())
        {
            fn(TRUE);
        }
    }

	int ResetMissionHookOverrides(lua_State* L)
	{
		UNREFERENCED_PARAMETER(L);
		if (OpenShimResetMissionHookOverridesFn fn = ResolveMissionHookResetBridge())
		{
			lua_pushboolean(L, fn() ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	void ResetOpenShimMissionOverrides()
	{
		// The shim-side reset also clears its per-unit AI tuning map.
		Patch::aiUnitTuning.clear();
		if (OpenShimResetMissionHookOverridesFn fn = ResolveMissionHookResetBridge())
		{
			fn();
		}
	}
}
