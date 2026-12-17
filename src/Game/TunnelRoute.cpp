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

// Two levels at a tunnel. The path grid has one, and rests on the tunnels' own
// cells. A ground path that passes near a tunnel is planned twice: on the grid
// as it is, and with the cells of the level above swapped in. Below ground the
// first route is used, on top the second, elsewhere the shorter one. Plans are
// plain points, so the route itself does not depend on the swapped cells. The
// code that follows it does: it checks the unit's own cell, the next point and
// the line to it, and pushes the unit off walls. So a unit that is above a
// tunnel, or on its way over one, runs its whole AI step on the upper cells.

#include "Game/PathBlock.h"

#include "InlinePatch.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "bzr.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ExtraUtilities::PathBlock
{
	namespace
	{
		namespace Addr = EngineAddresses::PathBlock;

		using PlanUnitPathFn = void*(__cdecl*)(void* unit, float x, float z);
		using PlanDtorFn = void*(__thiscall*)(void* plan, int flags);

		constexpr double kReach = 60.0;         // metres around the straight line
		constexpr DWORD kUpperRefreshMs = 2000; // buildings on the hill may change
		constexpr int kPlanFailed = 3;

		struct Plan
		{
			void* vtable;
			int count;
			const float* points; // x, z pairs
			int unknown;
			int type;
		};

		struct Upper
		{
			UpperCells cells;
			TunnelVolume volume;
			DWORD builtAt = 0;
			bool built = false;
		};

		std::vector<Upper> g_upper;
		std::vector<TunnelVolume> g_all;
		// By handle: a slot is reused after a death, its handle is not.
		std::unordered_map<BZR::handle, int> g_routes;
		std::unordered_set<BZR::handle> g_over; // the unit's last path goes over
		std::vector<Upper*> g_steering; // swapped in for one AI step
		int g_steeringDepth = 0;
		bool g_rewritten = false; // someone wrote to swapped cells
		int g_logged = 0;

		void* __cdecl PlanStub(void* unit, float x, float z);
		void* __cdecl CheckStub(void* unit, float x, float z);

		void __fastcall AiStepStub(void* process);
		bool __cdecl ShotBlockedStub(const float* from, const float* direction, float* t, void* out, void* object, float radius);

		int __cdecl ModelHitStub(float x, float y, float z, float dx, float dy, float dz, void* const* model,
			float t, void** part, float* tOut, float* normal, float radius, int useMesh);
		int __cdecl SightStub(double x, double y, double z, float dx, float dy, float dz, float* t, float* normal);

		std::vector<std::uint8_t> CallTo(std::uintptr_t site, std::uintptr_t stub = reinterpret_cast<std::uintptr_t>(&PlanStub))
		{
			const std::int32_t rel = static_cast<std::int32_t>(stub - (site + 5u));
			std::vector<std::uint8_t> bytes(5);
			bytes[0] = 0xE8;
			std::memcpy(bytes.data() + 1, &rel, sizeof(rel));
			return bytes;
		}

		InlinePatch g_sites[] = {
			InlinePatch(Addr::PlanCallA, CallTo(Addr::PlanCallA), BasicPatch::Status::INACTIVE, { 0xE8, 0x44, 0xFF, 0xFF, 0xFF }),
			InlinePatch(Addr::PlanCallB, CallTo(Addr::PlanCallB, reinterpret_cast<std::uintptr_t>(&CheckStub)), BasicPatch::Status::INACTIVE, { 0xE8, 0xB0, 0xFD, 0xEA, 0xFF }),
			InlinePatch(Addr::PlanCallC, CallTo(Addr::PlanCallC), BasicPatch::Status::INACTIVE, { 0xE8, 0xC6, 0x55, 0xE6, 0xFF }),
			InlinePatch(Addr::AiStepCall, CallTo(Addr::AiStepCall, reinterpret_cast<std::uintptr_t>(&AiStepStub)), BasicPatch::Status::INACTIVE, { 0x8B, 0x42, 0x1C, 0xFF, 0xD0 }),
			InlinePatch(Addr::ClearShotCall, CallTo(Addr::ClearShotCall, reinterpret_cast<std::uintptr_t>(&ShotBlockedStub)), BasicPatch::Status::INACTIVE, { 0xE8, 0x3D, 0xC6, 0xED, 0xFF }),
			InlinePatch(Addr::ModelHitCall, CallTo(Addr::ModelHitCall, reinterpret_cast<std::uintptr_t>(&ModelHitStub)), BasicPatch::Status::INACTIVE, { 0xE8, 0x21, 0x47, 0xFC, 0xFF }),
			InlinePatch(Addr::SightCall, CallTo(Addr::SightCall, reinterpret_cast<std::uintptr_t>(&SightStub)), BasicPatch::Status::INACTIVE, { 0xE8, 0x30, 0x05, 0x18, 0x00 }),
		};

		bool ReadPositionSeh(void* unit, double& x, double& y, double& z) noexcept
		{
			__try
			{
				const BZR::GameObject* object = static_cast<const BZR::GameObject*>(unit);
				x = object->pos.x;
				y = object->pos.y;
				z = object->pos.z;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		BZR::handle HandleSeh(void* unit) noexcept
		{
			__try
			{
				return BZR::GameObject::GetHandle(static_cast<BZR::GameObject*>(unit));
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return 0;
			}
		}

		// Length, plus a price for stopping short of the goal. Negative: no route.
		double CostSeh(const void* raw, double goalX, double goalZ) noexcept
		{
			__try
			{
				const Plan* plan = static_cast<const Plan*>(raw);
				if (plan == nullptr || plan->type == kPlanFailed || plan->count < 1 || plan->points == nullptr)
					return -1.0;
				double length = 0.0;
				for (int i = 1; i < plan->count; ++i)
				{
					const float* p = plan->points + static_cast<std::ptrdiff_t>(i) * 2;
					length += std::hypot(static_cast<double>(p[0]) - p[-2], static_cast<double>(p[1]) - p[-1]);
				}
				const float* end = plan->points + static_cast<std::ptrdiff_t>(plan->count - 1) * 2;
				return length + 3.0 * std::hypot(end[0] - goalX, end[1] - goalZ);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return -1.0;
			}
		}

		void Free(void* plan) noexcept
		{
			if (plan != nullptr)
				reinterpret_cast<PlanDtorFn>(static_cast<std::uintptr_t>(EngineAddresses::Pathing::PlanDtor))(plan, 1);
		}

		enum class Level { Below, Above, Outside };

		Level LevelOf(double x, double y, double z) noexcept
		{
			for (const Upper& u : g_upper)
			{
				const TunnelVolume& v = u.volume;
				const int i = v.SampleAt(x, z);
				// Only under a roof: the open ramp and the mouth's rim are on both
				// levels. kNone, no face at all, is above -3 too.
				if (i < 0 || v.shape->low[static_cast<std::size_t>(i)] > -3.0f || v.shape->high[static_cast<std::size_t>(i)] < -1.5f)
					continue;
				if (y >= v.positY - 1.5)
					return Level::Above;
				if (y >= v.bottom - 4.0)
					return Level::Below;
			}
			return Level::Outside;
		}

		bool RefreshUpper(Upper& u)
		{
			const DWORD now = GetTickCount();
			if (!u.built || now - u.builtAt > kUpperRefreshMs)
			{
				u.built = BuildUpperCells(u.volume, g_all, u.cells);
				u.builtAt = now;
			}
			return u.built && !u.cells.cells.empty();
		}

		// The engine rebuilds its strips at the next plan. Two of its planner calls do
		// not come through PlanStub; one of them in the middle of a step on the upper
		// cells would build strips from those, so they are marked again afterwards.
		bool g_stripsDirty = false;

		void SwapSteering(bool in) noexcept
		{
			if (in)
			{
				for (Upper* u : g_steering)
					SwapUpperCells(u->cells, true, false);
				return;
			}
			for (auto it = g_steering.rbegin(); it != g_steering.rend(); ++it)
				g_rewritten = !SwapUpperCells((*it)->cells, false, g_stripsDirty) || g_rewritten;
		}

		void* PlanOnBase(void* unit, float x, float z, bool& wentOver);

		// The base grid comes back even when the planner faults.
		void* PlanOnUpper(PlanUnitPathFn plan, void* unit, float x, float z, Upper** upper, int count)
		{
			void* path = nullptr;
			__try
			{
				for (int i = 0; i < count; ++i)
					SwapUpperCells(upper[i]->cells, true, true);
				path = plan(unit, x, z);
			}
			__finally
			{
				for (int i = count - 1; i >= 0; --i)
					SwapUpperCells(upper[i]->cells, false, true);
			}
			return path;
		}

		// The planner's strips belong to the base grid: a plan made in the middle
		// of a step on the upper cells puts the base back first.
		void* PlanBoth(void* unit, float x, float z, bool& wentOver)
		{
			SwapSteering(false);
			void* plan = PlanOnBase(unit, x, z, wentOver);
			SwapSteering(true);
			return plan;
		}

		void* PlanOnBase(void* unit, float x, float z, bool& wentOver)
		{
			const auto original = reinterpret_cast<PlanUnitPathFn>(static_cast<std::uintptr_t>(Addr::PlanUnitPath));
			void* through = original(unit, x, z);
			g_stripsDirty = false;
			double ux = 0.0, uy = 0.0, uz = 0.0;
			if (g_upper.empty() || !ReadPositionSeh(unit, ux, uy, uz))
				return through;
			const Level level = LevelOf(ux, uy, uz);
			const auto wish = g_routes.find(HandleSeh(unit));
			const int route = wish == g_routes.end() ? -1 : wish->second;
			if (level == Level::Below || route == 0)
				return through;

			const double x0 = (std::min)(ux, static_cast<double>(x)) - kReach, x1 = (std::max)(ux, static_cast<double>(x)) + kReach;
			const double z0 = (std::min)(uz, static_cast<double>(z)) - kReach, z1 = (std::max)(uz, static_cast<double>(z)) + kReach;
			std::vector<Upper*> swapped;
			try
			{
				swapped.reserve(g_upper.size());
				for (Upper& u : g_upper)
				{
					const WorldRect& r = u.volume.rect;
					if (r.x1 < x0 || r.x0 > x1 || r.z1 < z0 || r.z0 > z1)
						continue;
					if (RefreshUpper(u))
						swapped.push_back(&u);
				}
			}
			catch (...)
			{
				Seh::LogCurrentCppException("exu.pathing tunnel route");
				return through;
			}
			if (swapped.empty())
				return through;
			void* over = PlanOnUpper(original, unit, x, z, swapped.data(), static_cast<int>(swapped.size()));
			g_stripsDirty = true;

			const double throughCost = CostSeh(through, x, z);
			const double overCost = CostSeh(over, x, z);
			const bool useOver = overCost >= 0.0 &&
				(throughCost < 0.0 || level == Level::Above || route == 1 || overCost < throughCost * 0.98 - 1.0);
			if (g_logged < 40)
			{
				++g_logged;
				Logging::LogMessage("exu: pathing: route (%.0f,%.0f) to (%.0f,%.0f): through %.0f, over %.0f -> %s",
					ux, uz, x, z, throughCost, overCost, useOver ? "over" : "through");
			}
			Free(useOver ? through : over);
			wentOver = useOver;
			return useOver ? over : through;
		}

		void* __cdecl PlanStub(void* unit, float x, float z)
		{
			bool over = false;
			void* plan = PlanBoth(unit, x, z, over);
			try
			{
				if (over)
					g_over.insert(HandleSeh(unit));
				else
					g_over.erase(HandleSeh(unit));
			}
			catch (...)
			{
				Seh::LogCurrentCppException("exu.pathing tunnel route");
			}
			return plan;
		}

		// A reachability check; the unit keeps the path it has.
		void* __cdecl CheckStub(void* unit, float x, float z)
		{
			bool over = false;
			return PlanBoth(unit, x, z, over);
		}

		// The unit an AI process drives: the object whose aiProcess points back.
		void* OwnerSeh(void* process) noexcept
		{
			static std::ptrdiff_t known = 0;
			const std::ptrdiff_t offsets[] = { 0x10, 0x08, 0x0C, 0x18, 0x1C, 0x20, 0x04 };
			for (const std::ptrdiff_t offset : offsets)
			{
				if (known != 0 && offset != known)
					continue;
				__try
				{
					BZR::GameObject* object = *reinterpret_cast<BZR::GameObject**>(static_cast<std::uint8_t*>(process) + offset);
					if (object != nullptr && object->aiProcess == process)
					{
						known = offset;
						return object;
					}
				}
				__except (Seh::Filter(GetExceptionCode()))
				{
				}
			}
			return nullptr;
		}

		// The line from a to b meets this tunnel's floor, roof or walls.
		bool TunnelInTheWay(const TunnelVolume& v, const float* from, const float* direction) noexcept
		{
			const double length = std::hypot(static_cast<double>(direction[0]), static_cast<double>(direction[1]), static_cast<double>(direction[2]));
			const int steps = std::clamp(static_cast<int>(length / 1.5), 1, 400);
			for (int i = 1; i < steps; ++i)
			{
				const double f = static_cast<double>(i) / steps;
				const int s = v.SampleAt(from[0] + direction[0] * f, from[2] + direction[2] * f);
				if (s < 0)
					continue;
				const std::size_t sample = static_cast<std::size_t>(s);
				const float low = v.shape->low[sample], high = v.shape->high[sample], roof = v.shape->roof[sample];
				const double y = from[1] + direction[1] * f - v.positY;
				if (high == TunnelShape::kNone || y > high)
					continue;
				if (low == TunnelShape::kNone || y < low || y > roof)
					return true;
			}
			return false;
		}

		// The engine asks whether an object's box is on the line to the target. Two
		// units in a bore are inside the tunnel's box, so every shot looked blocked.
		bool __cdecl ShotBlockedStub(const float* from, const float* direction, float* t, void* out, void* object, float radius)
		{
			double x = 0.0, y = 0.0, z = 0.0;
			if (object != nullptr && ReadPositionSeh(object, x, y, z))
			{
				for (const Upper& u : g_upper)
				{
					const TunnelVolume& v = u.volume;
					if (std::fabs(v.positX - x) < 0.05 && std::fabs(v.positY - y) < 0.05 && std::fabs(v.positZ - z) < 0.05)
						return TunnelInTheWay(v, from, direction);
				}
			}
			using BlockedFn = bool(__cdecl*)(const float*, const float*, float*, void*, void*, float);
			return reinterpret_cast<BlockedFn>(static_cast<std::uintptr_t>(Addr::ShotBlocked))(from, direction, t, out, object, radius);
		}

		// A shell meets the box around each part of a model, even when the part has
		// a mesh: a tunnel stopped every shell at its outline.
		int __cdecl ModelHitStub(float x, float y, float z, float dx, float dy, float dz, void* const* model,
			float t, void** part, float* tOut, float* normal, float radius, int useMesh)
		{
			if (model != nullptr && *model != nullptr)
			{
				const double* at = reinterpret_cast<const double*>(static_cast<const std::uint8_t*>(*model) + 0x48);
				for (const Upper& u : g_upper)
				{
					const TunnelVolume& v = u.volume;
					if (std::fabs(v.positX - at[0]) < 0.05 && std::fabs(v.positY - at[1]) < 0.05 && std::fabs(v.positZ - at[2]) < 0.05)
					{
						useMesh = 1;
						break;
					}
				}
			}
			using HitFn = int(__cdecl*)(float, float, float, float, float, float, void* const*, float, void**, float*, float*, float, int);
			return reinterpret_cast<HitFn>(static_cast<std::uintptr_t>(Addr::ModelHit))(x, y, z, dx, dy, dz, model, t, part, tOut, normal, radius, useMesh);
		}

		// The AI's aim only looks for terrain in the way. With a tunnel's roof
		// between, it has no shot and moves closer, as it does behind a hill.
		int __cdecl SightStub(double x, double y, double z, float dx, float dy, float dz, float* t, float* normal)
		{
			using RayFn = int(__cdecl*)(double, double, double, float, float, float, float*, float*);
			const int hit = reinterpret_cast<RayFn>(static_cast<std::uintptr_t>(Addr::TerrainRay))(x, y, z, dx, dy, dz, t, normal);
			if (hit != 0)
				return hit;
			const float from[3] = { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z) };
			const float direction[3] = { dx, dy, dz };
			for (const Upper& u : g_upper)
				if (TunnelInTheWay(u.volume, from, direction))
					return 1;
			return 0;
		}

		void __fastcall AiStepStub(void* process)
		{
			using StepFn = void(__fastcall*)(void*);
			const StepFn step = (*static_cast<StepFn**>(process))[7];
			if (g_steeringDepth == 0)
			{
				const bool rewritten = g_rewritten;
				g_rewritten = false;
				PollTunnels(rewritten);
			}
			void* unit = OwnerSeh(process);
			double x = 0.0, y = 0.0, z = 0.0;
			if (unit != nullptr && ReadPositionSeh(unit, x, y, z) && NearTunnel(x, z) && SwapSteeringLevel(unit, x, y, z, true))
			{
				__try
				{
					step(process);
				}
				__finally
				{
					SwapSteeringLevel(unit, x, y, z, false);
				}
				return;
			}
			step(process);
		}
	}

	bool SwapSteeringLevel(void* unit, double x, double y, double z, bool enter) noexcept
	{
		if (!enter)
		{
			if (--g_steeringDepth == 0)
			{
				SwapSteering(false);
				g_steering.clear();
			}
			return true;
		}
		if (g_steeringDepth > 0)
		{
			++g_steeringDepth;
			return true;
		}
		g_steering.clear();
		const Level level = LevelOf(x, y, z);
		if (level == Level::Below)
			return false;
		const bool over = level == Level::Above || g_over.count(HandleSeh(unit)) != 0;
		bool onRoof = false; // its cell is a wall below and open above
		try
		{
			constexpr double reach = 2.0 * TunnelShape::kSteerReach;
			for (Upper& u : g_upper)
			{
				const WorldRect& r = u.volume.rect;
				if (x <= r.x0 - reach || x >= r.x1 + reach || z <= r.z0 - reach || z >= r.z1 + reach || !RefreshUpper(u))
					continue;
				g_steering.push_back(&u);
				onRoof = onRoof || (y >= u.volume.positY - 1.5 && OpensAbove(u.cells, x, z));
			}
		}
		catch (...)
		{
			Seh::LogCurrentCppException("exu.pathing tunnel steering");
			g_steering.clear();
		}
		if (g_steering.empty() || !(over || onRoof))
		{
			g_steering.clear();
			return false;
		}
		SwapSteering(true);
		g_steeringDepth = 1;
		return true;
	}

	void SetTunnelRoute(void* gameObject, int route)
	{
		if (route < 0)
			g_routes.erase(HandleSeh(gameObject));
		else
			g_routes[HandleSeh(gameObject)] = route;
	}

	void ResetTunnelRoutes() noexcept
	{
		SwapSteering(false);
		g_rewritten = false;
		g_stripsDirty = false;
		g_routes.clear();
		g_over.clear();
		g_steering.clear();
		g_steeringDepth = 0;
		g_upper.clear();
		g_all.clear();
		g_logged = 0;
	}

	bool InstallTunnelRoutes(const std::vector<TunnelVolume>& volumes) noexcept
	{
		try
		{
			// The map's tunnels can change in the middle of a step (a spawn).
			SwapSteering(false);
			g_steering.clear();
			g_upper.clear();
			g_all = volumes;
			for (const TunnelVolume& v : volumes)
			{
				Upper u;
				u.volume = v;
				g_upper.push_back(std::move(u));
			}
			const bool wanted = !volumes.empty();
			bool all = true;
			for (InlinePatch& site : g_sites)
			{
				if (site.IsActive() != wanted)
					site.SetStatus(wanted ? BasicPatch::Status::ACTIVE : BasicPatch::Status::INACTIVE);
				all = all && site.IsActive() == wanted;
			}
			if (!all)
			{
				// Planning over a tunnel without the steering that follows it is worse than one level.
				for (InlinePatch& site : g_sites)
					site.SetStatus(BasicPatch::Status::INACTIVE);
				g_upper.clear();
				Logging::LogMessage("exu: pathing: tunnel route hooks incomplete and taken out; units cannot plan over tunnels");
			}
			return all;
		}
		catch (...)
		{
			Seh::LogCurrentCppException("exu.pathing tunnel routes");
			return false;
		}
	}
}
