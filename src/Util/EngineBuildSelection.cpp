// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

// Selects the running executable's engine-address table while exu.dll loads.
//
// Many EXU namespace-scope objects capture engine addresses in their dynamic
// initializers (function pointers in bzr.h, BasicPatch sites, asm resume
// addresses). They must see the selected build's values, so the selection runs
// in the "lib" initialization segment, which the CRT runs before every
// ordinary (user) static initializer in the image. It only reads the
// executable's in-memory PE header, so it is safe under the loader lock.

#include "Util/EngineBuildSelection.h"
#include "Util/SignatureResolver.h"

#include <Windows.h>

#include <cstdint>
#include <limits>

// Lua5.1-BZR/src/ltable.c points its empty-table sentinel at the executable's
// dummynode through this; it is 0 until a build is selected.
extern "C" void* exu_bzr_lua_dummynode = nullptr;

namespace ExtraUtilities::EngineAddresses
{
	namespace
	{
		// The running executable's PE TimeDateStamp, or 0 when its headers do
		// not look like a PE image.
		uint32_t ReadExecutableStamp() noexcept
		{
			const HMODULE module = GetModuleHandleA(nullptr);
			if (module == nullptr)
			{
				return 0;
			}

			const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
			if (!SignatureResolver::IsReadableRange(dos, sizeof(*dos)) ||
				dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0)
			{
				return 0;
			}

			const uintptr_t base = reinterpret_cast<uintptr_t>(module);
			const uintptr_t ntOffset = static_cast<uintptr_t>(dos->e_lfanew);
			if (ntOffset > (std::numeric_limits<uintptr_t>::max)() - base)
			{
				return 0;
			}

			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + ntOffset);
			if (!SignatureResolver::IsReadableRange(nt, sizeof(*nt)) || nt->Signature != IMAGE_NT_SIGNATURE)
			{
				return 0;
			}
			return nt->FileHeader.TimeDateStamp;
		}

		struct LoadTimeBuildSelection
		{
			LoadTimeBuildSelection() noexcept
			{
				SelectBuild(ReadExecutableStamp());
				exu_bzr_lua_dummynode = reinterpret_cast<void*>(Lua::dummynode);
			}
		};
	}
}

#pragma warning(push)
#pragma warning(disable : 4073) // initializers put in library initialization area (intended)
#pragma init_seg(lib)
#pragma warning(pop)

static ExtraUtilities::EngineAddresses::LoadTimeBuildSelection g_loadTimeBuildSelection;
