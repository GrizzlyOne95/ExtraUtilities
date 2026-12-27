/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

// exu.SetRedField and exu.SetPhantomVir: same bits as the stock items, in any
// order, without undoing each other or Hide().

#include "Game/StealthFlagsCore.h"
#include "HostTest.h"

#include <cstdint>

#define CHECK(cond) HostTest::Expect((cond), #cond)

using namespace ExtraUtilities::StealthFlags;

int main()
{
	constexpr std::uint32_t kOther = 0x00001010; // unrelated bits stay

	// Alone, each writes what the stock item writes.
	CHECK(RootWithRed(kOther, true) == (kOther | 0x20000001));
	CHECK(RootWithVir(kOther, true) == (kOther | 0x40000400));
	CHECK(RootWithRed(kOther | 0x20000001, false) == kOther);
	CHECK(RootWithVir(kOther | 0x40000400, false) == kOther);

	// Both, in either order.
	const std::uint32_t both = kOther | 0x60000401;
	CHECK(RootWithVir(RootWithRed(kOther, true), true) == both);
	CHECK(RootWithRed(RootWithVir(kOther, true), true) == both);
	CHECK(RootWithVir(both, false) == (kOther | 0x20000001));
	CHECK(RootWithRed(both, false) == (kOther | 0x40000400));

	// Hide() keeps its bits through both.
	const std::uint32_t hidden = kOther | kScriptHide | kHidden;
	CHECK(RootWithRed(RootWithRed(hidden, true), false) == hidden);
	CHECK(RootWithVir(RootWithVir(hidden, true), false) == hidden);

	// Repeats change nothing.
	CHECK(RootWithRed(both, true) == both);
	CHECK(RootWithVir(both, true) == both);
	CHECK(RootWithVir(kOther, false) == kOther);
	return HostTest::Finish("stealth flags");
}
