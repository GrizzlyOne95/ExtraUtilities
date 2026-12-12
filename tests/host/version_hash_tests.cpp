// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#include "Util/VersionHash.h"
#include "HostTest.h"

int main()
{
	using ExtraUtilities::VersionHash::Fnv1a;
	using HostTest::Expect;

	// Published 32-bit FNV-1a vectors: this has to match OpenShim's
	// HashVersionString byte for byte, or no two players ever match.
	Expect(Fnv1a("") == 0x811C9DC5u, "empty string is the FNV offset basis");
	Expect(Fnv1a("a") == 0xE40C292Cu, "FNV-1a of \"a\"");
	Expect(Fnv1a("foobar") == 0xBF9CF968u, "FNV-1a of \"foobar\"");
	Expect(Fnv1a(nullptr) == Fnv1a(""), "null hashes like the empty string");
	Expect(Fnv1a("1.3.6") != Fnv1a("1.3.7"), "neighbouring versions differ");
	static_assert(Fnv1a("1.3.6") == Fnv1a("1.3.6"), "usable at compile time");
	Expect(Fnv1a("\xE9") == ((2166136261u ^ 0xE9u) * 16777619u), "bytes are unsigned");

	return HostTest::Finish("version hash");
}
