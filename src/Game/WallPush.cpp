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

// exu.pathing.SetWallPush. Redux halved the path-grid cell to 5 m but kept the
// push per cell, so AddCliffForce can outweigh the pull towards the goal in
// narrow places. The stub calls the engine function (or whatever detours its
// entry, such as OpenShim's LegacyCliffAvoidance) and scales what it changed.

#include "Game/PathBlock.h"

#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "bzr.h"

#include <Windows.h>

#include <cstring>
#include <vector>

namespace ExtraUtilities::PathBlock
{
	namespace
	{
		namespace Addr = EngineAddresses::PathBlock;

		using AddCliffForceFn = void(__cdecl*)(void* unit, const float* goal, float range, float* force);

		constexpr float kNearMetres = 15.0f;
		constexpr DWORD kZoneRefreshMs = 1000;

		float g_everywhere = 1.0f;
		float g_nearFaces = 1.0f;
		std::vector<WorldRect> g_zones;
		DWORD g_zonesAt = 0;
		bool g_zonesRead = false;

		void __cdecl WallPushStub(void* unit, const float* goal, float range, float* force);

		std::vector<std::uint8_t> CallTo(std::uintptr_t site)
		{
			const std::int32_t rel = static_cast<std::int32_t>(
				reinterpret_cast<std::uintptr_t>(&WallPushStub) - (site + 5u));
			std::vector<std::uint8_t> bytes(5);
			bytes[0] = 0xE8;
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		InlinePatch g_sites[] = {
			InlinePatch(Addr::WallPushCallA, CallTo(Addr::WallPushCallA), BasicPatch::Status::INACTIVE, { 0xE8, 0xE5, 0x5F, 0xFB, 0xFF }),
			InlinePatch(Addr::WallPushCallB, CallTo(Addr::WallPushCallB), BasicPatch::Status::INACTIVE, { 0xE8, 0xF6, 0xA2, 0xE6, 0xFF }),
			InlinePatch(Addr::WallPushCallGoto, CallTo(Addr::WallPushCallGoto), BasicPatch::Status::INACTIVE, { 0xE8, 0xB7, 0x52, 0xE6, 0xFF }),
			InlinePatch(Addr::WallPushCallC, CallTo(Addr::WallPushCallC), BasicPatch::Status::INACTIVE, { 0xE8, 0xB0, 0x1A, 0xE6, 0xFF }),
			InlinePatch(Addr::WallPushCallD, CallTo(Addr::WallPushCallD), BasicPatch::Status::INACTIVE, { 0xE8, 0x60, 0x0E, 0xE6, 0xFF }),
			InlinePatch(Addr::WallPushCallE, CallTo(Addr::WallPushCallE), BasicPatch::Status::INACTIVE, { 0xE8, 0xE0, 0x09, 0xE6, 0xFF }),
			InlinePatch(Addr::WallPushCallF, CallTo(Addr::WallPushCallF), BasicPatch::Status::INACTIVE, { 0xE8, 0xF1, 0xF9, 0xE5, 0xFF }),
		};

		void RefreshZones() noexcept
		{
			const DWORD now = GetTickCount();
			if (g_zonesRead && now - g_zonesAt < kZoneRefreshMs)
				return;
			g_zonesRead = true;
			g_zonesAt = now;
			try
			{
				g_zones = FacesRects();
			}
			catch (...)
			{
				g_zones.clear();
			}
		}

		bool ReadPositionSeh(void* unit, float& x, float& y, float& z) noexcept
		{
			__try
			{
				const BZR::GameObject* object = static_cast<const BZR::GameObject*>(unit);
				x = static_cast<float>(object->pos.x);
				y = static_cast<float>(object->pos.y);
				z = static_cast<float>(object->pos.z);
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		float ScaleFor(void* unit) noexcept
		{
			if (g_everywhere == g_nearFaces)
				return g_everywhere;
			float x = 0.0f;
			float y = 0.0f;
			float z = 0.0f;
			if (!ReadPositionSeh(unit, x, y, z))
				return g_everywhere;
			RefreshZones();
			for (const WorldRect& r : g_zones)
			{
				if (x >= r.x0 - kNearMetres && x <= r.x1 + kNearMetres &&
					z >= r.z0 - kNearMetres && z <= r.z1 + kNearMetres)
					return g_nearFaces;
			}
			return g_everywhere;
		}

		void __cdecl WallPushStub(void* unit, const float* goal, float range, float* force)
		{
			const auto original = reinterpret_cast<AddCliffForceFn>(static_cast<std::uintptr_t>(Addr::AddCliffForce));
			float x = 0.0f;
			float y = 0.0f;
			float z = 0.0f;
			if (HasTunnels() && ReadPositionSeh(unit, x, y, z) && NearTunnel(x, z))
			{
				// Inside, the push pins a unit in the narrow bore; there is none.
				if (SwapSteeringLevel(unit, x, y, z, true))
				{
					__try
					{
						original(unit, goal, range, force);
					}
					__finally
					{
						SwapSteeringLevel(unit, x, y, z, false);
					}
				}
				return;
			}
			const float scale = ScaleFor(unit);
			if (scale <= 0.0f)
				return;
			const float before[3] = { force[0], force[1], force[2] };
			original(unit, goal, range, force);
			if (scale < 1.0f)
			{
				for (int i = 0; i < 3; ++i)
					force[i] = before[i] + (force[i] - before[i]) * scale;
			}
		}
	}

	void RefreshWallPush() noexcept { SetWallPush(g_everywhere, g_nearFaces); }

	bool SetWallPush(float everywhere, float nearFaces) noexcept
	{
		try
		{
			g_everywhere = everywhere;
			g_nearFaces = nearFaces;
			g_zones.clear();
			g_zonesRead = false;
			const bool stock = everywhere == 1.0f && nearFaces == 1.0f && !HasTunnels();
			if (!RuntimeGate::IsSupported())
				return stock;
			int active = 0;
			for (InlinePatch& site : g_sites)
			{
				const auto wanted = stock ? BasicPatch::Status::INACTIVE : BasicPatch::Status::ACTIVE;
				if (site.IsActive() == stock)
					site.SetStatus(wanted);
				if (site.IsActive())
					++active;
			}
			if (stock)
				return true;
			Logging::LogMessage("exu: pathing: wall push %.2f everywhere, %.2f near tunnels; %d/%d call sites",
				everywhere, nearFaces, active, static_cast<int>(sizeof(g_sites) / sizeof(g_sites[0])));
			return active == static_cast<int>(sizeof(g_sites) / sizeof(g_sites[0]));
		}
		catch (...)
		{
			Seh::LogCurrentCppException("exu.pathing SetWallPush");
			return false;
		}
	}

	void GetWallPush(float& everywhere, float& nearFaces) noexcept
	{
		everywhere = g_everywhere;
		nearFaces = g_nearFaces;
	}
}
