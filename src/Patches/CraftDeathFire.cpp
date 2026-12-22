/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "Patches/CraftDeathFire.h"
#include "Patches/CraftDeathFireCore.h"

#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "Util/SignatureResolver.h"

#include <lua.hpp>

#include <Windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

// A dying craft makes its effects in two routines: the death branch of
// Craft::Simulate and Craft::Explode. The ODF's own explosions are data, but
// both routines also spray fireballs, sparks and smoking chunklets for every
// craft, and Explode adds the shared xgndshk ground blast. Each of those is
// one call instruction per routine. This patch retargets the seven calls.
//
// Both routines keep `this` in a fixed ebp slot, written once at entry, and
// the callees are reached with that frame still current, so a thunk can read
// the slot through ebp. Install checks the instruction that names the slot.
// The scrap field, the wreck's own pieces and the ODF explosions are untouched.

namespace ExtraUtilities::Patch::CraftDeathFire
{
	namespace
	{
		namespace Addr = EngineAddresses::CraftDeath;

		constexpr std::size_t kClassFromCraft = 0xF8;   // Craft::Simulate's this
		constexpr std::size_t kClassFromExplode = 0xE0; // Craft::Explode's this = craft + 0x18
		constexpr std::size_t kClassOdfName = 0x38;     // inline text

		std::vector<std::string> g_odfs; // simulation thread only, like Lua
		std::vector<std::unique_ptr<InlinePatch>> g_patches;

		bool ReadClassOdf(const void* self, std::size_t classOffset, char (&out)[kMaxOdfName + 1]) noexcept
		{
			__try
			{
				const auto* const type = *reinterpret_cast<const char* const*>(
					static_cast<const std::uint8_t*>(self) + classOffset);
				if (type == nullptr)
					return false;
				std::memcpy(out, type + kClassOdfName, kMaxOdfName);
				out[kMaxOdfName] = '\0';
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool IsFireless(const void* self, std::size_t classOffset) noexcept
		{
			char name[kMaxOdfName + 1]{};
			if (g_odfs.empty() || self == nullptr || !ReadClassOdf(self, classOffset, name))
				return false;
			try
			{
				return std::find(g_odfs.begin(), g_odfs.end(), NormalizeOdf(name)) != g_odfs.end();
			}
			catch (...)
			{
				return false;
			}
		}

		bool __cdecl DropInSimulate(const void* craft) noexcept { return IsFireless(craft, kClassFromCraft); }
		bool __cdecl DropInExplode(const void* self) noexcept { return IsFireless(self, kClassFromExplode); }

		// Read by the naked thunks, so plain globals.
		std::uintptr_t g_addParticle = 0;
		std::uintptr_t g_addFireball = 0;
		std::uintptr_t g_createChunklet = 0;
		std::uintptr_t g_buildExplosion = 0;

// Entered by the engine's own call: ecx = effect manager, arguments on the
// stack, callee cleans, ebp = the death routine's frame. eax/edx/xmm are
// volatile. eax is 0 after a drop; no site reads the result.
#define EXU_DEATH_THUNK(name, frameSlot, predicate, target, argumentBytes) \
		__declspec(naked) void name()                                      \
		{                                                                  \
			__asm { push ecx }                                             \
			__asm { mov eax, dword ptr [ebp - frameSlot] }                 \
			__asm { push eax }                                             \
			__asm { call predicate }                                       \
			__asm { add esp, 4 }                                           \
			__asm { pop ecx }                                              \
			__asm { test al, al }                                          \
			__asm { jnz drop }                                             \
			__asm { jmp dword ptr [target] }                               \
			__asm { drop: }                                                \
			__asm { xor eax, eax }                                         \
			__asm { ret argumentBytes }                                    \
		}

		EXU_DEATH_THUNK(SimulateParticle, 0x148, DropInSimulate, g_addParticle, 8)
		EXU_DEATH_THUNK(SimulateFireball, 0x148, DropInSimulate, g_addFireball, 8)
		EXU_DEATH_THUNK(SimulateChunklet, 0x148, DropInSimulate, g_createChunklet, 12)
		EXU_DEATH_THUNK(ExplodeGroundBlast, 0xC4, DropInExplode, g_buildExplosion, 8)
		EXU_DEATH_THUNK(ExplodeParticle, 0xC4, DropInExplode, g_addParticle, 8)
		EXU_DEATH_THUNK(ExplodeFireball, 0xC4, DropInExplode, g_addFireball, 8)
		EXU_DEATH_THUNK(ExplodeChunklet, 0xC4, DropInExplode, g_createChunklet, 12)
#undef EXU_DEATH_THUNK

		std::vector<std::uint8_t> CallBytes(std::uintptr_t site, std::uintptr_t target)
		{
			std::vector<std::uint8_t> bytes(5, 0xE8);
			const auto rel = static_cast<std::uint32_t>(target - (site + 5u));
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		bool InstallSites()
		{
			g_addParticle = Addr::AddParticle;
			g_addFireball = Addr::AddFireball;
			g_createChunklet = Addr::CreateChunklet;
			g_buildExplosion = EngineAddresses::Plant::ExplosionBuild;

			// mov [ebp-slot], ecx: where each routine stores its `this`.
			if (Addr::SimulateThisStore == 0 || Addr::ExplodeThisStore == 0 ||
				!SignatureResolver::MatchBytes(Addr::SimulateThisStore, { 0x89, 0x8D, 0xB8, 0xFE, 0xFF, 0xFF }) ||
				!SignatureResolver::MatchBytes(Addr::ExplodeThisStore, { 0x89, 0x8D, 0x3C, 0xFF, 0xFF, 0xFF }))
				return false;

			const struct
			{
				std::uintptr_t site;
				std::uintptr_t stock;
				void (*thunk)();
			} sites[] = {
				{ Addr::SimulateParticleCall, g_addParticle, &SimulateParticle },
				{ Addr::SimulateFireballCall, g_addFireball, &SimulateFireball },
				{ Addr::SimulateChunkletCall, g_createChunklet, &SimulateChunklet },
				{ Addr::ExplodeGroundBlastCall, g_buildExplosion, &ExplodeGroundBlast },
				{ Addr::ExplodeParticleCall, g_addParticle, &ExplodeParticle },
				{ Addr::ExplodeFireballCall, g_addFireball, &ExplodeFireball },
				{ Addr::ExplodeChunkletCall, g_createChunklet, &ExplodeChunklet },
			};
			for (const auto& entry : sites)
			{
				if (entry.site == 0 || entry.stock == 0)
					return false;
				auto patch = std::make_unique<InlinePatch>(entry.site,
					CallBytes(entry.site, reinterpret_cast<std::uintptr_t>(entry.thunk)),
					BasicPatch::Status::INACTIVE, CallBytes(entry.site, entry.stock));
				patch->SetStatus(true);
				if (!patch->IsActive())
					return false;
				g_patches.push_back(std::move(patch));
			}
			return true;
		}

		bool g_ready = false;

		bool EnsureInstalled()
		{
			if (g_ready)
				return true;
			if (!RuntimeGate::IsSupported() || !InstallSites())
			{
				g_patches.clear(); // all or nothing; restores the stock calls
				Logging::LogMessage("exu: craft death fire control unavailable on this build");
				return false;
			}
			g_ready = true;
			Logging::LogMessage("exu: craft death fire control active");
			return true;
		}
	}

	int Set(lua_State* L)
	{
		std::size_t length = 0;
		const char* const text = luaL_checklstring(L, 1, &length);
		luaL_checktype(L, 2, LUA_TBOOLEAN);
		const bool enabled = lua_toboolean(L, 2) != 0;
		bool named = false;
		bool available = false;
		try
		{
			const std::string odf = NormalizeOdf({ text, length });
			named = !odf.empty();
			if (named)
			{
				const auto found = std::find(g_odfs.begin(), g_odfs.end(), odf);
				if (enabled)
				{
					if (found != g_odfs.end())
						g_odfs.erase(found);
					available = RuntimeGate::IsSupported();
				}
				else if (EnsureInstalled())
				{
					if (found == g_odfs.end())
						g_odfs.push_back(odf);
					available = true;
				}
			}
		}
		catch (...)
		{
			if (!g_ready)
				g_patches.clear();
			available = false;
		}
		if (!named)
			return luaL_argerror(L, 1, "expected an ODF name");
		lua_pushboolean(L, available);
		return 1;
	}

	void Reset() noexcept
	{
		g_odfs.clear();
	}

	void Shutdown() noexcept
	{
		g_ready = false;
		g_odfs.clear();
		g_patches.clear();
	}
}
