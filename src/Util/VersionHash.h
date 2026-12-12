/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#pragma once

// The hash EXU announces to other players through OpenShim's version
// handshake (OpenShimSetCompanionVersionHash). It must stay the same function
// OpenShim uses for its own build string (os_version_handshake_policy.h
// HashVersionString: 32-bit FNV-1a, null hashes like ""), so a log line from
// either side can be checked against the other.

#include <cstdint>

namespace ExtraUtilities::VersionHash
{
	constexpr std::uint32_t Fnv1a(const char* text) noexcept
	{
		std::uint32_t h = 2166136261u;
		if (text)
		{
			for (const char* p = text; *p; ++p)
			{
				h ^= static_cast<unsigned char>(*p);
				h *= 16777619u;
			}
		}
		return h;
	}
}
