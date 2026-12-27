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

// The unit flag arithmetic behind exu.SetRedField and exu.SetPhantomVir
// (Game/UnitEffects.cpp). No Windows, engine or Lua dependency, so tests/host
// can check it.

#include <cstdint>

namespace ExtraUtilities::StealthFlags
{
	// Bits of the flags word at +0x14 of a unit's root scene node (OBJ76).
	constexpr std::uint32_t kHidden = 0x00000001;     // shared by RED, VIR, Hide and the engine's cloak
	constexpr std::uint32_t kCloaked = 0x00000400;    // shared by VIR and the engine's cloak
	constexpr std::uint32_t kScriptHide = 0x10000000; // stock Lua Hide()
	constexpr std::uint32_t kRed = 0x20000000;        // RED Field is on
	constexpr std::uint32_t kVir = 0x40000000;        // Phantom VIR is on

	// What the stock items write to the root:
	//   RadarDamper  on  0x005B1D30  |= kRed | kHidden
	//                off 0x005B1D60  &= ~(kRed | kHidden)
	//   ImageRefract on  0x004F2D20  kHidden on every child part, cleared on the
	//                                root, then root |= kVir | kCloaked
	//                off 0x004F2D70  kHidden cleared everywhere,
	//                                root &= ~(kVir | kCloaked)
	// They ignore each other: a VIR going on or off ends the RED Field's kHidden.
	// Here the root keeps kHidden for as long as RED or Hide() still needs it.
	constexpr std::uint32_t WithSharedHidden(std::uint32_t root) noexcept
	{
		return (root & (kRed | kScriptHide)) != 0 ? root | kHidden : root & ~kHidden;
	}

	constexpr std::uint32_t RootWithRed(std::uint32_t root, bool on) noexcept
	{
		return WithSharedHidden(on ? root | kRed : root & ~kRed);
	}

	constexpr std::uint32_t RootWithVir(std::uint32_t root, bool on) noexcept
	{
		return WithSharedHidden(on ? root | kVir | kCloaked : root & ~(kVir | kCloaked));
	}
}
