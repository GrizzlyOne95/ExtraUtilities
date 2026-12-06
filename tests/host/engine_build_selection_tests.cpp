/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * Extra Utilities is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
 * or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public
 * License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

// Runtime build selection for the engine-address catalog: the executable's PE
// time-date stamp picks a build's table, an unknown stamp leaves every address
// 0, an overlay entry that is missing reads 0 instead of the base value, and
// the base build's table is exactly the 2.2.301 constants EXU compiled in
// before multi-build support.

#include "Util/EngineBuildSelection.h"
#include "Util/AddressBytes.h"
#include "HostTest.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace EA = ExtraUtilities::EngineAddresses;

namespace
{
	constexpr uint32_t kSteamGog2301Stamp = 0x58D9D6CCu;

	bool AllZero(const uintptr_t* table)
	{
		for (unsigned i = 0; i < EA::kEntryCount; ++i)
		{
			if (table[i] != 0u)
			{
				return false;
			}
		}
		return true;
	}

	void TestStartsUnselected()
	{
		// Before EngineBuildSelection.cpp runs (it is not linked here) every
		// address reads 0 and no build is selected.
		HostTest::Expect(EA::SelectedBuild() == EA::kNoBuild, "no build selected before selection runs");
		HostTest::Expect(AllZero(EA::g_activeTable), "active table is all zero before selection");
		HostTest::Expect(EA::Lua::dummynode == 0u, "named address reads 0 before selection");
	}

	void TestBaseBuildIsFirst()
	{
		HostTest::Expect(EA::kBuildCount >= 1, "catalog names at least the base build");
		HostTest::Expect(std::string(EA::kBuilds[0].label) == EA::kCatalogVersion, "base build is the catalog version");
		HostTest::Expect(EA::kBuilds[0].present == EA::kEntryCount, "base build has every entry");
		HostTest::Expect(EA::FindBuild(EA::kBuilds, EA::kBuildCount, kSteamGog2301Stamp) == 0,
			"Steam/GOG 2.2.301 stamp selects the base build");
	}

	void TestBaseTableMatchesFrozenConstants()
	{
		HostTest::Expect(EA::SelectBuild(kSteamGog2301Stamp) == 0, "SelectBuild picks the base build");
		HostTest::Expect(std::string(EA::SelectedBuildLabel()) == "2.2.301", "selected label is 2.2.301");

		unsigned checked = 0;
#define EXU_BASELINE(group, name, address)                                                           \
	++checked;                                                                                       \
	HostTest::Expect(EA::group::name == static_cast<uintptr_t>(address),                             \
		"base build " #group "::" #name " differs from the frozen 2.2.301 constant");
#include "engine_addresses_baseline.inc"
#undef EXU_BASELINE
		HostTest::Expect(checked == EA::kEntryCount, "frozen baseline covers every catalog entry");
		HostTest::Expect(EA::AllPresent(EA::Lua::dummynode, EA::Lua::setnodevector), "base addresses are present");
	}

	void TestAddressBytes()
	{
		// Guard bytes built from the selected base build equal the literals
		// they replaced (OverlaySuppression's pause-wrapper exit preimage).
		EA::SelectBuild(kSteamGog2301Stamp);
		const std::array<uint8_t, 7> built = ExtraUtilities::AddressBytes::With(
			std::array<uint8_t, 7>{ 0xC6, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00 }, 2, EA::GameUI::PauseWrapperActive);
		const std::array<uint8_t, 7> literal = { 0xC6, 0x05, 0x2B, 0x81, 0x91, 0x00, 0x00 };
		HostTest::Expect(built == literal, "AddressBytes::With rebuilds the 2.2.301 preimage");

		const std::vector<uint8_t> vec = ExtraUtilities::AddressBytes::With(
			{ 0xB9, 0x00, 0x00, 0x00, 0x00, 0xE8 }, 1, 0x0097838Cu);
		HostTest::Expect(vec == std::vector<uint8_t>{ 0xB9, 0x8C, 0x83, 0x97, 0x00, 0xE8 }, "vector form writes little-endian");

		const std::array<int, 3> clipped = ExtraUtilities::AddressBytes::With(std::array<int, 3>{ -1, -1, -1 }, 1, 0x11223344u);
		HostTest::Expect(clipped == std::array<int, 3>{ -1, 0x44, 0x33 }, "address bytes never write past the end");
		EA::SelectBuild(0u);
	}

	void TestUnknownStampFailsClosed()
	{
		EA::SelectBuild(kSteamGog2301Stamp);
		HostTest::Expect(EA::SelectBuild(0x12345678u) == EA::kNoBuild, "unknown stamp selects nothing");
		HostTest::Expect(AllZero(EA::g_activeTable), "unknown stamp clears every address");
		HostTest::Expect(EA::Lua::setnodevector == 0u, "named address reads 0 for an unknown build");
		HostTest::Expect(std::string(EA::SelectedBuildLabel()) == "unknown", "unknown build label");
		HostTest::Expect(!EA::AllPresent(EA::Lua::setnodevector), "AllPresent fails for a missing address");
		HostTest::Expect(EA::SelectBuild(0u) == EA::kNoBuild, "stamp 0 (unreadable header) selects nothing");
	}

	void TestCompleteness()
	{
		HostTest::Expect(EA::IsComplete(EA::kBuilds[0]), "the base build is complete");

		std::vector<uintptr_t> table(EA::kEntryCount, 0x00401000u);
		const uint32_t stamps[] = { 0x22222222u };
		const EA::BuildAddresses complete = { "full", stamps, 1, table.data(), EA::kEntryCount, true, nullptr, 0 };
		HostTest::Expect(EA::IsComplete(complete), "an overlay with every entry is supported");

		table[7] = 0u;
		const char* const oneMissing[] = { "Group::Seventh" };
		const EA::BuildAddresses partial = { "2.2.302", stamps, 1, table.data(), EA::kEntryCount - 1, false, oneMissing, 1 };
		HostTest::Expect(!EA::IsComplete(partial), "an overlay with one null entry is unsupported");

		char summary[256];
		HostTest::Expect(std::string(EA::FormatMissingSummary(partial, summary, sizeof(summary))) ==
			"build 2.2.302 is unsupported: 1 engine address(es) missing: Group::Seventh",
			"missing summary names the entry");

		const char* const many[] = { "A::a", "A::b", "A::c", "A::d", "A::e", "A::f", "A::g", "A::h", "A::i", "A::j", "A::k", "A::l" };
		const EA::BuildAddresses lots = { "x", stamps, 1, table.data(), EA::kEntryCount - 12, false, many, 12 };
		HostTest::Expect(std::string(EA::FormatMissingSummary(lots, summary, sizeof(summary))) ==
			"build x is unsupported: 12 engine address(es) missing: A::a, A::b, A::c, A::d, A::e, A::f, A::g, A::h, A::i, A::j and 2 more",
			"missing summary caps the list and counts the rest");

		char tiny[8];
		EA::FormatMissingSummary(lots, tiny, sizeof(tiny));
		HostTest::Expect(std::string(tiny) == "build x", "missing summary truncates safely");
	}

	void TestOverlaySelection()
	{
		// Synthetic catalog: base build plus one overlay that moved entry 0,
		// dropped entry 1, and knows two stamps.
		std::vector<uintptr_t> base(EA::kEntryCount, 0x00401000u);
		std::vector<uintptr_t> overlay(EA::kEntryCount, 0x00402000u);
		overlay[0] = 0x00500000u;
		overlay[1] = 0u; // missing on the overlay build
		const uint32_t baseStamps[] = { 0x11111111u };
		const uint32_t overlayStamps[] = { 0x22222222u, 0x33333333u };
		const char* const overlayMissing[] = { "Lua::setnodevector" };
		const EA::BuildAddresses builds[] = {
			{ "base", baseStamps, 1, base.data(), EA::kEntryCount, true, nullptr, 0 },
			{ "next", overlayStamps, 2, overlay.data(), EA::kEntryCount - 1, false, overlayMissing, 1 },
		};

		std::vector<uintptr_t> active(EA::kEntryCount, 0xDEADBEEFu);
		HostTest::Expect(EA::SelectBuildInto(builds, 2, 0x33333333u, active.data()) == 1, "second overlay stamp selects the overlay");
		HostTest::Expect(active[0] == 0x00500000u, "overlay entry takes the overlay address");
		HostTest::Expect(active[1] == 0u, "missing overlay entry reads 0, not the base address");
		HostTest::Expect(active[2] == 0x00402000u, "other overlay entries come from the overlay table");

		HostTest::Expect(EA::SelectBuildInto(builds, 2, 0x11111111u, active.data()) == 0, "base stamp selects the base");
		HostTest::Expect(active[1] == 0x00401000u, "base build keeps its own address");

		HostTest::Expect(EA::SelectBuildInto(builds, 2, 0x44444444u, active.data()) == EA::kNoBuild, "unknown stamp with overlays");
		HostTest::Expect(AllZero(active.data()), "unknown stamp with overlays clears every address");
	}
}

int main()
{
	TestStartsUnselected();
	TestBaseBuildIsFirst();
	TestBaseTableMatchesFrozenConstants();
	TestAddressBytes();
	TestUnknownStampFailsClosed();
	TestCompleteness();
	TestOverlaySelection();
	return HostTest::Finish("engine build selection");
}
