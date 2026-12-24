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
#include <cstdint>
#include <vector>

// The engine's objective list: a count, then up to 32 object pointers.
// SetObjectiveOff moves the last object into the freed slot, so a script that
// clears objectives while it walks the live list misses some of them.
// ObjectiveObjects() therefore walks a copy.
namespace ExtraUtilities::ObjectiveListCore
{
	constexpr std::size_t kSlotCount = 32;

	// toHandle(object, outHandle) returns false for an object to leave out.
	template <typename Object, typename ToHandle>
	std::vector<std::uint32_t> Copy(std::uint32_t count, Object* const* slots, ToHandle toHandle)
	{
		std::vector<std::uint32_t> handles;
		const std::size_t used = count < kSlotCount ? count : kSlotCount;
		for (std::size_t i = 0; i < used; ++i)
		{
			std::uint32_t handle = 0;
			if (slots[i] != nullptr && toHandle(slots[i], handle) && handle != 0)
			{
				handles.push_back(handle);
			}
		}
		return handles;
	}
}
