// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

// GameObject ModeList layout (GOG 2.2.301), shared by exu.GetConstructionRigSelectionInfo
// (GameObject.cpp) and exu.GetSelectedBuildOption (ProducerScrap.cpp).
//   ModeList at GameObject +0x1A4: 11 mode values, enabledMask +0x2C, activeSlot +0x30
//   (FUN_0049f430 returns obj + 0x1a4; ModeList::SetActive FUN_004723b0 writes +0x30;
//   1.5 PDB 0x19C +8, verified via MODEPROBE 2026-07-14).
//   ConstructionRig::UpdateModeList 0x49D550 lists build items in slots 3..9;
//   Armory::UpdateModeList 0x472780 lists them in slots 1..5 (main page) or 1..9 (category pages).

#include "Util/SehGuard.h"

#include <cstddef>
#include <cstdint>

namespace ExtraUtilities::ModeListLayout
{
	constexpr std::size_t kOffset = 0x1A4;
	constexpr std::size_t kEnabledMaskOffset = kOffset + 0x2C;  // 0x1D0
	constexpr std::size_t kActiveSlotOffset = kOffset + 0x30;   // 0x1D4
	constexpr std::uint32_t kEntryCount = 11u;
	constexpr std::uint32_t kRigBuildFirstSlot = 3u;
	constexpr std::uint32_t kRigBuildLastSlot = 9u;
	constexpr std::uint32_t kArmoryBuildFirstSlot = 1u;
	constexpr std::uint32_t kArmoryBuildLastSlot = 9u;

	// activeMode is 0 when activeSlot is out of range. False only on a fault.
	inline bool TryReadActive(const void* obj, std::uint32_t& enabledMask, std::uint32_t& activeSlot, std::uint32_t& activeMode) noexcept
	{
		enabledMask = 0;
		activeSlot = 0xFFFFFFFFu;
		activeMode = 0;
		if (obj == nullptr) return false;
		__try
		{
			const auto* bytes = static_cast<const unsigned char*>(obj);
			enabledMask = *reinterpret_cast<const std::uint32_t*>(bytes + kEnabledMaskOffset);
			activeSlot = *reinterpret_cast<const std::uint32_t*>(bytes + kActiveSlotOffset);
			if (activeSlot < kEntryCount)
				activeMode = *reinterpret_cast<const std::uint32_t*>(bytes + kOffset + activeSlot * sizeof(std::uint32_t));
			return true;
		}
		__except (Seh::Filter(GetExceptionCode()))
		{
			enabledMask = 0;
			activeSlot = 0xFFFFFFFFu;
			activeMode = 0;
			return false;
		}
	}
}
