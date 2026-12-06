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

#pragma once

#include "bzr.h"
#include "Scanner.h"

#include <lua.hpp>
#include <string>
#include <vector>

namespace ExtraUtilities::Lua::GameObject
{
	// Drops the material handles cached during the mission; Ogre may remove or
	// reload those materials before the next one.
	void ClearMaterialCache() noexcept;
	void ResetObjectSurfaceRaycast() noexcept;
	// Restores tinted objects and forgets all unit tints (mission end).
	void ResetUnitTints() noexcept;
	int RaycastObjectSurface(lua_State* L);
	int RaycastTerrain(lua_State* L);
	int HasLineOfSight(lua_State* L);
	int ComputeFiringSolution(lua_State* L);

	struct EntityAnimationInfo
	{
		bool enabled = false;
		bool loop = false;
		float weight = 0.0f;
		float timePosition = 0.0f;
		float length = 0.0f;
	};

	struct EntityAnimationSnapshot
	{
		std::string name;
		EntityAnimationInfo info{};
	};

	// Entity-level animation bridge shared by handle targets and OpenShim-owned
	// runtime targets. Each operation is SEH guarded and stores no Ogre pointer.
	void* ResolveAnimationEntity(BZR::handle handle);
	// The object's cockpit Entity (render bridge +0xC0), validated as a live
	// renderable Entity distinct from the main one. Null when absent (not in
	// cockpit view, no renderer yet, runtime gate closed). Never cached.
	void* ResolveCockpitEntity(BZR::handle handle);
	bool HasAnimation(void* entity, const std::string& name);
	bool GetAnimationInfo(void* entity, const std::string& name, EntityAnimationInfo& outInfo);
	bool GetAnimationInventory(void* entity, std::vector<EntityAnimationSnapshot>& outInventory);
	bool SetAnimationEnabled(void* entity, const std::string& name, bool enabled);
	bool SetAnimationLoop(void* entity, const std::string& name, bool loop);
	bool SetAnimationWeight(void* entity, const std::string& name, float weight);
	bool SetAnimationTime(void* entity, const std::string& name, float timePosition);

	int SetAsUser(lua_State* L);

	int IsCommTowerPowered(lua_State* L);
	int IsGunTowerPowered(lua_State* L);
	int IsPowered(lua_State* L);
	int TogglePower(lua_State* L);
	int SetUnitAggression(lua_State* L);
	int GetUnitAggression(lua_State* L);
	int ClearUnitAggression(lua_State* L);
	int IsObjectiveOn(lua_State* L);

	int GetHandle(lua_State* L);
	int GetEntityVisible(lua_State* L);
	int GetEntityCastShadows(lua_State* L);
	int GetEntityRenderingDistance(lua_State* L);
	int GetEntityVisibilityFlags(lua_State* L);
	int GetEntityQueryFlags(lua_State* L);
	int GetEntityRenderQueueGroup(lua_State* L);
	int SetEntityVisible(lua_State* L);
	int SetEntityCastShadows(lua_State* L);
	int SetEntityRenderingDistance(lua_State* L);
	int SetEntityVisibilityFlags(lua_State* L);
	int SetEntityQueryFlags(lua_State* L);
	int SetEntityRenderQueueGroup(lua_State* L);
	int SetSubEntityVisible(lua_State* L);
	int SetSubEntityRenderQueueGroup(lua_State* L);
	int GetSubEntityRenderQueueGroup(lua_State* L);
	int GetSubEntityCount(lua_State* L);
	int GetSubEntityMaterial(lua_State* L);
	int SetSubEntityMaterial(lua_State* L);
	int SetEntityMaterial(lua_State* L);
	int GetNumSubEntities(lua_State* L);
	int GetMaterialName(lua_State* L);
	int SetMaterialName(lua_State* L);
	int MaterialExists(lua_State* L);
	int CloneMaterial(lua_State* L);
	int SetMaterialTexture(lua_State* L);
	int SetMaterialTextureScroll(lua_State* L);
	int SetMaterialTextureScale(lua_State* L);
	int SetMaterialTextureWindow(lua_State* L);
	int SetMaterialTextureRotate(lua_State* L);
	int SetMaterialTextureScrollAnimation(lua_State* L);
	int SetMaterialTextureRotateAnimation(lua_State* L);
	int GetTerrainMaterialName(lua_State* L);
	int SetTerrainTextureSet(lua_State* L);
	int GetMaterialPassColors(lua_State* L);
	int SetMaterialPassColors(lua_State* L);
	int SetMaterialShaderVector(lua_State* L);
	int SetUnitTint(lua_State* L);
	int ClearUnitTint(lua_State* L);
	int SetTeamColor(lua_State* L);
	int ClearTeamColor(lua_State* L);
	int EntityLocalPoint(lua_State* L);
	int GetTargetTransform(lua_State* L);
    int CloneSurfaceMaterial(lua_State* L);
    int ReleaseSurfaceMaterial(lua_State* L);
    int SetSurfaceTexture(lua_State* L);
    int SetMaterialTextureAlias(lua_State* L);
    int SetSurfaceFragmentProgram(lua_State* L);
    int SetReactiveChunksEnabled(lua_State* L);
    int SetSurfaceMaterial(lua_State* L);
    int GetWeaponMuzzlePosition(lua_State* L);
    int GetHardpointTransform(lua_State* L);
    int GetBoneTransform(lua_State* L);

	int SetHeadlightDiffuse(lua_State* L);
	int SetHeadlightSpecular(lua_State* L);
	int SetHeadlightRange(lua_State* L);
	int SetHeadlightVisible(lua_State* L);
	int GetLightPowerScale(lua_State* L);
	int SetLightPowerScale(lua_State* L);
	int GetLightPosition(lua_State* L);
	int SetLightPosition(lua_State* L);
	int GetLightDirection(lua_State* L);
	int SetLightDirection(lua_State* L);
	int SetLightAttenuation(lua_State* L);

	int HasEntityAnimation(lua_State* L);
	int GetEntityAnimationInfo(lua_State* L);
	int SetEntityAnimationEnabled(lua_State* L);
	int SetEntityAnimationLoop(lua_State* L);
	int SetEntityAnimationWeight(lua_State* L);
	int SetEntityAnimationTime(lua_State* L);

	int GetMass(lua_State* L);
	int SetMass(lua_State* L);

	int GetObj(lua_State* L);
	int GetConstructionRigSelectionInfo(lua_State* L);
	int GetSelectedWeaponMask(lua_State* L);
	int GetWeaponSelectionInfo(lua_State* L);
	int GetAiProcess(lua_State* L);
	int GetAiProcessTypeName(lua_State* L);
	int GetAiProcessInfo(lua_State* L);
	int GetAiProcessState(lua_State* L);
	int GetAiTaskInfo(lua_State* L);
	int GetAiTaskFieldScan(lua_State* L);
	int GetAiTaskState(lua_State* L);
	int GetAiState(lua_State* L);
	int GetAiPath(lua_State* L);
	int GetPathCell(lua_State* L);
	int GetPathRegion(lua_State* L);
	int IsPathReachable(lua_State* L);
	int FindPath(lua_State* L);
	int GetAiGridCell(lua_State* L);
	int SetAiTaskState(lua_State* L);
	int GetAiRecycleTaskState(lua_State* L);

	int GetRadarPeriod(lua_State* L);
	int SetRadarPeriod(lua_State* L);
	int GetRadarRange(lua_State* L);
	int SetRadarRange(lua_State* L);

	int GetVelocJam(lua_State* L);
	int SetVelocJam(lua_State* L);
}
