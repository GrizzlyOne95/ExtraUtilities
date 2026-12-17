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

// Artillery that drives: Battlezone II's mortar bike AI for an ODF with
// ArtilleryFriend/ArtilleryEnemy AI and [GameObjectClass] mobileArtillery = 1.
// See Docs/MOBILE_ARTILLERY.md.
namespace ExtraUtilities::MobileArtillery
{
	void OnInit() noexcept;
	void ResetMissionState() noexcept;
}
