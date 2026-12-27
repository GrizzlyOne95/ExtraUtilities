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

// Call-site decoding for Patches/UnitPerformance.cpp, and the multiplier range.
// No Windows, engine or Lua dependency, so tests/host can check it.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ExtraUtilities::UnitPerformance
{
	// For producers, SAVs, walkers, deployed turret tanks and gun towers the
	// scaled values include alphaDamp (hovercraft load it unscaled). The engine
	// applies it as a plain Euler step, stable only while alphaDamp * multiplier *
	// dt stays below 2. Stock units go up to 5, so 3 gives 1.5 at 10 frames per
	// second, which is also the network game's longest step (0.1 s). At 0 a
	// producer or walker could neither brake nor stay upright; the engine's own
	// value never drops below 0.5 on a living unit.
	constexpr float kMinimum = 0.1f;
	constexpr float kMaximum = 3.0f;

	constexpr bool IsAccepted(double multiplier) noexcept
	{
		// Compared as float, so a script's 0.1 is the same 0.1. NaN fails both.
		return static_cast<float>(multiplier) >= kMinimum && static_cast<float>(multiplier) <= kMaximum;
	}

	// Every site is the same compiled sequence, ending in the 5-byte call:
	//     mov   r, [ebp + disp]          8B 85|8D|95 disp32  or  8B 45|4D|55 disp8
	//     push  ecx                      51
	//     movss xmm0, [r + 0x200]        F3 0F 10 80|81|82 00 02 00 00
	//     movss [esp], xmm0              F3 0F 11 04 24
	//     call  target                   E8 rel32
	// r is the unit and +0x200 its health ratio, so disp is where the caller's
	// frame keeps the unit.
	constexpr std::size_t kBeforeCall = 20; // the disp32 form
	constexpr std::size_t kCallLength = 5;
	constexpr std::size_t kWindow = kBeforeCall + kCallLength;

	// window: kWindow bytes, starting kBeforeCall bytes before the call.
	inline bool DecodeSite(const std::uint8_t* window, std::uint32_t callAddress, std::uint32_t target,
		std::int32_t& unitFrameOffset) noexcept
	{
		const std::uint8_t* const call = window + kBeforeCall;
		std::uint32_t rel = 0;
		std::memcpy(&rel, call + 1, sizeof(rel));
		if (call[0] != 0xE8 || callAddress + static_cast<std::uint32_t>(kCallLength) + rel != target)
			return false;

		constexpr std::uint8_t kStore[] = { 0xF3, 0x0F, 0x11, 0x04, 0x24 };
		constexpr std::uint8_t kHealthOffset[] = { 0x00, 0x02, 0x00, 0x00 };
		if (std::memcmp(call - 5, kStore, sizeof(kStore)) != 0 || std::memcmp(call - 9, kHealthOffset, sizeof(kHealthOffset)) != 0)
			return false;
		const std::uint8_t reg = static_cast<std::uint8_t>(call[-10] - 0x80); // eax, ecx or edx
		if (call[-13] != 0xF3 || call[-12] != 0x0F || call[-11] != 0x10 || reg > 2 || call[-14] != 0x51)
			return false;

		if (call[-20] == 0x8B && call[-19] == 0x85 + reg * 8)
		{
			std::memcpy(&unitFrameOffset, call - 18, sizeof(unitFrameOffset));
			return unitFrameOffset < 0;
		}
		if (call[-17] == 0x8B && call[-16] == 0x45 + reg * 8)
		{
			unitFrameOffset = static_cast<std::int8_t>(call[-15]);
			return unitFrameOffset < 0;
		}
		return false;
	}
}
