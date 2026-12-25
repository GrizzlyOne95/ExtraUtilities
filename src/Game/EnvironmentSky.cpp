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

#include "EnvironmentInternal.h"
#include "Util/PatternMatch.h"
#include "Util/AddressBytes.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "Util/SignatureResolver.h"

// Sky box, dome and plane: parameter reads, enable toggles, setters and
// their bindings.

namespace ExtraUtilities::Lua::Environment
{
	using SkyNodeGetter = void*(*)(void*);

	bool TryHasSkyNodeSeh(void* sceneManager, SkyNodeGetter getter, bool& outHasNode, const char* label)
	{
		__try
		{
			outHasNode = getter(sceneManager) != nullptr;
			return true;
		}
		__except (Seh::Filter(GetExceptionCode()))
		{
			LogEnvironmentFault("[EXU::Sky] %s node probe crashed sceneManager=%p code=0x%08X", label, sceneManager, GetExceptionCode());
			outHasNode = false;
			return false;
		}
	}

	bool TryHasSkyNode(void* sceneManager, SkyNodeGetter getter, bool& outHasNode, const char* label)
	{
		return Seh::CatchCpp("TryHasSkyNode", [&] { return TryHasSkyNodeSeh(sceneManager, getter, outHasNode, label); }, [&] { outHasNode = false; return false; });
	}

	bool TryGetSkyBoxGenParametersSeh(void* sceneManager, Ogre::SkyBoxGenParameters& outParams)
	{
		__try
		{
			return Ogre::GetSkyBoxGenParameters(sceneManager, outParams);
		}
		__except (Seh::Filter(GetExceptionCode()))
		{
			LogEnvironmentFault("[EXU::Sky] get skybox params crashed sceneManager=%p code=0x%08X", sceneManager, GetExceptionCode());
			return false;
		}
	}

	bool TryGetSkyBoxGenParameters(void* sceneManager, Ogre::SkyBoxGenParameters& outParams)
	{
		return Seh::CatchCpp("TryGetSkyBoxGenParameters", [&] { return TryGetSkyBoxGenParametersSeh(sceneManager, outParams); }, false);
	}

	bool TryGetSkyDomeGenParametersSeh(void* sceneManager, Ogre::SkyDomeGenParameters& outParams)
	{
		__try
		{
			return Ogre::GetSkyDomeGenParameters(sceneManager, outParams);
		}
		__except (Seh::Filter(GetExceptionCode()))
		{
			LogEnvironmentFault("[EXU::Sky] get skydome params crashed sceneManager=%p code=0x%08X", sceneManager, GetExceptionCode());
			return false;
		}
	}

	bool TryGetSkyDomeGenParameters(void* sceneManager, Ogre::SkyDomeGenParameters& outParams)
	{
		return Seh::CatchCpp("TryGetSkyDomeGenParameters", [&] { return TryGetSkyDomeGenParametersSeh(sceneManager, outParams); }, false);
	}

		bool TryGetSkyPlaneGenParametersSeh(void* sceneManager, Ogre::SkyPlaneGenParameters& outParams)
		{
			__try
			{
				return Ogre::GetSkyPlaneGenParameters(sceneManager, outParams);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault("[EXU::Sky] get skyplane params crashed sceneManager=%p code=0x%08X", sceneManager, GetExceptionCode());
				return false;
			}
		}

		bool TryGetSkyPlaneGenParameters(void* sceneManager, Ogre::SkyPlaneGenParameters& outParams)
		{
			return Seh::CatchCpp("TryGetSkyPlaneGenParameters", [&] { return TryGetSkyPlaneGenParametersSeh(sceneManager, outParams); }, false);
		}

		bool TryGetSkyEnabledSeh(void* sceneManager, IsSkyEnabledFn fn, bool& outEnabled, const char* label)
		{
			outEnabled = false;
			if (sceneManager == nullptr || fn == nullptr)
			{
				return false;
			}

			__try
			{
				outEnabled = fn(sceneManager);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault("[EXU::Sky] %s enabled probe crashed sceneManager=%p code=0x%08X", label, sceneManager, GetExceptionCode());
				return false;
			}
		}

		bool TryGetSkyEnabled(void* sceneManager, IsSkyEnabledFn fn, bool& outEnabled, const char* label)
		{
			return Seh::CatchCpp("TryGetSkyEnabled", [&] { return TryGetSkyEnabledSeh(sceneManager, fn, outEnabled, label); }, false);
		}

		bool TrySetSkyEnabledSeh(void* sceneManager, SetSkyEnabledFn fn, bool enabled, const char* label)
		{
			if (sceneManager == nullptr || fn == nullptr)
			{
				return false;
			}

			__try
			{
				fn(sceneManager, enabled);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault("[EXU::Sky] %s enabled setter crashed sceneManager=%p enabled=%d code=0x%08X", label, sceneManager, enabled ? 1 : 0, GetExceptionCode());
				return false;
			}
		}

		bool TrySetSkyEnabled(void* sceneManager, SetSkyEnabledFn fn, bool enabled, const char* label)
		{
			return Seh::CatchCpp("TrySetSkyEnabled", [&] { return TrySetSkyEnabledSeh(sceneManager, fn, enabled, label); }, false);
		}

		// Skies a script turned on. The mission teardown destroys every entity
		// (the sky meshes too) but leaves Ogre's sky flags set, so the next
		// frame renders freed entities unless we switch them off first.
		bool g_skyBoxEnabledByScript = false;
		bool g_skyDomeEnabledByScript = false;
		bool g_skyPlaneEnabledByScript = false;

		bool TrySetSkyBoxSeh(void* sceneManager, const std::string& materialName, float distance, bool drawFirst, const std::string& resourceGroup)
		{
			const auto fn = ResolveSetSkyBox();
			if (sceneManager == nullptr || fn == nullptr)
			{
				return false;
			}

			const OgreQuaternionValue identity{};
			__try
			{
				fn(sceneManager, true, materialName, distance, drawFirst, identity, resourceGroup);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault(
					"[EXU::Sky] setSkyBox crashed sceneManager=%p material=%s distance=%g drawFirst=%d group=%s code=0x%08X",
					sceneManager,
					materialName.c_str(),
					distance,
					drawFirst ? 1 : 0,
					resourceGroup.c_str(),
					GetExceptionCode());
				return false;
			}
		}

		bool TrySetSkyBox(void* sceneManager, const std::string& materialName, float distance, bool drawFirst, const std::string& resourceGroup)
		{
			return Seh::CatchCpp("TrySetSkyBox", [&] { return TrySetSkyBoxSeh(sceneManager, materialName, distance, drawFirst, resourceGroup); }, false);
		}

		bool TrySetSkyDomeSeh(
			void* sceneManager,
			const std::string& materialName,
			float curvature,
			float tiling,
			float distance,
			bool drawFirst,
			int xsegments,
			int ysegments,
			int ysegmentsKeep,
			const std::string& resourceGroup)
		{
			const auto fn = ResolveSetSkyDome();
			if (sceneManager == nullptr || fn == nullptr)
			{
				return false;
			}

			const OgreQuaternionValue identity{};
			__try
			{
				fn(sceneManager, true, materialName, curvature, tiling, distance, drawFirst, identity, xsegments, ysegments, ysegmentsKeep, resourceGroup);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault(
					"[EXU::Sky] setSkyDome crashed sceneManager=%p material=%s curvature=%g tiling=%g distance=%g drawFirst=%d group=%s code=0x%08X",
					sceneManager,
					materialName.c_str(),
					curvature,
					tiling,
					distance,
					drawFirst ? 1 : 0,
					resourceGroup.c_str(),
					GetExceptionCode());
				return false;
			}
		}

		bool TrySetSkyDome(
			void* sceneManager,
			const std::string& materialName,
			float curvature,
			float tiling,
			float distance,
			bool drawFirst,
			int xsegments,
			int ysegments,
			int ysegmentsKeep,
			const std::string& resourceGroup)
		{
			return Seh::CatchCpp("TrySetSkyDome", [&] { return TrySetSkyDomeSeh(sceneManager, materialName, curvature, tiling, distance, drawFirst, xsegments, ysegments, ysegmentsKeep, resourceGroup); }, false);
		}

		bool TrySetSkyPlaneSeh(
			void* sceneManager,
			const OgrePlaneValue& plane,
			const std::string& materialName,
			float scale,
			float tiling,
			bool drawFirst,
			float bow,
			int xsegments,
			int ysegments,
			const std::string& resourceGroup)
		{
			const auto fn = ResolveSetSkyPlane();
			if (sceneManager == nullptr || fn == nullptr)
			{
				return false;
			}

			__try
			{
				fn(sceneManager, true, plane, materialName, scale, tiling, drawFirst, bow, xsegments, ysegments, resourceGroup);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault(
					"[EXU::Sky] setSkyPlane crashed sceneManager=%p material=%s scale=%g tiling=%g drawFirst=%d bow=%g group=%s code=0x%08X",
					sceneManager,
					materialName.c_str(),
					scale,
					tiling,
					drawFirst ? 1 : 0,
					bow,
					resourceGroup.c_str(),
					GetExceptionCode());
				return false;
			}
		}

		bool TrySetSkyPlane(
			void* sceneManager,
			const OgrePlaneValue& plane,
			const std::string& materialName,
			float scale,
			float tiling,
			bool drawFirst,
			float bow,
			int xsegments,
			int ysegments,
			const std::string& resourceGroup)
		{
			return Seh::CatchCpp("TrySetSkyPlane", [&] { return TrySetSkyPlaneSeh(sceneManager, plane, materialName, scale, tiling, drawFirst, bow, xsegments, ysegments, resourceGroup); }, false);
		}

		bool TryReadSkyPlane(lua_State* L, int idx, OgrePlaneValue& outPlane)
		{
			luaL_checktype(L, idx, LUA_TTABLE);

			BZR::VECTOR_3D normal{ 0.0f, -1.0f, 0.0f };
			lua_getfield(L, idx, "normal");
			if (!lua_isnil(L, -1))
			{
				normal = CheckVectorOrSingles(L, -1);
			}
			lua_pop(L, 1);

			bool hasDistance = false;
			float distance = 1000.0f;
			lua_getfield(L, idx, "d");
			if (!lua_isnil(L, -1))
			{
				hasDistance = true;
				distance = static_cast<float>(luaL_checknumber(L, -1));
			}
			lua_pop(L, 1);

			if (!hasDistance)
			{
				lua_getfield(L, idx, "distance");
				if (!lua_isnil(L, -1))
				{
					hasDistance = true;
					distance = static_cast<float>(luaL_checknumber(L, -1));
				}
				lua_pop(L, 1);
			}

			if (!hasDistance)
			{
				luaL_error(L, "sky plane table requires a numeric d or distance field");
				return false;
			}

			outPlane.normal = normal;
			outPlane.d = distance;
			return true;
		}

		std::string CheckOptionalSkyResourceGroup(lua_State* L, int idx)
		{
			if (lua_isnoneornil(L, idx))
			{
				return "General";
			}

			return luaL_checkstring(L, idx);
		}

	int GetSkyBoxParams(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		bool hasNode = false;
		Ogre::SkyBoxGenParameters params{};
		if (!TryHasSkyNode(sceneManager, Ogre::GetSkyBoxNode, hasNode, "skybox") || !hasNode ||
			!TryGetSkyBoxGenParameters(sceneManager, params))
		{
			lua_pushnil(L);
			return 1;
		}

		PushSkyBoxParams(L, params);
		return 1;
	}

	int GetSkyDomeParams(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		bool hasNode = false;
		Ogre::SkyDomeGenParameters params{};
		if (!TryHasSkyNode(sceneManager, Ogre::GetSkyDomeNode, hasNode, "skydome") || !hasNode ||
			!TryGetSkyDomeGenParameters(sceneManager, params))
		{
			lua_pushnil(L);
			return 1;
		}

		PushSkyDomeParams(L, params);
		return 1;
	}

	int GetSkyPlaneParams(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		bool hasNode = false;
		Ogre::SkyPlaneGenParameters params{};
		if (!TryHasSkyNode(sceneManager, Ogre::GetSkyPlaneNode, hasNode, "skyplane") || !hasNode ||
			!TryGetSkyPlaneGenParameters(sceneManager, params))
		{
			lua_pushnil(L);
			return 1;
		}

		PushSkyPlaneParams(L, params);
		return 1;
	}

	int GetSkyBoxEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		bool enabled = false;
		if (sceneManager != nullptr)
		{
			TryGetSkyEnabled(sceneManager, ResolveIsSkyBoxEnabled(), enabled, "skybox");
		}

		lua_pushboolean(L, enabled ? 1 : 0);
		return 1;
	}

	int SetSkyBoxEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			return 0;
		}

		const bool enabled = CheckBool(L, 1);
		if (TrySetSkyEnabled(sceneManager, ResolveSetSkyBoxEnabled(), enabled, "skybox") && enabled)
		{
			g_skyBoxEnabledByScript = true;
		}
		return 0;
	}

	int SetSkyBox(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const char* const materialNameArg = luaL_checkstring(L, 1);
		const float distance = static_cast<float>(luaL_optnumber(L, 2, 5000.0));
		const bool drawFirst = lua_isnoneornil(L, 3) || lua_toboolean(L, 3) != 0;
		const std::string resourceGroup = CheckOptionalSkyResourceGroup(L, 4);
		const std::string materialName(materialNameArg);

		const bool set = TrySetSkyBox(sceneManager, materialName, distance, drawFirst, resourceGroup);
		g_skyBoxEnabledByScript = g_skyBoxEnabledByScript || set;
		lua_pushboolean(L, set ? 1 : 0);
		return 1;
	}

	int GetSkyDomeEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		bool enabled = false;
		if (sceneManager != nullptr)
		{
			TryGetSkyEnabled(sceneManager, ResolveIsSkyDomeEnabled(), enabled, "skydome");
		}

		lua_pushboolean(L, enabled ? 1 : 0);
		return 1;
	}

	int SetSkyDomeEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			return 0;
		}

		const bool enabled = CheckBool(L, 1);
		if (TrySetSkyEnabled(sceneManager, ResolveSetSkyDomeEnabled(), enabled, "skydome") && enabled)
		{
			g_skyDomeEnabledByScript = true;
		}
		return 0;
	}

	int SetSkyDome(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const char* const materialNameArg = luaL_checkstring(L, 1);
		const float curvature = static_cast<float>(luaL_optnumber(L, 2, 10.0));
		const float tiling = static_cast<float>(luaL_optnumber(L, 3, 8.0));
		const float distance = static_cast<float>(luaL_optnumber(L, 4, 4000.0));
		const bool drawFirst = lua_isnoneornil(L, 5) || lua_toboolean(L, 5) != 0;
		const int xsegments = luaL_optint(L, 6, 16);
		const int ysegments = luaL_optint(L, 7, 16);
		const int ysegmentsKeep = luaL_optint(L, 8, -1);
		const std::string resourceGroup = CheckOptionalSkyResourceGroup(L, 9);
		const std::string materialName(materialNameArg);

		const bool set = TrySetSkyDome(
			sceneManager,
			materialName,
			curvature,
			tiling,
			distance,
			drawFirst,
			xsegments,
			ysegments,
			ysegmentsKeep,
			resourceGroup);
		g_skyDomeEnabledByScript = g_skyDomeEnabledByScript || set;
		lua_pushboolean(L, set ? 1 : 0);
		return 1;
	}

	int GetSkyPlaneEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		bool enabled = false;
		if (sceneManager != nullptr)
		{
			TryGetSkyEnabled(sceneManager, ResolveIsSkyPlaneEnabled(), enabled, "skyplane");
		}

		lua_pushboolean(L, enabled ? 1 : 0);
		return 1;
	}

	int SetSkyPlaneEnabled(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			return 0;
		}

		const bool enabled = CheckBool(L, 1);
		if (TrySetSkyEnabled(sceneManager, ResolveSetSkyPlaneEnabled(), enabled, "skyplane") && enabled)
		{
			g_skyPlaneEnabledByScript = true;
		}
		return 0;
	}

	int SetSkyPlane(lua_State* L)
	{
		Patch::TryInitializeOgre();

		auto* sceneManager = GetSceneManager();
		if (sceneManager == nullptr)
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const char* const materialNameArg = luaL_checkstring(L, 1);
		OgrePlaneValue plane{};
		TryReadSkyPlane(L, 2, plane);
		const float scale = static_cast<float>(luaL_optnumber(L, 3, 1000.0));
		const float tiling = static_cast<float>(luaL_optnumber(L, 4, 10.0));
		const bool drawFirst = lua_isnoneornil(L, 5) || lua_toboolean(L, 5) != 0;
		const float bow = static_cast<float>(luaL_optnumber(L, 6, 0.0));
		const int xsegments = luaL_optint(L, 7, 1);
		const int ysegments = luaL_optint(L, 8, 1);
		const std::string resourceGroup = CheckOptionalSkyResourceGroup(L, 9);
		const std::string materialName(materialNameArg);

		const bool set = TrySetSkyPlane(
			sceneManager,
			plane,
			materialName,
			scale,
			tiling,
			drawFirst,
			bow,
			xsegments,
			ysegments,
			resourceGroup);
		g_skyPlaneEnabledByScript = g_skyPlaneEnabledByScript || set;
		lua_pushboolean(L, set ? 1 : 0);
		return 1;
	}

	int HasSkyBoxNode(lua_State* L)
	{
		Patch::TryInitializeOgre();

		bool hasNode = false;
		auto* sceneManager = GetSceneManager();
		if (sceneManager != nullptr)
		{
			TryHasSkyNode(sceneManager, Ogre::GetSkyBoxNode, hasNode, "skybox");
		}

		lua_pushboolean(L, hasNode);
		return 1;
	}

	int HasSkyDomeNode(lua_State* L)
	{
		Patch::TryInitializeOgre();

		bool hasNode = false;
		auto* sceneManager = GetSceneManager();
		if (sceneManager != nullptr)
		{
			TryHasSkyNode(sceneManager, Ogre::GetSkyDomeNode, hasNode, "skydome");
		}

		lua_pushboolean(L, hasNode);
		return 1;
	}

	int HasSkyPlaneNode(lua_State* L)
	{
		Patch::TryInitializeOgre();

		bool hasNode = false;
		auto* sceneManager = GetSceneManager();
		if (sceneManager != nullptr)
		{
			TryHasSkyNode(sceneManager, Ogre::GetSkyPlaneNode, hasNode, "skyplane");
		}

		lua_pushboolean(L, hasNode);
		return 1;
	}

	// Sky clear colour.
	//
	// Wherever no sky geometry draws, the game viewports show their clear
	// colour, and the per-frame sky pass (0x00616500) repaints it every frame
	// from the three bytes the TRN loader stores as the terrain fog colour
	// ([Color] FogColor, else a palette/luma fallback). exu.SetFog stubs the
	// engine's own fog setter and moves only the Ogre fog, so after a script
	// fog change the clear still shows the TRN colour: the pale band under a
	// custom sky. Writing the stored bytes is exactly what a TRN FogColor key
	// does, and the loader rewrites them on every terrain load, so an
	// override never leaks into the next mission.
	//
	// The same bytes also tint the engine's cloud/sky-band fade and are what
	// the engine hands Ogre's fog on its next view-mode change, unless
	// exu.SetFog has taken fog over.
	namespace
	{
		struct Rgb8
		{
			uint8_t r = 0;
			uint8_t g = 0;
			uint8_t b = 0;

			bool operator==(const Rgb8& other) const noexcept
			{
				return r == other.r && g == other.g && b == other.b;
			}
		};

		// Sky pass from the first fog-colour read through the call to the
		// clear-colour setter (0x0067CA70). The three reads alone also occur
		// in the fog setter; the call makes it unique. The three fog-colour
		// byte addresses (TrnFogColor + 2/1/0) come from the selected build.
		const std::array<int, 80> kSkyPassClearColourPattern = AddressBytes::With(AddressBytes::With(AddressBytes::With(std::array<int, 80>{
			0x0F, 0xB6, 0x05, 0x00, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x2A, 0xC0, 0xF3, 0x0F, 0x5E, 0x05, 0x00,
			0x2B, 0x8A, 0x00, 0x51, 0xF3, 0x0F, 0x11, 0x04, 0x24, 0x0F, 0xB6, 0x0D, 0x00, 0x00, 0x00, 0x00,
			0xF3, 0x0F, 0x2A, 0xC1, 0xF3, 0x0F, 0x5E, 0x05, 0x00, 0x2B, 0x8A, 0x00, 0x51, 0xF3, 0x0F, 0x11,
			0x04, 0x24, 0x0F, 0xB6, 0x15, 0x00, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x2A, 0xC2, 0xF3, 0x0F, 0x5E,
			0x05, 0x00, 0x2B, 0x8A, 0x00, 0x51, 0xF3, 0x0F, 0x11, 0x04, 0x24, 0xE8, 0xFF, 0x64, 0x06, 0x00
		}, 3, EngineAddresses::Environment::TrnFogColor + 2), 28, EngineAddresses::Environment::TrnFogColor + 1),
			53, EngineAddresses::Environment::TrnFogColor);

		bool g_skyClearOverridden = false;
		Rgb8 g_skyClearOriginal{};
		Rgb8 g_skyClearWritten{};

		// The stored colour, or nullptr unless the build and the sky pass that
		// consumes it are the ones this was reverse engineered against.
		Rgb8* ResolveTrnFogColor() noexcept
		{
			if (!RuntimeGate::IsSupported())
			{
				return nullptr;
			}

			const auto* site = reinterpret_cast<const uint8_t*>(EngineAddresses::Environment::SkyPassClearColour);
			constexpr size_t patternSize = std::tuple_size<std::decay_t<decltype(kSkyPassClearColourPattern)>>::value;
			if (!SignatureResolver::IsReadableRange(site, patternSize) ||
				!PatternMatch::PatternMatches(site, patternSize, kSkyPassClearColourPattern.data(), patternSize))
			{
				return nullptr;
			}

			auto* color = reinterpret_cast<Rgb8*>(EngineAddresses::Environment::TrnFogColor);
			return SignatureResolver::IsReadableRange(color, sizeof(Rgb8)) ? color : nullptr;
		}

		bool TryReadSkyClearSeh(const Rgb8* color, Rgb8& out) noexcept
		{
			__try
			{
				out = *color;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault("[EXU::SkyClearColor] read crashed code=0x%08X", GetExceptionCode());
				return false;
			}
		}

		bool TryWriteSkyClearSeh(Rgb8* color, const Rgb8& value) noexcept
		{
			__try
			{
				*color = value;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				LogEnvironmentFault("[EXU::SkyClearColor] write crashed code=0x%08X", GetExceptionCode());
				return false;
			}
		}

		uint8_t ToByte(float channel) noexcept
		{
			return static_cast<uint8_t>(std::lround(channel * 255.0f));
		}
	}

	void DisableScriptSkies() noexcept
	{
		// Only a flag write in Ogre, so safe even after the sky entities are freed.
		void* sceneManager = GetSceneManager();
		if (sceneManager != nullptr)
		{
			if (g_skyBoxEnabledByScript)
			{
				TrySetSkyEnabled(sceneManager, ResolveSetSkyBoxEnabled(), false, "skybox");
			}
			if (g_skyDomeEnabledByScript)
			{
				TrySetSkyEnabled(sceneManager, ResolveSetSkyDomeEnabled(), false, "skydome");
			}
			if (g_skyPlaneEnabledByScript)
			{
				TrySetSkyEnabled(sceneManager, ResolveSetSkyPlaneEnabled(), false, "skyplane");
			}
		}
		g_skyBoxEnabledByScript = false;
		g_skyDomeEnabledByScript = false;
		g_skyPlaneEnabledByScript = false;
	}

	void RestoreSkyClearColor() noexcept
	{
		if (!g_skyClearOverridden)
		{
			return;
		}
		g_skyClearOverridden = false;

		// Only while our value is still there: if a terrain load has rewritten
		// it since, the bytes belong to the new mission's TRN.
		Rgb8* color = ResolveTrnFogColor();
		Rgb8 current{};
		if (color != nullptr && TryReadSkyClearSeh(color, current) && current == g_skyClearWritten)
		{
			TryWriteSkyClearSeh(color, g_skyClearOriginal);
		}
	}

	int GetSkyClearColor(lua_State* L)
	{
		Rgb8* color = ResolveTrnFogColor();
		Rgb8 current{};
		if (color == nullptr || !TryReadSkyClearSeh(color, current))
		{
			lua_pushnil(L);
			return 1;
		}

		Ogre::Color result;
		result.r = current.r / 255.0f;
		result.g = current.g / 255.0f;
		result.b = current.b / 255.0f;
		result.a = 1.0f;
		PushColor(L, result);
		return 1;
	}

	int SetSkyClearColor(lua_State* L)
	{
		const Ogre::Color requested = CheckColorOrSingles(L, 1);
		const auto inUnitRange = [](float channel) { return std::isfinite(channel) && channel >= 0.0f && channel <= 1.0f; };
		if (!inUnitRange(requested.r) || !inUnitRange(requested.g) || !inUnitRange(requested.b))
		{
			return luaL_argerror(L, 1, "SetSkyClearColor requires r, g, b in 0..1");
		}

		Rgb8* color = ResolveTrnFogColor();
		Rgb8 current{};
		if (color == nullptr || !TryReadSkyClearSeh(color, current))
		{
			lua_pushboolean(L, false);
			return 1;
		}

		// Keep the first original across repeated sets; a terrain load since
		// the last set means the current bytes are the new original.
		if (!g_skyClearOverridden || !(current == g_skyClearWritten))
		{
			g_skyClearOriginal = current;
		}

		const Rgb8 value{ ToByte(requested.r), ToByte(requested.g), ToByte(requested.b) };
		if (!TryWriteSkyClearSeh(color, value))
		{
			lua_pushboolean(L, false);
			return 1;
		}

		g_skyClearWritten = value;
		g_skyClearOverridden = true;
		lua_pushboolean(L, true);
		return 1;
	}

	int ResetSkyClearColor(lua_State* L)
	{
		(void)L;
		RestoreSkyClearColor();
		return 0;
	}
}
