/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more
 * details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include <cstddef>

// Pure vtable-slot lookup and dispatch helpers for Ogre::ParticleEmitter
// virtual calls. No Windows or Ogre headers, so host tests can exercise the
// fail-closed contract directly.
namespace ExtraUtilities::OgreAbi
{
	// Ogre 1.10's exported ParticleEmitter primary vftable has 68 entries
	// (setDirection is slot 12) followed by a null slot.
	constexpr std::size_t kMaxParticleEmitterVtableSlots = 68;

	// Scans baseVtable[0..maxSlots-1] (stopping at the first null entry) for
	// baseMethod. Succeeds only when baseMethod appears exactly once; missing
	// or ambiguous matches fail closed. Caller must hold SEH when reading an
	// engine module's vftable.
	inline bool FindUniqueVtableSlot(
		const void* const* baseVtable,
		const void* baseMethod,
		std::size_t maxSlots,
		std::size_t& outSlot) noexcept
	{
		outSlot = 0;
		if (baseVtable == nullptr || baseMethod == nullptr || maxSlots == 0)
		{
			return false;
		}

		bool found = false;
		std::size_t matchedSlot = 0;
		for (std::size_t i = 0; i < maxSlots; ++i)
		{
			const void* entry = baseVtable[i];
			if (entry == nullptr)
			{
				break;
			}
			if (entry == baseMethod)
			{
				if (found)
				{
					return false;
				}
				found = true;
				matchedSlot = i;
			}
		}

		if (!found)
		{
			return false;
		}

		outSlot = matchedSlot;
		return true;
	}

	// Reads slot from an object's primary vtable (offset 0). Returns null if
	// the object or its vtable pointer is null. Caller must hold SEH when
	// reading engine objects.
	inline const void* ReadPrimaryVtableEntryUnsafe(const void* object, std::size_t slot) noexcept
	{
		if (object == nullptr)
		{
			return nullptr;
		}

		const void* const* vtable = *reinterpret_cast<const void* const* const*>(object);
		if (vtable == nullptr)
		{
			return nullptr;
		}

		return vtable[slot];
	}
}
