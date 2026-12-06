// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

// Writes an engine address into a byte sequence (guard preimage or search
// pattern) as the 4 little-endian bytes an x86 instruction encodes it with.
//
// Engine addresses depend on the executable build (EngineAddresses selects
// them at load time), so guard bytes that embed one must be built from the
// selected value rather than spelled as literals; tools/validate_hardening.py
// rejects byte literals that spell a catalogued address. Leave those 4 bytes
// as 0x00 placeholders in the literal and patch them in with this.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ExtraUtilities::AddressBytes
{
	template <typename T, size_t N>
	inline std::array<T, N> With(std::array<T, N> bytes, size_t offset, uintptr_t address) noexcept
	{
		for (size_t index = 0; index < 4 && offset + index < N; ++index)
		{
			bytes[offset + index] = static_cast<T>((address >> (8 * index)) & 0xFFu);
		}
		return bytes;
	}

	inline std::vector<uint8_t> With(std::vector<uint8_t> bytes, size_t offset, uintptr_t address)
	{
		for (size_t index = 0; index < 4 && offset + index < bytes.size(); ++index)
		{
			bytes[offset + index] = static_cast<uint8_t>((address >> (8 * index)) & 0xFFu);
		}
		return bytes;
	}
}
