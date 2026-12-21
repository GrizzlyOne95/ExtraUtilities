/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#include "Patches/SunKeep.h"

#include "InlinePatch.h"
#include "Ogre/Ogre.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "Util/SignatureResolver.h"

#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

// Same two sites as OpenShim's src/patches/sun_teardown_keep.cpp.
//
// 1. The helper that removes one object's scene node also destroys the sun,
//    whatever node it was given. The sun is never attached to a node. A short
//    jump over that block (cmp [sun],0 ... mov [sun],0) to the function's
//    epilogue skips it. The only branch inside the skipped range is skipped
//    with it, and nothing branches into it.
// 2. The scene teardown (mission end, save load) frees all lights but leaves
//    the sun slot alone. Stock relies on 1. having emptied it. With 1. off the
//    slot would name a freed light, so the teardown is detoured to empty it.
//
// The detour goes in first; without it the skip is not written.

namespace ExtraUtilities::Patch::SunKeep
{
	namespace
	{
		namespace Addr = EngineAddresses::Ogre;

		constexpr std::uint8_t kEpilogueOffset = 0x35;
		constexpr std::size_t kSunOperandOffset = 2;
		constexpr std::size_t kTeardownPrologue = 8; // push ebp; mov ebp,esp; mov eax,[imm32]
		constexpr std::size_t kSceneManagerOffset = 0x08;
		constexpr std::size_t kDestroyLightSlot = 0x138;

		InlinePatch* g_skip = nullptr;
		InlinePatch* g_teardown = nullptr;
		bool g_done = false; // tried this mission, whatever the result

		void** SunSlot() noexcept
		{
			return reinterpret_cast<void**>(Addr::terrain_masterlight);
		}

		// Read by the naked thunk below, so plain globals.
		std::uintptr_t g_renderGlobalsSlot = 0;
		std::uintptr_t g_teardownContinue = 0;

		// The three stolen instructions, then the rest of the stock function.
		// Entry: cdecl, no arguments; only eax is written, as in stock.
		__declspec(naked) void __cdecl CallStockTeardown()
		{
			__asm
			{
				push ebp
				mov ebp, esp
				mov eax, g_renderGlobalsSlot
				mov eax, [eax]
				jmp g_teardownContinue
			}
		}

		void __cdecl TeardownHook()
		{
			CallStockTeardown();
			// destroyAllLights inside freed whatever the slot named.
			*SunSlot() = nullptr;
		}

		void Remove() noexcept
		{
			delete g_skip; // restores the stock bytes
			g_skip = nullptr;
			delete g_teardown;
			g_teardown = nullptr;
		}

		bool OperandIs(std::uintptr_t address, std::uintptr_t expected) noexcept
		{
			std::uint32_t operand = 0;
			std::memcpy(&operand, reinterpret_cast<const void*>(address), sizeof(operand));
			return operand == expected;
		}

		bool Install()
		{
			const std::uintptr_t site = Addr::SunTeardownLightDestroy;
			const std::uintptr_t teardown = Addr::RenderSceneTeardown;
			if (site == 0 || teardown == 0)
				return false;

			// cmp dword ptr [sun],0 ; je +0x22 ... epilogue: mov esp,ebp; pop ebp; ret
			if (!SignatureResolver::MatchBytes(site, { 0x83, 0x3D }) ||
				!OperandIs(site + kSunOperandOffset, Addr::terrain_masterlight) ||
				!SignatureResolver::MatchBytes(site + 6, { 0x00, 0x74, 0x22 }) ||
				!SignatureResolver::MatchBytes(site + kEpilogueOffset, { 0x8B, 0xE5, 0x5D, 0xC3 }))
				return false;
			if (!SignatureResolver::MatchBytes(teardown, { 0x55, 0x8B, 0xEC, 0xA1 }) ||
				!OperandIs(teardown + 4, Addr::sceneManagerStructure))
				return false;

			g_renderGlobalsSlot = Addr::sceneManagerStructure;
			g_teardownContinue = teardown + kTeardownPrologue;

			std::vector<std::uint8_t> jump(kTeardownPrologue, BasicPatch::NOP);
			const std::int32_t rel = static_cast<std::int32_t>(
				reinterpret_cast<std::uintptr_t>(&TeardownHook) - (teardown + 5u));
			jump[0] = 0xE9;
			std::memcpy(jump.data() + 1, &rel, sizeof(rel));

			g_teardown = new (std::nothrow) InlinePatch(teardown, std::move(jump), BasicPatch::Status::INACTIVE);
			if (g_teardown == nullptr || (g_teardown->SetStatus(true), !g_teardown->IsActive()))
				return false;

			g_skip = new (std::nothrow) InlinePatch(site,
				std::vector<std::uint8_t>{ 0xEB, static_cast<std::uint8_t>(kEpilogueOffset - 2) },
				BasicPatch::Status::INACTIVE, std::vector<std::uint8_t>{ 0x83, 0x3D });
			return g_skip != nullptr && (g_skip->SetStatus(true), g_skip->IsActive());
		}

		// What the stock helper does to the sun on every object removal.
		void DestroySunLikeStockSeh()
		{
			__try
			{
				void* const sun = *SunSlot();
				if (sun == nullptr)
					return;
				auto* const globals = *reinterpret_cast<std::uint8_t**>(Addr::sceneManagerStructure);
				void* const sceneManager = globals != nullptr
					? *reinterpret_cast<void**>(globals + kSceneManagerOffset) : nullptr;
				if (sceneManager != nullptr && ExtraUtilities::Ogre::IsLiveLight(sun))
				{
					using DestroyLight = void(__thiscall*)(void*, void*);
					auto* const vtable = *reinterpret_cast<std::uint8_t**>(sceneManager);
					(*reinterpret_cast<DestroyLight*>(vtable + kDestroyLightSlot))(sceneManager, sun);
				}
				*SunSlot() = nullptr;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				Logging::LogMessage("exu: sun keep: releasing the sun at mission end faulted");
			}
		}

		void DestroySunLikeStock() noexcept
		{
			Seh::CatchCpp("SunKeep::DestroySunLikeStock", [] { DestroySunLikeStockSeh(); });
		}
	}

	void Ensure() noexcept
	{
		if (g_done)
			return;
		g_done = true;
		try
		{
			if (GetModuleHandleW(L"openshim.dll") != nullptr)
			{
				Logging::LogMessage("exu: sun keep: left to OpenShim");
				return;
			}
			if (!RuntimeGate::IsSupported() || !Install())
			{
				Remove();
				Logging::LogMessage("exu: sun keep unavailable on this build; the game resets SetSun* values when an object is removed");
				return;
			}
			Logging::LogMessage("exu: sun keep active; object and shot removal no longer resets the sun");
		}
		catch (...)
		{
			Remove();
		}
	}

	void Shutdown() noexcept
	{
		const bool installed = g_skip != nullptr;
		Remove();
		if (installed)
			DestroySunLikeStock();
		g_done = false;
	}
}
