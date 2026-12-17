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

// What a driving artillery unit does next. No engine access, so host tests
// cover it. Times follow Battlezone II's MortarBikeProcess.
namespace ExtraUtilities::MobileArtillery::Core
{
	constexpr float kDefaultRange = 200.0f; // gmortar aiRange in Battlezone II
	constexpr float kCloseRange = 40.0f;    // nearer than this, attack like a tank
	constexpr float kCloseSeconds = 5.0f;
	constexpr float kStrafeSeconds = 3.0f;
	constexpr float kMissSeconds = 30.0f;   // without a hit, move closer
	constexpr float kCreepSeconds = 5.0f;
	constexpr float kCreepNearest = 75.0f;

	enum class Mode { Fire, Approach, Close, Creep };

	struct State
	{
		Mode mode = Mode::Fire;
		float until = 0.0f;       // end of Close or Creep
		float lastGood = 0.0f;    // last hit, or when firing began
		float strafeUntil = 0.0f;
		float strafe = 1.0f;
		float seenHitOnMe = 0.0f; // time stamp of the last shot already answered
	};

	struct Input
	{
		float now = 0.0f;
		float distance = 0.0f;
		float range = kDefaultRange;
		float hitOnMeAt = 0.0f;  // engine time stamps
		float hitOnHimAt = 0.0f; // 0 unless I hit this target
		bool outOfReach = false; // no firing solution a moment ago
	};

	inline void Begin(State& s, const Input& in)
	{
		s = {};
		s.lastGood = in.now;
		s.seenHitOnMe = in.hitOnMeAt;
		s.mode = in.distance > in.range ? Mode::Approach : Mode::Fire;
	}

	// True when the unit drives with the stock attack task, false when it stands
	// and fires its mortar.
	inline bool Step(State& s, const Input& in)
	{
		s.lastGood = (std::max)(s.lastGood, in.hitOnHimAt);
		switch (s.mode)
		{
		case Mode::Approach:
			if (in.distance <= in.range * 0.95f)
			{
				s.mode = Mode::Fire;
				s.lastGood = in.now;
			}
			break;
		case Mode::Close:
			if (in.now >= s.until)
			{
				s.mode = Mode::Fire;
				s.lastGood = in.now;
			}
			break;
		case Mode::Creep:
			if (in.now >= s.until || in.distance <= kCreepNearest)
			{
				s.mode = Mode::Fire;
				s.lastGood = in.now;
			}
			break;
		case Mode::Fire:
			break;
		}
		if (s.mode == Mode::Fire)
		{
			if (in.distance < kCloseRange)
			{
				s.mode = Mode::Close;
				s.until = in.now + kCloseSeconds;
			}
			else if (in.distance > in.range * 1.1f)
			{
				s.mode = Mode::Approach;
			}
			else if (in.outOfReach || in.now - s.lastGood > kMissSeconds)
			{
				const bool distant = in.distance > kCreepNearest;
				s.mode = distant ? Mode::Creep : Mode::Close;
				s.until = in.now + (distant ? kCreepSeconds : kCloseSeconds);
			}
		}
		if (in.hitOnMeAt > s.seenHitOnMe)
		{
			s.seenHitOnMe = in.hitOnMeAt;
			if (in.now >= s.strafeUntil) // a new dodge, the other way
			{
				s.strafe = -s.strafe;
				s.strafeUntil = in.now + kStrafeSeconds;
			}
		}
		return s.mode != Mode::Fire;
	}

	inline float Strafe(const State& s, float now)
	{
		return s.mode == Mode::Fire && now < s.strafeUntil ? s.strafe : 0.0f;
	}
}
