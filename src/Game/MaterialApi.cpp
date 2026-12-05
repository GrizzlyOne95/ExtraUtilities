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

#include "GameObjectInternal.h"
#include "Game/TextureWindowMath.h"
#include "Ogre/OgreSurfaceParameters.h"

#include <algorithm>
#include <cmath>

// Material Lua bindings: sub-entity materials, clone/exists, pass colours and
// texture-unit animation. The Ogre wrappers are in Ogre/OgreMaterialRuntime.cpp.

namespace ExtraUtilities::Lua::GameObject
{
	namespace
	{
		bool ReadOptionalPassColorField(
			lua_State* L,
			int tableIndex,
			const char* fieldName,
			::Ogre::ColourValue& outColor)
		{
			lua_getfield(L, tableIndex, fieldName);
			if (lua_isnil(L, -1))
			{
				lua_pop(L, 1);
				return false;
			}

			outColor = ToMaterialColor(CheckColorOrSingles(L, -1));
			lua_pop(L, 1);
			return true;
		}

		// Returns a pointer into the Lua stack (or a literal), so no C++ object
		// is live if the check raises.
		const char* CheckOptionalResourceGroup(lua_State* L, int idx)
		{
			if (lua_isnoneornil(L, idx))
			{
				return "General";
			}

			return luaL_checkstring(L, idx);
		}
	}

	int GetNumSubEntities(lua_State* L)
	{
		return GetSubEntityCount(L);
	}

	int GetSubEntityCount(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		uint32_t count = 0;
		if (!TryGetNumSubEntities(entity, count))
		{
			lua_pushnil(L);
			return 1;
		}

		lua_pushinteger(L, count);
		return 1;
	}

	int GetMaterialName(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		void* subEntity = nullptr;
		if (!lua_isnoneornil(L, 2))
		{
			subEntity = GetSubEntity(L, entity, 2);
		}
		else
		{
			subEntity = GetFirstSubEntity(entity);
			if (subEntity == nullptr)
			{
				lua_pushnil(L);
				return 1;
			}
		}

		std::string materialName;
		if (!TryGetMaterialName(subEntity, materialName))
		{
			lua_pushnil(L);
			return 1;
		}

		lua_pushstring(L, materialName.c_str());
		return 1;
	}

	int GetSubEntityMaterial(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			lua_pushnil(L);
			return 1;
		}

		void* subEntity = GetSubEntity(L, entity, 2);

		std::string materialName;
		if (!TryGetMaterialName(subEntity, materialName))
		{
			lua_pushnil(L);
			return 1;
		}

		lua_pushstring(L, materialName.c_str());
		return 1;
	}

	int SetMaterialName(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		const char* const materialName = luaL_checkstring(L, 2);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			return 0;
		}

		if (lua_type(L, 3) == LUA_TNUMBER)
		{
			void* subEntity = GetSubEntity(L, entity, 3);
			const char* const resourceGroup = CheckOptionalResourceGroup(L, 4);
			TrySetMaterialNameSubEntity(subEntity, materialName, resourceGroup);
			return 0;
		}

		const char* const resourceGroup = CheckOptionalResourceGroup(L, 3);
		TrySetMaterialNameEntity(entity, materialName, resourceGroup);
		return 0;
	}

	int SetEntityMaterial(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		const char* const materialName = luaL_checkstring(L, 2);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			return 0;
		}

		const char* const resourceGroup = CheckOptionalResourceGroup(L, 3);
		TrySetMaterialNameEntity(entity, materialName, resourceGroup);
		return 0;
	}

	int SetSubEntityMaterial(lua_State* L)
	{
		const EntityTarget h = CheckEntityTarget(L, 1);
		luaL_checkinteger(L, 2);
		const char* const materialName = luaL_checkstring(L, 3);
		void* entity = GetRenderableEntity(h);
		if (entity == nullptr)
		{
			return 0;
		}

		void* subEntity = GetSubEntity(L, entity, 2);
		const char* const resourceGroup = CheckOptionalResourceGroup(L, 4);
		std::string before;
		TryGetMaterialName(subEntity,before);
		if (TrySetMaterialNameSubEntity(subEntity, materialName, resourceGroup))
            OgreSurfaceParameters::NotifyVariant(entity,static_cast<unsigned int>(lua_tointeger(L,2)),before,materialName);
		return 0;
	}

	int MaterialExists(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 2);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);
		::Ogre::Material* material = nullptr;
		lua_pushboolean(L, TryResolveMaterial(materialName, resourceGroup, material) ? 1 : 0);
		return 1;
	}

		int CloneMaterial(lua_State* L)
		{
			const std::string_view sourceMaterialArg = luaL_checkstring(L, 1);
			const std::string_view cloneNameArg = luaL_checkstring(L, 2);
			const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 3);
			const std::string sourceMaterial(sourceMaterialArg);
			const std::string cloneName(cloneNameArg);
			const std::string resourceGroup(resourceGroupArg);

			::Ogre::Material* source = nullptr;
			MaterialHandle sourceShared{};
			if (!TryResolveMaterialCpp(sourceMaterial, resourceGroup, source, &sourceShared))
			{
				lua_pushboolean(L, 0);
				return 1;
			}

			::Ogre::Material* clone = nullptr;
			lua_pushboolean(L, TryCloneMaterial(sourceShared, cloneName, resourceGroup, clone) ? 1 : 0);
			return 1;
		}

	int GetMaterialPassColors(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		int techniqueIndex = luaL_optint(L, 2, 0);
		int passIndex = luaL_optint(L, 3, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 4);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialPassHandle handle;
		if (!TryResolveMaterialPass(materialName, resourceGroup, techniqueIndex, passIndex, handle))
		{
			lua_pushnil(L);
			return 1;
		}

		::Ogre::ColourValue ambient{};
		::Ogre::ColourValue diffuse{};
		::Ogre::ColourValue specular{};
		::Ogre::ColourValue emissive{};

		if (!TryGetPassAmbient(handle.pass, ambient)
			|| !TryGetPassDiffuse(handle.pass, diffuse)
			|| !TryGetPassSpecular(handle.pass, specular)
			|| !TryGetPassSelfIllumination(handle.pass, emissive))
		{
			lua_pushnil(L);
			return 1;
		}

		lua_createtable(L, 0, 4);
		PushColor(L, ToExuColor(ambient));
		lua_setfield(L, -2, "ambient");
		PushColor(L, ToExuColor(diffuse));
		lua_setfield(L, -2, "diffuse");
		PushColor(L, ToExuColor(specular));
		lua_setfield(L, -2, "specular");
		PushColor(L, ToExuColor(emissive));
		lua_setfield(L, -2, "emissive");
		return 1;
	}

	int SetMaterialTexture(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		const std::string_view textureNameArg = luaL_checkstring(L, 2);
		int techniqueIndex = luaL_optint(L, 3, 0);
		int passIndex = luaL_optint(L, 4, 0);
		int textureUnitIndex = luaL_optint(L, 5, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 6);
		const std::string materialName(materialNameArg);
		const std::string textureName(textureNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(
			materialName,
			resourceGroup,
			techniqueIndex,
			passIndex,
			textureUnitIndex,
			handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool success = TrySetMaterialTextureName(handle.textureUnit, textureName);

		if (!success)
		{
			LogMaterialDebug(
				"[EXU::Material] SetMaterialTexture failed material=%s texture=%s group=%s technique=%d pass=%d unit=%d",
				materialName.c_str(),
				textureName.c_str(),
				resourceGroup.c_str(),
				techniqueIndex,
				passIndex,
				textureUnitIndex);
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

	int SetMaterialTextureScroll(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		float u = static_cast<float>(luaL_checknumber(L, 2));
		float v = static_cast<float>(luaL_checknumber(L, 3));
		int techniqueIndex = luaL_optint(L, 4, 0);
		int passIndex = luaL_optint(L, 5, 0);
		int textureUnitIndex = luaL_optint(L, 6, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 7);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(
			materialName,
			resourceGroup,
			techniqueIndex,
			passIndex,
			textureUnitIndex,
			handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool success = TrySetMaterialTextureScroll(handle.textureUnit, u, v);
		if (!success)
		{
			LogMaterialDebug(
				"[EXU::Material] SetMaterialTextureScroll failed material=%s group=%s technique=%d pass=%d unit=%d",
				materialName.c_str(),
				resourceGroup.c_str(),
				techniqueIndex,
				passIndex,
				textureUnitIndex);
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

	// exu.SetMaterialTextureScale(material, uScale, vScale[, technique, pass, unit, group])
	// Ogre's TextureUnitState::setTextureScale (about the texture centre; 2 =
	// the texture looks twice as big). Same defaults as SetMaterialTextureScroll.
	int SetMaterialTextureScale(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		const float uScale = static_cast<float>(luaL_checknumber(L, 2));
		const float vScale = static_cast<float>(luaL_checknumber(L, 3));
		const int techniqueIndex = luaL_optint(L, 4, 0);
		const int passIndex = luaL_optint(L, 5, 0);
		const int textureUnitIndex = luaL_optint(L, 6, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 7);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);
		if (!std::isfinite(uScale) || !std::isfinite(vScale) || uScale == 0.0f || vScale == 0.0f)
		{
			return luaL_error(L, "Extra Utilities: texture scale must be finite and non-zero");
		}

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(materialName, resourceGroup, techniqueIndex, passIndex, textureUnitIndex, handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}
		lua_pushboolean(L, TrySetMaterialTextureScale(handle.textureUnit, uScale, vScale) ? 1 : 0);
		return 1;
	}

	// exu.SetMaterialTextureWindow(material, u0, v0, du, dv[, technique, pass, unit, group])
	// Sets scale and scroll so the unit samples the window [u0, u0 + du] x
	// [v0, v0 + dv] across the mesh's UV 0..1, like an overlay panel's
	// uv_coords (a negative extent mirrors). technique -1 applies it to every
	// technique of the material, so one call covers the DX11 and DX9
	// techniques. Rotation is left alone (set it to 0 for an exact window).
	// Returns the number of texture units changed.
	int SetMaterialTextureWindow(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		const float u0 = static_cast<float>(luaL_checknumber(L, 2));
		const float v0 = static_cast<float>(luaL_checknumber(L, 3));
		const float du = static_cast<float>(luaL_checknumber(L, 4));
		const float dv = static_cast<float>(luaL_checknumber(L, 5));
		const int techniqueArg = luaL_optint(L, 6, 0);
		const int passIndex = luaL_optint(L, 7, 0);
		const int textureUnitIndex = luaL_optint(L, 8, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 9);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		TextureWindowMath::Transform transform;
		if (!TextureWindowMath::FromWindow(u0, v0, du, dv, transform))
		{
			return luaL_error(L, "Extra Utilities: texture window must be finite with a non-zero extent");
		}

		int firstTechnique = techniqueArg;
		int lastTechnique = techniqueArg;
		if (techniqueArg < 0)
		{
			int count = 0;
			if (!TryGetMaterialTechniqueCount(materialName, resourceGroup, count) || count <= 0)
			{
				lua_pushinteger(L, 0);
				return 1;
			}
			firstTechnique = 0;
			lastTechnique = (std::min)(count, 64) - 1;
		}
		int changed = 0;
		for (int technique = firstTechnique; technique <= lastTechnique; ++technique)
		{
			MaterialTextureUnitHandle handle;
			if (!TryResolveMaterialTextureUnit(materialName, resourceGroup, technique, passIndex, textureUnitIndex, handle))
			{
				continue;    // this technique has no such pass/unit
			}
			if (TrySetMaterialTextureScale(handle.textureUnit, transform.scaleU, transform.scaleV) &&
				TrySetMaterialTextureScroll(handle.textureUnit, transform.scrollU, transform.scrollV))
			{
				++changed;
			}
		}
		lua_pushinteger(L, changed);
		return 1;
	}

	int SetMaterialTextureRotate(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		float radians = static_cast<float>(luaL_checknumber(L, 2));
		int techniqueIndex = luaL_optint(L, 3, 0);
		int passIndex = luaL_optint(L, 4, 0);
		int textureUnitIndex = luaL_optint(L, 5, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 6);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(
			materialName,
			resourceGroup,
			techniqueIndex,
			passIndex,
			textureUnitIndex,
			handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool success = TrySetMaterialTextureRotate(handle.textureUnit, radians);
		if (!success)
		{
			LogMaterialDebug(
				"[EXU::Material] SetMaterialTextureRotate failed material=%s group=%s technique=%d pass=%d unit=%d",
				materialName.c_str(),
				resourceGroup.c_str(),
				techniqueIndex,
				passIndex,
				textureUnitIndex);
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

	int SetMaterialTextureScrollAnimation(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		float uSpeed = static_cast<float>(luaL_checknumber(L, 2));
		float vSpeed = static_cast<float>(luaL_checknumber(L, 3));
		int techniqueIndex = luaL_optint(L, 4, 0);
		int passIndex = luaL_optint(L, 5, 0);
		int textureUnitIndex = luaL_optint(L, 6, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 7);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(
			materialName,
			resourceGroup,
			techniqueIndex,
			passIndex,
			textureUnitIndex,
			handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool success = TrySetMaterialTextureScrollAnimation(handle.textureUnit, uSpeed, vSpeed);
		if (!success)
		{
			LogMaterialDebug(
				"[EXU::Material] SetMaterialTextureScrollAnimation failed material=%s group=%s technique=%d pass=%d unit=%d",
				materialName.c_str(),
				resourceGroup.c_str(),
				techniqueIndex,
				passIndex,
				textureUnitIndex);
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

	int SetMaterialTextureRotateAnimation(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		float speed = static_cast<float>(luaL_checknumber(L, 2));
		int techniqueIndex = luaL_optint(L, 3, 0);
		int passIndex = luaL_optint(L, 4, 0);
		int textureUnitIndex = luaL_optint(L, 5, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 6);
		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		MaterialTextureUnitHandle handle;
		if (!TryResolveMaterialTextureUnit(
			materialName,
			resourceGroup,
			techniqueIndex,
			passIndex,
			textureUnitIndex,
			handle))
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool success = TrySetMaterialTextureRotateAnimation(handle.textureUnit, speed);
		if (!success)
		{
			LogMaterialDebug(
				"[EXU::Material] SetMaterialTextureRotateAnimation failed material=%s group=%s technique=%d pass=%d unit=%d",
				materialName.c_str(),
				resourceGroup.c_str(),
				techniqueIndex,
				passIndex,
				textureUnitIndex);
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

    int CloneSurfaceMaterial(lua_State* L)
    {
        const std::string_view source = luaL_checkstring(L, 1), name = luaL_checkstring(L, 2);
        lua_pushboolean(L, OgreSurfaceParameters::Clone(std::string(source), std::string(name)));
        return 1;
    }

    int ReleaseSurfaceMaterial(lua_State* L)
    {
        const std::string_view name = luaL_checkstring(L, 1);
        lua_pushboolean(L, OgreSurfaceParameters::Release(std::string(name)));
        return 1;
    }

    int SetReactiveChunksEnabled(lua_State* L)
    {
        OgreSurfaceParameters::EnableChunks(lua_toboolean(L, 1) != 0);
        return 0;
    }

    int SetSurfaceTexture(lua_State* L)
    {
        const std::string_view name = luaL_checkstring(L, 1), alias = luaL_checkstring(L, 2), texture = luaL_checkstring(L, 3);
        lua_pushinteger(L, OgreSurfaceParameters::SetTexture(std::string(name), std::string(alias), std::string(texture)));
        return 1;
    }

    int SetMaterialTextureAlias(lua_State* L)
    {
        const std::string_view name = luaL_checkstring(L, 1), alias = luaL_checkstring(L, 2), texture = luaL_checkstring(L, 3);
        const std::string_view group = CheckOptionalResourceGroup(L, 4);
        lua_pushinteger(L, OgreSurfaceParameters::SetTextureAlias(std::string(name), std::string(group), std::string(alias), std::string(texture)));
        return 1;
    }

    int SetSurfaceFragmentProgram(lua_State* L)
    {
        const std::string_view name = luaL_checkstring(L, 1), scheme = luaL_checkstring(L, 2), program = luaL_checkstring(L, 3);
        lua_pushinteger(L, OgreSurfaceParameters::SetFragmentProgram(std::string(name), std::string(scheme), std::string(program)));
        return 1;
    }

    int SetMaterialShaderVector(lua_State* L)
    {
        const std::string_view materialArg = luaL_checkstring(L, 1);
        const std::string_view parameterArg = luaL_checkstring(L, 2);
        float value[4];
        for (int i = 0; i < 4; ++i)
        {
            value[i] = static_cast<float>(luaL_checknumber(L, 3 + i));
            if (!std::isfinite(value[i])) return luaL_argerror(L, 3 + i, "uniform components must be finite");
        }
        const int technique = luaL_optint(L, 7, -1), passIndex = luaL_optint(L, 8, -1);
        const std::string_view groupArg = CheckOptionalResourceGroup(L, 9);
        if (parameterArg.empty() || parameterArg.size() > 64) return luaL_argerror(L, 2, "uniform name must have 1..64 bytes");
        const std::string material(materialArg), parameter(parameterArg), group(groupArg);
        if (material.find("exu_surface_") == 0)
        {
            lua_pushinteger(L, OgreSurfaceParameters::SetOwnedVector(material, parameter, value));
            return 1;
        }
        std::vector<::Ogre::Pass*> passes;
        if (technique < 0)
            TryCollectMaterialTintPasses(material, group, passIndex, true, passes);
        else
        {
            MaterialPassHandle handle;
            if (TryResolveMaterialPass(material, group, technique, passIndex, handle)) passes.push_back(handle.pass);
        }
        int changed = 0;
        for (auto* pass : passes) if (OgreSurfaceParameters::SetVector(pass, parameter, value)) ++changed;
        lua_pushinteger(L, changed);
        return 1;
    }

	int SetMaterialPassColors(lua_State* L)
	{
		const std::string_view materialNameArg = luaL_checkstring(L, 1);
		luaL_checktype(L, 2, LUA_TTABLE);
		int techniqueIndex = luaL_optint(L, 3, 0);
		int passIndex = luaL_optint(L, 4, 0);
		const std::string_view resourceGroupArg = CheckOptionalResourceGroup(L, 5);
		bool includeGlowScheme = lua_toboolean(L, 6) != 0;

		// Every colour field is read (and can raise) before any std::string or
		// std::vector exists, so a bad field cannot leak them.
		::Ogre::ColourValue ambient{};
		::Ogre::ColourValue diffuse{};
		::Ogre::ColourValue specular{};
		::Ogre::ColourValue emissive{};
		const bool hasAmbient = ReadOptionalPassColorField(L, 2, "ambient", ambient);
		const bool hasDiffuse = ReadOptionalPassColorField(L, 2, "diffuse", diffuse);
		const bool hasSpecular = ReadOptionalPassColorField(L, 2, "specular", specular);
		const bool hasEmissive = ReadOptionalPassColorField(L, 2, "emissive", emissive)
			|| ReadOptionalPassColorField(L, 2, "selfIllumination", emissive)
			|| ReadOptionalPassColorField(L, 2, "selfillumination", emissive);

		const std::string materialName(materialNameArg);
		const std::string resourceGroup(resourceGroupArg);

		// techniqueIndex -1 targets every technique (passIndex -1 every pass)
		// so tints survive the viewport scheme swaps done by the lighting
		// modes ("en-" enhanced); the collector skips retro "og-" techniques.
		std::vector<::Ogre::Pass*> passes;
		if (techniqueIndex < 0)
		{
			if (!TryCollectMaterialTintPasses(
				materialName,
				resourceGroup,
				passIndex,
				includeGlowScheme,
				passes))
			{
				lua_pushboolean(L, 0);
				return 1;
			}
		}
		else
		{
			MaterialPassHandle handle;
			if (!TryResolveMaterialPass(materialName, resourceGroup, techniqueIndex, passIndex, handle))
			{
				lua_pushboolean(L, 0);
				return 1;
			}
			passes.push_back(handle.pass);
		}

		bool success = true;
		if (hasAmbient)
		{
			for (auto* pass : passes)
			{
				success = TrySetPassAmbient(pass, ambient) && success;
			}
		}

		if (hasDiffuse)
		{
			for (auto* pass : passes)
			{
				success = TrySetPassDiffuse(pass, diffuse) && success;
			}
		}

		if (hasSpecular)
		{
			for (auto* pass : passes)
			{
				success = TrySetPassSpecular(pass, specular) && success;
			}
		}

		if (hasEmissive)
		{
			for (auto* pass : passes)
			{
				success = TrySetPassSelfIllumination(pass, emissive) && success;
			}
		}

		lua_pushboolean(L, success ? 1 : 0);
		return 1;
	}

	// ---------------------------------------------------------------------
	// Unit tint: exu.SetUnitTint / ClearUnitTint / SetTeamColor / ClearTeamColor.
	// Per object, per sub-entity: the sub-entity gets its own owned clone
	// (exu_surface_tint_<n>) so shared materials are never touched.
	//   teamPaint path: when `<material>_tm` (a masked twin, e.g. CR's) exists and
	//   its fragment program declares teamPaint, the clone is that twin and the
	//   uniform is written (DX11 Enhanced en-high).
	//   Fallback: clone of the current material, pass ambient/diffuse multiplied
	//   by the tint (DX9 / Redux / no mask).
	// State is per mission (ResetUnitTints) and holds names only.
	namespace
	{
		struct SubTint
		{
			std::string original;
			std::string clone;
			bool paint = false;
			std::vector<::Ogre::ColourValue> baseAmbient;
			std::vector<::Ogre::ColourValue> baseDiffuse;
		};

		std::unordered_map<BZR::handle, std::vector<SubTint>> g_unitTints;
		unsigned g_tintSerial = 0;

		std::string NextTintName()
		{
			return "exu_surface_tint_" + std::to_string(++g_tintSerial);
		}

		float TintChannel(float color, float strength)
		{
			return 1.0f + (color - 1.0f) * strength;
		}

		bool ApplyPassTint(SubTint& sub, float r, float g, float b, float strength)
		{
			std::vector<::Ogre::Pass*> passes;
			if (!TryCollectMaterialTintPasses(sub.clone, "General", -1, false, passes) || passes.empty())
			{
				return false;
			}
			const bool capture = sub.baseDiffuse.empty();
			for (size_t i = 0; i < passes.size(); ++i)
			{
				if (capture)
				{
					::Ogre::ColourValue ambient{}, diffuse{};
					TryGetPassAmbient(passes[i], ambient);
					TryGetPassDiffuse(passes[i], diffuse);
					sub.baseAmbient.push_back(ambient);
					sub.baseDiffuse.push_back(diffuse);
				}
				if (i >= sub.baseDiffuse.size())
				{
					break;
				}
				const float mix[3] = { TintChannel(r, strength), TintChannel(g, strength), TintChannel(b, strength) };
				::Ogre::ColourValue a = sub.baseAmbient[i];
				::Ogre::ColourValue d = sub.baseDiffuse[i];
				a.r *= mix[0]; a.g *= mix[1]; a.b *= mix[2];
				d.r *= mix[0]; d.g *= mix[1]; d.b *= mix[2];
				TrySetPassAmbient(passes[i], a);
				TrySetPassDiffuse(passes[i], d);
			}
			return true;
		}

		// Builds the clone for a sub-entity whose current material is `current`.
		bool BuildSubTint(void* sub, const std::string& current, SubTint& out, float r, float g, float b, float strength)
		{
			const float paintValue[4] = { TintChannel(r, strength), TintChannel(g, strength), TintChannel(b, strength), 2.0f };
			std::string name = NextTintName();
			out.original = current;
			out.paint = false;
			if (OgreSurfaceParameters::Clone(current + "_tm", name))
			{
				if (OgreSurfaceParameters::SetOwnedVector(name, "teamPaint", paintValue) > 0)
				{
					out.paint = true;
				}
				else
				{
					OgreSurfaceParameters::Release(name);
					name = NextTintName();
				}
			}
			if (!out.paint && !OgreSurfaceParameters::Clone(current, name))
			{
				return false;
			}
			out.clone = name;
			if (!out.paint && !ApplyPassTint(out, r, g, b, strength))
			{
				OgreSurfaceParameters::Release(name);
				out.clone.clear();
				return false;
			}
			if (!OgreSurfaceParameters::Assign(sub, name))
			{
				OgreSurfaceParameters::Release(name);
				out.clone.clear();
				return false;
			}
			return true;
		}

		bool ClearTint(BZR::handle handle)
		{
			const auto found = g_unitTints.find(handle);
			if (found == g_unitTints.end())
			{
				return false;
			}
			void* const entity = GetRenderableEntity(handle);
			for (size_t i = 0; i < found->second.size(); ++i)
			{
				const SubTint& tint = found->second[i];
				if (tint.clone.empty())
				{
					continue;
				}
				void* sub = nullptr;
				std::string current;
				bool safeToRelease = true;
				if (entity != nullptr && TryGetSubEntityByIndex(entity, static_cast<uint32_t>(i), sub) && sub != nullptr
					&& TryGetMaterialName(sub, current) && current == tint.clone)
				{
					// Still assigned: release only after a successful restore.
					safeToRelease = TrySetMaterialNameSubEntity(sub, tint.original, "Autodetect");
					if (safeToRelease)
					{
						OgreSurfaceParameters::NotifyVariant(entity, static_cast<unsigned int>(i), tint.clone, tint.original);
					}
				}
				if (safeToRelease)
				{
					OgreSurfaceParameters::Release(tint.clone);
				}
			}
			g_unitTints.erase(found);
			return true;
		}

		bool ApplyTint(BZR::handle handle, float r, float g, float b, float strength)
		{
			void* const entity = GetRenderableEntity(handle);
			uint32_t count = 0;
			if (entity == nullptr || !TryGetNumSubEntities(entity, count) || count == 0 || count > 64)
			{
				return false;
			}

			auto found = g_unitTints.find(handle);
			if (found != g_unitTints.end() && found->second.size() != count)
			{
				ClearTint(handle);
				found = g_unitTints.end();
			}
			std::vector<SubTint>& subs = g_unitTints[handle];
			subs.resize(count);

			bool any = false;
			for (uint32_t i = 0; i < count; ++i)
			{
				void* sub = nullptr;
				std::string current;
				if (!TryGetSubEntityByIndex(entity, i, sub) || sub == nullptr || !TryGetMaterialName(sub, current))
				{
					continue;
				}
				SubTint& tint = subs[i];
				if (!tint.clone.empty() && current == tint.clone)
				{
					// Our clone is still assigned: only update the values.
					if (tint.paint)
					{
						const float paintValue[4] = { TintChannel(r, strength), TintChannel(g, strength), TintChannel(b, strength), 2.0f };
						any = OgreSurfaceParameters::SetOwnedVector(tint.clone, "teamPaint", paintValue) > 0 || any;
					}
					else
					{
						any = ApplyPassTint(tint, r, g, b, strength) || any;
					}
					continue;
				}
				if (!tint.clone.empty())
				{
					OgreSurfaceParameters::Release(tint.clone);    // swapped away by someone else
				}
				tint = SubTint{};
				any = BuildSubTint(sub, current, tint, r, g, b, strength) || any;
				if (tint.clone.empty())
				{
					tint = SubTint{};
				}
			}
			if (!any)
			{
				ClearTint(handle);
			}
			return any;
		}

		// Drops tints (and releases their clones) whose object no longer has a
		// live entity, so handles of destroyed objects cannot pin the pool.
		void PruneDeadTints()
		{
			for (auto it = g_unitTints.begin(); it != g_unitTints.end();)
			{
				const BZR::handle handle = it->first;
				++it;
				if (GetRenderableEntity(handle) == nullptr)
				{
					ClearTint(handle);
				}
			}
		}

		float CheckTintStrength(lua_State* L, int idx)
		{
			const double v = luaL_optnumber(L, idx, 1.0);
			return std::isfinite(v) ? static_cast<float>((std::min)((std::max)(v, 0.0), 1.0)) : -1.0f;
		}

		// Calls fn(handle) for every AllObjects() handle whose GetTeamNum equals
		// `team`; returns how many fn calls returned true.
		template <class Fn>
		int ForEachTeamObject(lua_State* L, int team, Fn fn)
		{
			const int base = lua_gettop(L);
			lua_getglobal(L, "AllObjects");
			if (!lua_isfunction(L, -1) || lua_pcall(L, 0, 3, 0) != 0 || !lua_isfunction(L, base + 1))
			{
				lua_settop(L, base);
				return 0;
			}
			int handled = 0;
			for (int guard = 0; guard < 100000; ++guard)
			{
				lua_pushvalue(L, base + 1);
				lua_pushvalue(L, base + 2);
				lua_pushvalue(L, base + 3);
				if (lua_pcall(L, 2, 1, 0) != 0 || !lua_islightuserdata(L, -1))
				{
					break;
				}
				lua_replace(L, base + 3);
				const BZR::handle handle = reinterpret_cast<BZR::handle>(lua_touserdata(L, base + 3));
				lua_getglobal(L, "GetTeamNum");
				lua_pushlightuserdata(L, lua_touserdata(L, base + 3));
				const bool ok = lua_isfunction(L, -2) && lua_pcall(L, 1, 1, 0) == 0 && lua_isnumber(L, -1)
					&& static_cast<int>(lua_tonumber(L, -1)) == team;
				lua_settop(L, base + 3);
				if (ok && fn(handle))
				{
					++handled;
				}
			}
			lua_settop(L, base);
			return handled;
		}
	}

	void ResetUnitTints() noexcept
	{
		while (!g_unitTints.empty())
		{
			ClearTint(g_unitTints.begin()->first);
		}
		g_tintSerial = 0;
	}

	// exu.SetUnitTint(handle, r, g, b[, strength]) -> boolean. Colours 0..1,
	// strength 0..1 (default 1). Repeat calls update in place.
	int SetUnitTint(lua_State* L)
	{
		const BZR::handle handle = CheckHandle(L, 1);
		const float r = static_cast<float>(luaL_checknumber(L, 2));
		const float g = static_cast<float>(luaL_checknumber(L, 3));
		const float b = static_cast<float>(luaL_checknumber(L, 4));
		const float strength = CheckTintStrength(L, 5);
		if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || strength < 0.0f)
		{
			lua_pushboolean(L, 0);
			return 1;
		}
		PruneDeadTints();
		lua_pushboolean(L, ApplyTint(handle, r, g, b, strength) ? 1 : 0);
		return 1;
	}

	// exu.ClearUnitTint(handle) -> boolean (true when a tint was removed).
	int ClearUnitTint(lua_State* L)
	{
		lua_pushboolean(L, ClearTint(CheckHandle(L, 1)) ? 1 : 0);
		return 1;
	}

	// exu.SetTeamColor(team, r, g, b[, strength]) -> number of objects tinted.
	// Applies to the team's current objects only; call again (or SetUnitTint)
	// for objects created later.
	int SetTeamColor(lua_State* L)
	{
		const int team = luaL_checkint(L, 1);
		const float r = static_cast<float>(luaL_checknumber(L, 2));
		const float g = static_cast<float>(luaL_checknumber(L, 3));
		const float b = static_cast<float>(luaL_checknumber(L, 4));
		const float strength = CheckTintStrength(L, 5);
		if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b) || strength < 0.0f)
		{
			lua_pushinteger(L, 0);
			return 1;
		}
		PruneDeadTints();
		lua_pushinteger(L, ForEachTeamObject(L, team, [&](BZR::handle h) { return ApplyTint(h, r, g, b, strength); }));
		return 1;
	}

	// exu.ClearTeamColor(team) -> number of objects restored.
	int ClearTeamColor(lua_State* L)
	{
		const int team = luaL_checkint(L, 1);
		lua_pushinteger(L, ForEachTeamObject(L, team, [](BZR::handle h) { return ClearTint(h); }));
		return 1;
	}
}
