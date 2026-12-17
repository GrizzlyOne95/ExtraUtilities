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

// Tunnels under real terrain. Redux has one terrain height per x,z, so a hill
// over a tunnel would lift every unit inside it to the surface. While the map
// has an object with ODF `tunnelTop`:
//  - the shared floor query (units, pilots, debris) skips the terrain for a
//    position inside a tunnel and finds the tunnel's own floor;
//  - terrain rays ignore hits inside a tunnel (the step at its mouth).
// The engine's terrain faces are one-sided, so rays fired up from inside need
// nothing.

#include "Game/PathBlock.h"

#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "bzr.h"

#include <Windows.h>

#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

namespace ExtraUtilities::PathBlock
{
	namespace
	{
		namespace Addr = EngineAddresses::PathBlock;

		using CellHitFn = int(__cdecl*)(int cx, int cz, double x, double y, double z,
			float dx, float dy, float dz, float* t, float* normal);

		// Units reach a little below the modelled floor when they bounce.
		constexpr double kBelowFloor = 4.0;

		std::vector<TunnelVolume> g_volumes;
		std::uintptr_t g_heightAndNormal = 0;

		const TunnelVolume* VolumeAt(double x, double y, double z) noexcept
		{
			for (const TunnelVolume& v : g_volumes)
			{
				if (y > v.top || y < v.bottom - kBelowFloor)
					continue;
				const double det = static_cast<double>(v.rightX) * v.frontZ - static_cast<double>(v.frontX) * v.rightZ;
				if (!(std::fabs(det) > 1.0e-9))
					continue;
				const double dx = x - v.positX;
				const double dz = z - v.positZ;
				const double lx = (v.frontZ * dx - v.frontX * dz) / det;
				const double lz = (v.rightX * dz - v.rightZ * dx) / det;
				if (lx >= v.minX && lx <= v.maxX && lz >= v.minZ && lz <= v.maxZ)
					return &v;
			}
			return nullptr;
		}

		// The floor query keeps the highest building floor above this height, so
		// the tunnel's lowest point lets its own floor win.
		bool __cdecl TunnelFloor(double x, double y, double z, float* height, float* normal)
		{
			const TunnelVolume* v = VolumeAt(x, y, z);
			if (v == nullptr)
				return false;
			if (height != nullptr)
				*height = static_cast<float>(v->bottom);
			if (normal != nullptr)
			{
				normal[0] = 0.0f;
				normal[1] = 1.0f;
				normal[2] = 0.0f;
			}
			return true;
		}

		// Stands in for HeightAndNormal(x, z, height, normal) inside 0x00444F70,
		// whose frame (ebp) still holds the caller's x, y, z.
		void __declspec(naked) FloorHeightStub()
		{
			__asm
			{
				push dword ptr [esp + 0x18]   // normal
				push dword ptr [esp + 0x18]   // height (esp moved by 4)
				push dword ptr [ebp + 0x20]
				push dword ptr [ebp + 0x1C]
				push dword ptr [ebp + 0x18]
				push dword ptr [ebp + 0x14]
				push dword ptr [ebp + 0x10]
				push dword ptr [ebp + 0x0C]
				call TunnelFloor
				add esp, 0x20
				test al, al
				jz stock
				ret
			stock:
				jmp dword ptr [g_heightAndNormal]
			}
		}

		int __cdecl CellHitStub(int cx, int cz, double x, double y, double z,
			float dx, float dy, float dz, float* t, float* normal)
		{
			const auto original = reinterpret_cast<CellHitFn>(static_cast<std::uintptr_t>(Addr::TerrainCellHit));
			const float tBefore = t != nullptr ? *t : 0.0f;
			float nBefore[3] = {};
			if (normal != nullptr)
				std::memcpy(nBefore, normal, sizeof(nBefore));
			const int hit = original(cx, cz, x, y, z, dx, dy, dz, t, normal);
			if (hit == 0 || t == nullptr)
				return hit;
			const double size = *reinterpret_cast<const float*>(Addr::GridSize);
			if (VolumeAt((x + static_cast<double>(dx) * *t) * size,
					(y + static_cast<double>(dy) * *t) * size,
					(z + static_cast<double>(dz) * *t) * size) == nullptr)
				return hit;
			*t = tBefore;
			if (normal != nullptr)
				std::memcpy(normal, nBefore, sizeof(nBefore));
			return 0;
		}

		std::vector<std::uint8_t> CallTo(std::uintptr_t site, const void* target)
		{
			const std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(target) - (site + 5u));
			std::vector<std::uint8_t> bytes(5);
			bytes[0] = 0xE8;
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		InlinePatch g_sites[] = {
			InlinePatch(Addr::FloorHeightCall, CallTo(Addr::FloorHeightCall, &FloorHeightStub), BasicPatch::Status::INACTIVE, { 0xE8, 0x75, 0x07, 0x34, 0x00 }),
			InlinePatch(Addr::CellHitCallA, CallTo(Addr::CellHitCallA, &CellHitStub), BasicPatch::Status::INACTIVE, { 0xE8, 0x4B, 0xF7, 0xFF, 0xFF }),
			InlinePatch(Addr::CellHitCallB, CallTo(Addr::CellHitCallB, &CellHitStub), BasicPatch::Status::INACTIVE, { 0xE8, 0xC1, 0xF6, 0xFF, 0xFF }),
			InlinePatch(Addr::CellHitCallC, CallTo(Addr::CellHitCallC, &CellHitStub), BasicPatch::Status::INACTIVE, { 0xE8, 0xF5, 0xF5, 0xFF, 0xFF }),
			InlinePatch(Addr::CellHitCallD, CallTo(Addr::CellHitCallD, &CellHitStub), BasicPatch::Status::INACTIVE, { 0xE8, 0x6B, 0xF5, 0xFF, 0xFF }),
		};
	}

	void SetTunnelVolumes(std::vector<TunnelVolume> volumes) noexcept
	{
		try
		{
			const bool wanted = !volumes.empty() && RuntimeGate::IsSupported();
			g_heightAndNormal = static_cast<std::uintptr_t>(Addr::HeightAndNormal);
			g_volumes = std::move(volumes);
			int active = 0;
			for (InlinePatch& site : g_sites)
			{
				if (site.IsActive() != wanted)
					site.SetStatus(wanted ? BasicPatch::Status::ACTIVE : BasicPatch::Status::INACTIVE);
				if (site.IsActive())
					++active;
			}
			if (!wanted)
				return;
			Logging::LogMessage("exu: pathing: %d tunnel volume(s), %d/%d terrain query sites hooked",
				static_cast<int>(g_volumes.size()), active, static_cast<int>(sizeof(g_sites) / sizeof(g_sites[0])));
		}
		catch (...)
		{
			Seh::LogCurrentCppException("exu.pathing tunnel volumes");
		}
	}
}
