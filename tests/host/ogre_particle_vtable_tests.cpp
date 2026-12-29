// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
#include "Ogre/OgreParticleVtable.h"

#include <cassert>
#include <cstddef>
#include <iostream>

using namespace ExtraUtilities::OgreAbi;

namespace
{
	struct Vec3
	{
		float x, y, z;
	};

	void DummySlot0() {}
	void DummySlot1() {}
	void BaseSetDirection(void* self, const Vec3& dir)
	{
		*static_cast<int*>(self) = static_cast<int>(dir.x) + 100;
	}
	void AreaSetDirection(void* self, const Vec3& dir)
	{
		*static_cast<int*>(self) = static_cast<int>(dir.x) + 200;
	}

	struct FakeEmitter
	{
		const void* const* vtable;
		int tag;
	};
}

int main()
{
	const void* const baseVtable[] = {
		reinterpret_cast<const void*>(&DummySlot0),
		reinterpret_cast<const void*>(&DummySlot1),
		reinterpret_cast<const void*>(&BaseSetDirection),
		nullptr,
		reinterpret_cast<const void*>(&BaseSetDirection),
	};

	// Unique match before null terminator.
	std::size_t slot = 99;
	assert(FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&BaseSetDirection), 5, slot));
	assert(slot == 2);

	// Slot 0 match works too.
	assert(FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&DummySlot0), 5, slot));
	assert(slot == 0);

	// Missing method fails closed and resets outSlot.
	slot = 99;
	assert(!FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&AreaSetDirection), 5, slot));
	assert(slot == 0);

	// Null inputs and zero scan bound fail closed.
	assert(!FindUniqueVtableSlot(nullptr, reinterpret_cast<const void*>(&BaseSetDirection), 5, slot));
	assert(!FindUniqueVtableSlot(baseVtable, nullptr, 5, slot));
	assert(!FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&BaseSetDirection), 0, slot));

	// Scan stops at maxSlots before the target.
	assert(!FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&BaseSetDirection), 2, slot));

	// Duplicate match fails closed.
	const void* const dupVtable[] = {
		reinterpret_cast<const void*>(&DummySlot0),
		reinterpret_cast<const void*>(&BaseSetDirection),
		reinterpret_cast<const void*>(&BaseSetDirection),
		nullptr,
	};
	assert(!FindUniqueVtableSlot(dupVtable, reinterpret_cast<const void*>(&BaseSetDirection), 4, slot));

	// Primary vtable entry reads and virtual dispatch: point emitter runs base,
	// area emitter runs its override at the verified slot.
	assert(ReadPrimaryVtableEntryUnsafe(nullptr, 2) == nullptr);
	FakeEmitter nullVptr{ nullptr, 0 };
	assert(ReadPrimaryVtableEntryUnsafe(&nullVptr, 2) == nullptr);

	const void* const areaVtable[] = {
		reinterpret_cast<const void*>(&DummySlot0),
		reinterpret_cast<const void*>(&DummySlot1),
		reinterpret_cast<const void*>(&AreaSetDirection),
		nullptr,
	};

	FakeEmitter pointEmitter{ baseVtable, 0 };
	FakeEmitter areaEmitter{ areaVtable, 0 };

	assert(FindUniqueVtableSlot(baseVtable, reinterpret_cast<const void*>(&BaseSetDirection), kMaxParticleEmitterVtableSlots, slot));
	assert(slot == 2);

	using SetDirFn = void(*)(void*, const Vec3&);
	const auto pointEntry = reinterpret_cast<SetDirFn>(ReadPrimaryVtableEntryUnsafe(&pointEmitter, slot));
	const auto areaEntry = reinterpret_cast<SetDirFn>(ReadPrimaryVtableEntryUnsafe(&areaEmitter, slot));
	assert(pointEntry != nullptr && areaEntry != nullptr);

	const Vec3 dir{ 5.0f, 0.0f, 0.0f };
	pointEntry(&pointEmitter.tag, dir);
	areaEntry(&areaEmitter.tag, dir);
	assert(pointEmitter.tag == 105);
	assert(areaEmitter.tag == 205);

	std::cout << "PASS: Ogre particle emitter vtable slot discovery and virtual dispatch\n";
	return 0;
}
