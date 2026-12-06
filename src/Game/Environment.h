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
#include "Ogre/Ogre.h"
#include "InlinePatch.h"
#include "Scanner.h"
#include "Util/EngineAddresses.generated.h"

#include <lua.hpp>

namespace ExtraUtilities::Lua::Environment
{
	inline Scanner gravity(BZR::Environment::gravityVector);

	int GetFog(lua_State* L);
	int SetFog(lua_State* L);

	int GetGravity(lua_State* L);
	int SetGravity(lua_State* L);

	int GetSunAmbient(lua_State* L);
	int SetSunAmbient(lua_State* L);
	int GetAmbientLight(lua_State* L);
	int SetAmbientLight(lua_State* L);

	int GetSunDiffuse(lua_State* L);
	int SetSunDiffuse(lua_State* L);

	int GetSunSpecular(lua_State* L);
	int SetSunSpecular(lua_State* L);

	int GetSunDirection(lua_State* L);
	int SetSunDirection(lua_State* L);
	int SetOgreSunDirection(lua_State* L);

	int SetTimeOfDay(lua_State* L);

	int GetSunPowerScale(lua_State* L);
	int SetSunPowerScale(lua_State* L);

	int GetSunShadowFarDistance(lua_State* L);
	int SetSunShadowFarDistance(lua_State* L);

	int GetSkyBoxParams(lua_State* L);
	int GetSkyDomeParams(lua_State* L);
	int GetSkyPlaneParams(lua_State* L);
	int GetSkyBoxEnabled(lua_State* L);
	int SetSkyBoxEnabled(lua_State* L);
	int SetSkyBox(lua_State* L);
	int GetSkyDomeEnabled(lua_State* L);
	int SetSkyDomeEnabled(lua_State* L);
	int SetSkyDome(lua_State* L);
	int GetSkyPlaneEnabled(lua_State* L);
	int SetSkyPlaneEnabled(lua_State* L);
	int SetSkyPlane(lua_State* L);

	// The colour the engine clears the game viewports to every frame (the
	// TRN fog colour); see EnvironmentSky.cpp.
	int GetSkyClearColor(lua_State* L);
	int SetSkyClearColor(lua_State* L);
	int ResetSkyClearColor(lua_State* L);
	// Puts back the TRN value if a script override is still in place.
	void RestoreSkyClearColor() noexcept;
	// Switches off the Ogre skies a script turned on, before the mission
	// teardown frees their entities.
	void DisableScriptSkies() noexcept;
	int HasParticleSystem(lua_State* L);
	int ParseResourceScript(lua_State* L);
	int HasParticleTemplate(lua_State* L);
	int CreateParticleSystem(lua_State* L);
	int DestroyParticleSystem(lua_State* L);
	int SetParticleSystemPosition(lua_State* L);
	int SetParticleSystemDirection(lua_State* L);
	int SetParticleSystemEmitting(lua_State* L);
	int SetParticleSystemVisible(lua_State* L);
	int SetParticleSystemSpeedFactor(lua_State* L);
	int SetParticleSystemKeepLocalSpace(lua_State* L);
	int SetParticleSystemMaterial(lua_State* L);
	int SetParticleSystemRenderQueueGroup(lua_State* L);
	int SetParticleSystemParticleQuota(lua_State* L);
	int SetParticleSystemDefaultDimensions(lua_State* L);
	int SetParticleSystemNonVisibleUpdateTimeout(lua_State* L);
	// Attachment: the Ogre scene graph carries the transform so Lua does not
	// have to chase it per frame. Camera attachment degrades to a native
	// follower list when the engine's camera has no scene node of its own;
	// UpdateParticleFollowers is the one call per frame that drives those.
	int AttachParticleSystemToCamera(lua_State* L);
	int AttachParticleSystemToObject(lua_State* L);
	int AttachParticleSystemToBone(lua_State* L);
	int DetachParticleSystem(lua_State* L);
	int UpdateParticleFollowers(lua_State* L);
	int GetParticleSystemEmitterCount(lua_State* L);
	int GetParticleEmitterEmissionRate(lua_State* L);
	int SetParticleEmitterEnabled(lua_State* L);
	int SetParticleEmitterEmissionRate(lua_State* L);
	int SetParticleEmitterDirection(lua_State* L);
	int SetParticleEmitterPosition(lua_State* L);
	int SetParticleEmitterVelocity(lua_State* L);
	int SetParticleEmitterAngle(lua_State* L);
	int SetParticleEmitterTimeToLive(lua_State* L);
	int SetParticleEmitterColor(lua_State* L);

	// Environment hazards (EnvironmentHazards.cpp): stock lightning, lava
	// damage and the ColorFade glare overlay.
	int GetLightningBolts(lua_State* L);
	int GetLightningColor(lua_State* L);
	int SetLightningColor(lua_State* L);
	int GetLightningDistance(lua_State* L);
	int SetLightningDistance(lua_State* L);
	int GetLightningDuration(lua_State* L);
	int SetLightningDuration(lua_State* L);
	int GetLightningMaxDelay(lua_State* L);
	int SetLightningMaxDelay(lua_State* L);
	int GetLightningMinDelay(lua_State* L);
	int SetLightningMinDelay(lua_State* L);
	int GetLightningSound(lua_State* L);
	int SetLightningSound(lua_State* L);
	int StartLightning(lua_State* L);
	int StopLightning(lua_State* L);
	int FireLightning(lua_State* L);
	int StartLava(lua_State* L);
	int StopLava(lua_State* L);
	int SetLava(lua_State* L);
	int SetGlare(lua_State* L);
	// Per-mission hazard state; called from Shutdown.
	void ResetHazardState() noexcept;

	// Generic Ogre::StringInterface bridge. The typed setters above cover the
	// properties every emitter shares; these reach the type-specific ones
	// (Box "width", Ring "inner_width", Scaler "rate") that only exist in the
	// concrete emitter's or affector's own parameter dictionary.
	int GetParticleEmitterType(lua_State* L);
	int GetParticleEmitterParameterNames(lua_State* L);
	int GetParticleEmitterParameter(lua_State* L);
	int SetParticleEmitterParameter(lua_State* L);
	int GetParticleSystemAffectorCount(lua_State* L);
	int GetParticleAffectorType(lua_State* L);
	int GetParticleAffectorParameterNames(lua_State* L);
	int GetParticleAffectorParameter(lua_State* L);
	int SetParticleAffectorParameter(lua_State* L);
	int GetShowBoundingBoxes(lua_State* L);
	int SetShowBoundingBoxes(lua_State* L);
	int GetShowDebugShadows(lua_State* L);
	int SetShowDebugShadows(lua_State* L);
	int GetViewportShadowsEnabled(lua_State* L);
	int SetViewportShadowsEnabled(lua_State* L);
	int GetViewportOverlaysEnabled(lua_State* L);
	int SetViewportOverlaysEnabled(lua_State* L);
	int GetLightingMode(lua_State* L);
	int SetLightingMode(lua_State* L);
	int GetRetroLightingMode(lua_State* L);
	int SetRetroLightingMode(lua_State* L);
	int EnforceLightingMode(lua_State* L);
	// Canonical OpenShim render-profile API. Requests forward over the
	// optional winmm bridge; queries fail closed to "unknown"/false when the
	// shim is absent or predates the render-profile ABI.
	int RequestRenderProfile(lua_State* L);
	int GetRequestedRenderProfile(lua_State* L);
	int GetEffectiveRenderProfile(lua_State* L);
	int GetUserRenderProfile(lua_State* L);
	int SupportsRenderProfile(lua_State* L);
	int GetRenderCapabilities(lua_State* L);
	// Patches the exe's own Viewport::setMaterialScheme call sites so the
	// game's periodic scheme reasserts apply the user's chosen lighting mode
	// instead of fighting it. Install once after deferred patch activation.
	void InstallGameViewportSchemeHooks();
	int GetSceneVisibilityMask(lua_State* L);
	int SetSceneVisibilityMask(lua_State* L);

	int HasSkyBoxNode(lua_State* L);
	int HasSkyDomeNode(lua_State* L);
	int HasSkyPlaneNode(lua_State* L);

	Ogre::Color DefaultSunColor();

	// Destroys the particle systems EXU created in the current scene and
	// forgets per-mission state. Called when the Lua state closes.
	void Shutdown() noexcept;
}

namespace ExtraUtilities::Patch
{
	// The engine's SetFog wrapper (SceneManager::setFog(FOG_LINEAR, ...) plus
	// a cached clear colour). exu.SetFog stubs it out so a script's fog is not
	// overwritten; it is armed only by exu.SetFog.
	inline const uintptr_t& fogReset = EngineAddresses::Environment::FogReset;
	extern InlinePatch fogResetPatch;

	void TryInitializeOgre();

	// Drops the cached Ogre binding so the next TryInitializeOgre re-runs
	// against the incoming scene. Call once per mission Lua init: the scene
	// manager and terrain master light do not survive a mission change, and
	// the engine never calls SceneManager::clearScene, so nothing else
	// signals that the previous binding is stale.
	void ResetOgreInitialization();
}
