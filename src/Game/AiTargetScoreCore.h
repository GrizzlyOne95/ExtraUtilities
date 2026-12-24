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

#include <algorithm>
#include <cfloat>
#include <cmath>

// Turns a script's score in metres into the squared distance the engine's
// target search compares.
namespace ExtraUtilities::AiTargetScoreCore
{
	// The search drops a building (lane 2) past 70 m.
	constexpr float kBuildingRangeSq = 4900.0f;

	// The search also drops a value that reaches its own limits, so a penalty
	// would lose the target instead of ranking it last. Only `false` drops one:
	// a number stops just inside the limits.
	inline float ToEngineScore(double meters, float maxRangeSq, int lane)
	{
		float limit = FLT_MAX;
		if (std::isfinite(maxRangeSq) && maxRangeSq > 0.0f)
		{
			limit = std::nextafter(maxRangeSq, 0.0f);
		}
		if (lane == 2)
		{
			limit = (std::min)(limit, kBuildingRangeSq);
		}
		const double clamped = (std::max)(0.0, meters);
		return static_cast<float>((std::min)(clamped * clamped, static_cast<double>(limit)));
	}
}
