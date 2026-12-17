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

// exu.pathing: path-grid footprint from collision faces for ODF-flagged
// buildings (pathBlock = "faces" | "none"). The stock code blocks the whole
// oriented SDF bbox of every building in the AI path grid (BlockCells); EXU
// redirects every call of BlockCells to a stub that runs the stock function
// and then recomputes, from scratch, the cells of any region a flagged object
// touches. Refresh() does the same for objects blocked before EXU loaded.
// Contract (shared with OpenShim): Docs/PATH_BLOCK.md.

#include <memory>
#include <utility>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace ExtraUtilities::PathBlock
{
	struct ObjectReport
	{
		char odf[16] = {};
		// Configured in the ODF, and what is in force (box while disabled or
		// when the faces could not be read).
		const char* configured = "box";
		const char* effective = "box";
		// Cells whose centre is inside the oriented bbox, and of those the
		// cells the effective mode blocks.
		int cellsInBox = 0;
		int cellsBlocked = 0;
		int triangles = 0;
		bool inGrid = false; // the object has a stock area record
	};

	struct Capabilities
	{
		bool available = false;  // qualified build
		int hookedSites = 0;     // BlockCells call sites redirected
		int hookSites = 0;       // call sites known
		bool gridReady = false;  // the path grid exists
		float cellSize = 0.0f;
		bool enabled = true;
		// OpenShim (or another module) detoured BlockCells: EXU hooks and
		// recomputes nothing; owner names who applies the footprints
		// ("exu", the detour's module, or "none").
		bool standDown = false;
		char owner[64] = {};
	};

	// World-space rectangle of a flagged object's footprint.

	struct WorldRect
	{
		float x0 = 0.0f, z0 = 0.0f, x1 = 0.0f, z1 = 0.0f;
	};

	// Game thread only.
	void ResetMissionState() noexcept;
	// Every object with pathBlock = "faces" in the grid, whoever applies the
	// footprints (EXU or OpenShim). Empty without a grid.
	std::vector<WorldRect> FacesRects();

	// Plan view of a tunnel piece, 1 m samples over its bounding box: the lowest
	// upward face (the floor) and the highest face, in metres from the object's origin. Padded
	// by kSteerReach on every side.
	struct TunnelShape
	{
		static constexpr float kNone = 1.0e9f;
		static constexpr int kFloorReach = 8;  // metres: the bore takes terrain queries
		static constexpr int kSteerReach = 22; // metres: the wall push reaches a unit
		float minX = 0.0f, minZ = 0.0f;
		int width = 0, depth = 0;
		std::vector<float> low, high; // kNone: no face here
		std::vector<float> roof;      // lowest underside above `low`, kNone: open
		std::vector<std::uint8_t> reach; // of the bore or ramp floor: bit 0 kFloorReach, bit 1 kSteerReach
	};

	// Space inside a "faces" object with ODF `tunnelTop` (metres above the
	// object's origin, usually negative). Terrain inside it does not count.
	struct TunnelVolume
	{
		float rightX = 1.0f, rightZ = 0.0f, frontX = 0.0f, frontZ = 1.0f;
		double positX = 0.0, positY = 0.0, positZ = 0.0;
		float minX = 0.0f, maxX = 0.0f, minZ = 0.0f, maxZ = 0.0f; // object-local
		double bottom = 0.0, top = 0.0;                           // world height
		WorldRect rect;
		std::shared_ptr<const TunnelShape> shape;

		bool ToLocal(double x, double z, double& lx, double& lz) const noexcept;
		// Sample index at a world position, -1 outside the bounding box.
		int SampleAt(double x, double z) const noexcept;
	};
	// reapply: also recompute the tunnels' own cells.
	std::vector<TunnelVolume> ReadTunnelVolumes(bool reapply = false);
	// The hooks already run with these tunnels.
	bool SameTunnels(const std::vector<TunnelVolume>& volumes) noexcept;
	// Notices tunnels that were destroyed, replaced or added (twice a second), or
	// cells rewritten while the upper level was in the grid. Never with it in.
	void PollTunnels(bool gridRewritten) noexcept;
	// TunnelVolume.cpp: hooks the terrain queries while the map has a volume.
	void SetTunnelVolumes(std::vector<TunnelVolume> volumes) noexcept;
	// Within kSteerReach of a bore or ramp, at any height.
	bool NearTunnel(double x, double z) noexcept;
	bool HasTunnels() noexcept;

	// The path grid has one level and rests on the tunnels' own cells. These are
	// the cells of the level above one tunnel (hill or deck), swapped in while a
	// second route is planned.
	struct UpperCells
	{
		WorldRect rect;
		std::vector<std::pair<std::size_t, std::uint8_t>> cells;
		std::vector<std::uint8_t> base; // the grid's own values while `in`
		bool in = false;
	};
	bool BuildUpperCells(const TunnelVolume& volume, const std::vector<TunnelVolume>& all, UpperCells& out);
	// Puts the upper level in the grid, or the grid's own values back. Pieces
	// share cells: take them out in the reverse order. False when someone wrote
	// to the cells meanwhile. replan: also drop the planner's strips there.
	bool SwapUpperCells(UpperCells& upper, bool in, bool replan) noexcept;

	// exu.PathOverObject (TunnelRoute.cpp): -1 automatic, 0 through, 1 over.
	void SetTunnelRoute(void* gameObject, int route);
	void ResetTunnelRoutes() noexcept;
	bool InstallTunnelRoutes(const std::vector<TunnelVolume>& volumes) noexcept;
	// The cell at x,z is blocked in the grid and open on the upper level.
	bool OpensAbove(const UpperCells& upper, double x, double z) noexcept;
	// Steering near a tunnel: false when the unit's route goes through (or it has
	// none), so no wall push. True when it is over or plans to go over: the push
	// then needs the cells of the upper level, swapped in by the first call and
	// out by the second. Calls nest.
	bool SwapSteeringLevel(void* unit, double x, double y, double z, bool enter) noexcept;
	void RefreshWallPush() noexcept;

	// exu.pathing.SetWallPush (WallPush.cpp): scales the steering push away
	// from blocked and cliff cells. 1 is stock, 0 is no push. `nearFaces` applies
	// within 15 m of a "faces" object, `everywhere` to all other places.
	// False when the build is unsupported or a call site is not stock.
	bool SetWallPush(float everywhere, float nearFaces) noexcept;
	void GetWallPush(float& everywhere, float& nearFaces) noexcept;
	// After the deferred patches are activated: logs the hook state and
	// re-applies flagged objects already in the grid (EXU usually loads after
	// the map PostLoad pass).
	void OnInit() noexcept;
	// Recomputes the regions of every flagged object. Returns how many flagged
	// objects were re-applied, or -1 when the grid or build is unavailable.
	int Refresh() noexcept;
	// false: flagged objects go back to the stock box (re-applied now).
	int SetEnabled(bool enabled) noexcept;
	bool IsEnabled() noexcept;
	bool GetObjectReport(void* gameObject, ObjectReport& out) noexcept;
	// ASCII dump of the grid around a world point. Empty when unavailable.
	std::string DumpGrid(float x, float z, float radius);
	void GetCapabilities(Capabilities& out) noexcept;

	// exu.pathing (PathBlockApi.cpp).
	int PathOverObject(lua_State* L);
	void Install(lua_State* L);
}
