/* Copyright (C) 2023-2026 VTrider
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

#include "Radar.h"
#include "UI/HudOwnership.h"
#include "RadarProjection.h"
#include "ControlPanel.h"
#include "InlinePatch.h"
#include "LuaHelpers.h"
#include "OpenShimBridge.h"
#include "Util/Logging.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/PatternMatch.h"
#include "Util/SehGuard.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include <algorithm>

namespace ExtraUtilities::Lua::Radar
{
	namespace
	{
		using OpenShimGetRadarSizeScaleFn = float(WINAPI*)();
		using OpenShimSetRadarSizeScaleFn = BOOL(WINAPI*)(float);

		OpenShimGetRadarSizeScaleFn ResolveRadarScaleGetBridge()
		{
			return OpenShimBridge::Resolve<OpenShimGetRadarSizeScaleFn>(
				"OpenShimGetRadarSizeScale");
		}

		OpenShimSetRadarSizeScaleFn ResolveRadarScaleSetBridge()
		{
			return OpenShimBridge::Resolve<OpenShimSetRadarSizeScaleFn>(
				"OpenShimSetRadarSizeScale");
		}
		struct CockpitWireframeScaleBaselines
		{
			float projectionBase = 1.0f;
			bool initialized = false;
		};

		struct ScrapPilotHudSnapshot
		{
			int scrapLeft = 0;
			int scrapTop = 0;
			int pilotLeft = 0;
			int pilotTop = 0;
			bool valid = false;
		};

		// The stock, unscaled projection base.
		//
		// cockpitWireframeProjectionBase is the same engine global that
		// ApplyCockpitWireframeScale writes `stockBase * scale` into, and the
		// radar scale global survives a mission change. Snapshotting the global
		// on first use therefore only yields the stock value if that first use
		// happens before anything has ever scaled it -- and it does not:
		// RefreshLayoutConcentric also needs the baseline, and it runs from the
		// engine's own RefreshLayout call sites every time the cockpit HUD is
		// rebuilt, which includes every mission load. A baseline captured from
		// an already-scaled global makes each subsequent apply multiply again,
		// so the radar grows by the configured factor on every mission load
		// until it is clamped or fills the screen.
		//
		// Derive it instead, from the invariant the writer maintains:
		//     currentBase == stockBase * currentScale
		// At process start the engine has set the base and the scale is 1, so
		// the first derivation is exact; afterwards the result is identical no
		// matter how many times a scale has been applied. Writing
		// `stockBase * scale` is then idempotent and cannot accumulate.
		float ResolveStockProjectionBase()
		{
			static float stockProjectionBase = 0.0f;
			if (stockProjectionBase > 0.0f)
			{
				return stockProjectionBase;
			}

			float currentBase = *BZR::Radar::cockpitWireframeProjectionBase;
			if (!std::isfinite(currentBase) || currentBase <= 0.f)
			{
				return 1.0f; // Not resolvable yet; do not cache a bad value.
			}

			float currentScale = *BZR::Radar::scale;
			if (!std::isfinite(currentScale) || currentScale <= 0.f)
			{
				currentScale = 1.0f;
			}

			const float derived = currentBase / currentScale;
			if (!std::isfinite(derived) || derived <= 0.f)
			{
				return currentBase;
			}

			stockProjectionBase = derived;
			return stockProjectionBase;
		}

		CockpitWireframeScaleBaselines& GetCockpitWireframeScaleBaselines()
		{
			static CockpitWireframeScaleBaselines baselines{};
			baselines.projectionBase = ResolveStockProjectionBase();
			baselines.initialized = true;
			return baselines;
		}

		ScrapPilotHudSnapshot CaptureScrapPilotHudSnapshot() noexcept
		{
			ScrapPilotHudSnapshot snapshot{};
			snapshot.valid = ControlPanel::TryGetScrapPilotHudTopLefts(
				snapshot.scrapLeft,
				snapshot.scrapTop,
				snapshot.pilotLeft,
				snapshot.pilotTop);
			return snapshot;
		}

		// EXU wrote the projection base this mission.
		bool g_projectionScaled = false;

		void ApplyCockpitWireframeScale(float scale)
		{
			const CockpitWireframeScaleBaselines& baselines = GetCockpitWireframeScaleBaselines();

			float projectionBase = baselines.projectionBase;
			if (!std::isfinite(projectionBase) || projectionBase <= 0.f)
			{
				projectionBase = 1.f;
			}

			float scaledProjectionBase = projectionBase * scale;
			if (!std::isfinite(scaledProjectionBase) || scaledProjectionBase <= 0.f)
			{
				scaledProjectionBase = projectionBase;
			}

			*BZR::Radar::cockpitWireframeProjectionBase = scaledProjectionBase;
			g_projectionScaled = true;
			BZR::Radar::RefreshCockpitWireframeAnchor();
		}

		// The engine's RefreshLayout shifts the radar background left by the
		// full projection-radius delta but moves the wireframe centre by only
		// half of it, and it never moves the centre vertically at all, so the
		// mesh and its black underlay only line up at 100% scale. Re-run the
		// layout at scale 1 to learn the intended relative geometry, then run
		// it at the requested scale and place the background and wireframe
		// centre so everything scales concentrically from the radar's
		// bottom-left screen anchor.
		void __cdecl RefreshLayoutConcentric(int screenHeight)
		{
			const CockpitWireframeScaleBaselines& baselines = GetCockpitWireframeScaleBaselines();
			const float requestedScale = *BZR::Radar::scale;
			const float scaledProjectionBase = *BZR::Radar::cockpitWireframeProjectionBase;

			if (!std::isfinite(requestedScale) || std::fabs(requestedScale - 1.0f) < 0.001f)
			{
				// At scale 1 the native layout is already aligned, so the
				// correction is skipped. No logging here: one of the two
				// patched call sites is inside CockpitRadar::Render, so this
				// runs every frame in radar mode.
				BZR::Radar::RefreshLayout(screenHeight);
				return;
			}

			// Reference pass at scale 1.
			*BZR::Radar::scale = 1.0f;
			*BZR::Radar::cockpitWireframeProjectionBase = baselines.projectionBase;
			BZR::Radar::RefreshCockpitWireframeAnchor();
			BZR::Radar::RefreshLayout(screenHeight);
			const int centerX1 = *BZR::Radar::cockpitWireframeCenterX;
			const int centerY1 = *BZR::Radar::cockpitWireframeCenterY;
			const int left1 = *BZR::Radar::radarLeft;
			const int bottom1 = *BZR::Radar::radarBottom;

			// Real pass at the requested scale (background bottom anchoring and
			// the projection radius are already correct here).
			*BZR::Radar::scale = requestedScale;
			*BZR::Radar::cockpitWireframeProjectionBase = scaledProjectionBase;
			BZR::Radar::RefreshCockpitWireframeAnchor();
			BZR::Radar::RefreshLayout(screenHeight);
			const int bottomScaled = *BZR::Radar::radarBottom;

			const auto scaleOffset = [requestedScale](int offset)
			{
				return static_cast<int>(std::lround(requestedScale * static_cast<float>(offset)));
			};

			*BZR::Radar::radarLeft = left1;
			*BZR::Radar::cockpitWireframeCenterX = left1 + scaleOffset(centerX1 - left1);
			*BZR::Radar::cockpitWireframeCenterY = bottomScaled + scaleOffset(centerY1 - bottom1);

			// Diagnostic for the second-mission-load radar offset: the
			// background sprite and the wireframe grid scale together on the
			// first mission of a process and drift apart on every load after.
			// Both call sites of the engine's RefreshLayout are patched, so
			// this correction does run on the later loads -- one of its inputs
			// must differ. Log every input and every derived value so a single
			// misn04 -> misn03 run reduces the problem to a diff of two number
			// sets. Once per layout refresh, not per frame.
			static int s_refreshOrdinal = 0;
			++s_refreshOrdinal;
			Logging::LogMessage(
				"[EXU::Radar] refreshLayout #%d screenHeight=%d scale=%.4f "
				"stockBase=%.6f scaledBase=%.6f "
				"ref{left=%d bottom=%d cx=%d cy=%d} "
				"real{bottom=%d} out{left=%d cx=%d cy=%d}",
				s_refreshOrdinal,
				screenHeight,
				static_cast<double>(requestedScale),
				static_cast<double>(baselines.projectionBase),
				static_cast<double>(scaledProjectionBase),
				left1, bottom1, centerX1, centerY1,
				bottomScaled,
				*BZR::Radar::radarLeft,
				*BZR::Radar::cockpitWireframeCenterX,
				*BZR::Radar::cockpitWireframeCenterY);
		}

		// The engine re-runs RefreshLayout when it (re)builds the cockpit HUD,
		// which would restore the misaligned native layout, so both of its
		// call sites are retargeted at the concentric wrapper above.
		const uintptr_t kRefreshLayoutCallSites[] = { EngineAddresses::Radar::RefreshLayoutCallSite0, EngineAddresses::Radar::RefreshLayoutCallSite1 };
		const uintptr_t& kRefreshLayoutEntry = EngineAddresses::Radar::RefreshLayout;

		void InstallRefreshLayoutCallSiteHooks()
		{
			// OpenShim owns the native radar layout when this bridge exists. Its
			// entry detour and EXU's call-site wrapper both correct the same globals;
			// running both leaves whichever correction executes last misaligned.
			if (ResolveRadarScaleSetBridge())
			{
				static bool deferralLogged = false;
				if (!deferralLogged)
				{
					deferralLogged = true;
					Logging::LogMessage(
						"[EXU::Radar] layout wrapper stood down; OpenShim owns the radar projection");
				}
				return;
			}
			static bool attempted = false;
			if (attempted)
			{
				return;
			}
			attempted = true;

			for (uintptr_t site : kRefreshLayoutCallSites)
			{
				uintptr_t target = 0;
				if (!PatternMatch::TryDecodeRelativeCall(reinterpret_cast<const uint8_t*>(site), site, target) ||
					target != kRefreshLayoutEntry)
				{
					// Unexpected code — leave the site alone rather than corrupt it.
					continue;
				}

				const int32_t newRel = static_cast<int32_t>(
					reinterpret_cast<uintptr_t>(&RefreshLayoutConcentric) - (site + 5));
				// Leaked by design: the patch must outlive every mission/Lua reload.
				new InlinePatch(site + 1, &newRel, sizeof(newRel), BasicPatch::Status::ACTIVE);
			}
		}

		BZR::Radar::EdgePathPoint CheckEdgePathPoint(lua_State* L, int idx)
		{
			idx = AbsoluteStackIndex(L, idx);

			BZR::Radar::EdgePathPoint point{};
			if (lua_isuserdata(L, idx))
			{
				BZR::VECTOR_3D vector = CheckVectorOrSingles(L, idx);
				point.x = vector.x;
				point.z = vector.z;
				return point;
			}

			if (!lua_istable(L, idx))
			{
				luaL_typerror(L, idx, "table");
			}

			StackGuard guard(L);

			lua_getfield(L, idx, "x");
			if (!lua_isnil(L, -1))
			{
				point.x = static_cast<float>(luaL_checknumber(L, -1));

				lua_getfield(L, idx, "z");
				if (lua_isnil(L, -1))
				{
					lua_pop(L, 1);
					lua_getfield(L, idx, "y");
				}
				point.z = static_cast<float>(luaL_checknumber(L, -1));
				return point;
			}

			lua_pop(L, 1);
			lua_rawgeti(L, idx, 1);
			point.x = static_cast<float>(luaL_checknumber(L, -1));
			lua_rawgeti(L, idx, 2);
			point.z = static_cast<float>(luaL_checknumber(L, -1));
			return point;
		}

		void InvokeEdgePathRefresh()
		{
			BZR::Radar::RefreshEdgePathBounds(nullptr);
		}

		bool IsMissionLoaded()
		{
			return RuntimeGate::IsSupported() && BZR::GameObject::user_entity_ptr != nullptr && *BZR::GameObject::user_entity_ptr != nullptr;
		}
	}

	void InstallRefreshLayoutHooks()
	{
		InstallRefreshLayoutCallSiteHooks();
	}

	void ResetProjectionScale() noexcept
	{
		if (!g_projectionScaled || !RuntimeGate::IsSupported())
		{
			return;
		}
		Seh::Guard("Radar::ResetProjectionScale", [] { ApplyCockpitWireframeScale(sizeScale.Read()); });
		g_projectionScaled = false;
	}

	int GetState(lua_State* L)
	{
		lua_pushnumber(L, state.Read());
		return 1;
	}

	int SetState(lua_State* L)
	{
		// Range-check before narrowing: 256 would otherwise truncate to 0.
		const lua_Integer requested = luaL_checkinteger(L, 1);
		if (requested != 0 && requested != 1)
		{
			return luaL_error(L, "Invalid input: options are: 0, 1");
		}
		state.Write(static_cast<uint8_t>(requested));
		return 0;
	}

	int GetSizeScale(lua_State* L)
	{
		if (const auto fn = ResolveRadarScaleGetBridge())
		{
			lua_pushnumber(L, fn());
			return 1;
		}
		lua_pushnumber(L, sizeScale.Read());
		return 1;
	}

	int SetSizeScale(lua_State* L)
	{
		float newScale = static_cast<float>(luaL_checknumber(L, 1));
		if (!std::isfinite(newScale) || newScale <= 0.f)
		{
			return luaL_error(L, "Invalid input: radar size scale must be a finite number greater than 0");
		}

		if (const auto fn = ResolveRadarScaleSetBridge())
		{
			if (!fn(newScale))
			{
				return luaL_error(L, "OpenShim rejected the radar size scale");
			}
			return 0;
		}

		if (!RuntimeGate::IsSupported())
		{
			return PushUnsupportedBuild(L);
		}

		// Order matters: the stock base is derived from
		// `currentBase / currentScale`, so it has to be resolved while the
		// scale global still matches the base currently in memory. Resolving
		// after the write would divide the old base by the new scale.
		(void)GetCockpitWireframeScaleBaselines();
		sizeScale.Write(newScale);
		const ScrapPilotHudSnapshot hudSnapshot = CaptureScrapPilotHudSnapshot();

		BZR::BZR_Camera* cam = BZR::Camera::View_Record_MainCam;
		if (cam != nullptr && cam->Orig_y > 0.f)
		{
			int screenHeight = static_cast<int>(std::floor(cam->Orig_y)) * 2;
			// RefreshLayout derives both the 3D projection radius and the HUD
			// underlay bounds from the projection base. Set the scaled base and
			// its anchor first, then run the concentric layout wrapper so the
			// wireframe and its background underlay stay aligned at any scale.
			InstallRefreshLayoutCallSiteHooks();
			ApplyCockpitWireframeScale(newScale);
			RefreshLayoutConcentric(screenHeight);
			if (hudSnapshot.valid)
			{
				ControlPanel::RestoreScrapPilotHudTopLefts(
					hudSnapshot.scrapLeft,
					hudSnapshot.scrapTop,
					hudSnapshot.pilotLeft,
					hudSnapshot.pilotTop);
			}
		}

		return 0;
	}

	int RefreshEdgePathBounds(lua_State* L)
	{
		if (!IsMissionLoaded())
		{
			return luaL_error(L, "RefreshEdgePathBounds requires an active mission");
		}

		InvokeEdgePathRefresh();
		return 0;
	}

	int SetEdgePathCoords(lua_State* L)
	{
		if (!IsMissionLoaded())
		{
			return luaL_error(L, "SetEdgePathCoords requires an active mission");
		}

		luaL_checktype(L, 1, LUA_TTABLE);

		BZR::Radar::RuntimePath* path = BZR::Radar::FindNamedPath("edge_path");
		if (path == nullptr)
		{
			return luaL_error(L, "edge_path was not found");
		}

		if (path->pointCount < 0 || (path->pointCount > 0 && path->points == nullptr))
		{
			return luaL_error(L, "edge_path is not in a writable runtime state");
		}

		const int inputCount = static_cast<int>(lua_objlen(L, 1));
		if (inputCount <= 0)
		{
			return luaL_error(L, "SetEdgePathCoords requires a non-empty point array");
		}

		if (inputCount != path->pointCount)
		{
			return luaL_error(
				L,
				"SetEdgePathCoords point count mismatch: expected %d points to match the existing edge_path, got %d",
				path->pointCount,
				inputCount);
		}

		for (int i = 1; i <= inputCount; ++i)
		{
			lua_rawgeti(L, 1, i);
			BZR::Radar::EdgePathPoint point = CheckEdgePathPoint(L, -1);
			lua_pop(L, 1);

			path->points[i - 1] = point;
		}

		InvokeEdgePathRefresh();
		return 0;
	}

    // Mission-scoped visual adaptation. Native scanner, filtering, contacts,
    // ping, sounds, menus and camera state continue through the original radar.
    namespace
    {
        enum class Kind { Project, Backdrop, Sine, Cosine };
        struct PresentationSite { uintptr_t address; Kind kind; std::vector<uint8_t> expected; };
        const PresentationSite presentationSites[] = {
            { EngineAddresses::Radar::PresentationSine0, Kind::Sine, { 0xF3, 0x0F, 0x10, 0x05, 0x9C, 0x82, 0x97, 0x00 } },
            { EngineAddresses::Radar::PresentationCosine1, Kind::Cosine, { 0xF3, 0x0F, 0x10, 0x05, 0xEC, 0x81, 0x95, 0x00 } },
            { EngineAddresses::Radar::PresentationSine2, Kind::Sine, { 0xF3, 0x0F, 0x10, 0x05, 0x9C, 0x82, 0x97, 0x00 } },
            { EngineAddresses::Radar::PresentationCosine3, Kind::Cosine, { 0xF3, 0x0F, 0x10, 0x05, 0xEC, 0x81, 0x95, 0x00 } },
            { EngineAddresses::Radar::PresentationSine4, Kind::Sine, { 0xF3, 0x0F, 0x10, 0x05, 0x9C, 0x82, 0x97, 0x00 } },
            { EngineAddresses::Radar::PresentationCosine5, Kind::Cosine, { 0xF3, 0x0F, 0x10, 0x05, 0xEC, 0x81, 0x95, 0x00 } },
            { EngineAddresses::Radar::PresentationProject6, Kind::Project, { 0xE8, 0x9C, 0xF7, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationBackdrop7, Kind::Backdrop, { 0xE8, 0xD2, 0xFC, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationSine8, Kind::Sine, { 0xF3, 0x0F, 0x59, 0x05, 0x9C, 0x82, 0x97, 0x00 } },
            { EngineAddresses::Radar::PresentationCosine9, Kind::Cosine, { 0xF3, 0x0F, 0x59, 0x05, 0xEC, 0x81, 0x95, 0x00 } },
            { EngineAddresses::Radar::PresentationProject10, Kind::Project, { 0xE8, 0x0D, 0xF2, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationSine11, Kind::Sine, { 0xF3, 0x0F, 0x59, 0x05, 0x9C, 0x82, 0x97, 0x00 } },
            { EngineAddresses::Radar::PresentationCosine12, Kind::Cosine, { 0xF3, 0x0F, 0x59, 0x05, 0xEC, 0x81, 0x95, 0x00 } },
            { EngineAddresses::Radar::PresentationProject13, Kind::Project, { 0xE8, 0x26, 0xF1, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject14, Kind::Project, { 0xE8, 0xBC, 0xEE, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject15, Kind::Project, { 0xE8, 0x90, 0xDB, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject16, Kind::Project, { 0xE8, 0x29, 0xDA, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject17, Kind::Project, { 0xE8, 0x43, 0xD8, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject18, Kind::Project, { 0xE8, 0x02, 0xD5, 0xFF, 0xFF } },
            { EngineAddresses::Radar::PresentationProject19, Kind::Project, { 0xE8, 0x1C, 0xD4, 0xFF, 0xFF } },
        };
        std::vector<std::unique_ptr<InlinePatch>> presentationPatches;
        float presentationSine = 0.5f, presentationCosine = 0.8660254f;
        float presentationDistance = 8.0f;

        uint64_t __cdecl ProjectPresentation(const float* point, float range)
        {
            // Same EDX:EAX packed pixel result and cdecl arguments as the native
            // projector. Every redirected caller belongs to CockpitRadar.
            return RadarPresentation::Project(point, range,
                *reinterpret_cast<const int*>(EngineAddresses::Radar::cockpitWireframeProjectionRadius),
                presentationDistance, *BZR::Radar::cockpitWireframeCenterX,
                *BZR::Radar::cockpitWireframeCenterY);
        }

        // The backdrop is a call without stack arguments, so removing it is safe
        // whoever it goes to. OpenShim's 1.5 HUD sends it to its own backdrop;
        // that call is taken as the original and put back on release.
        std::vector<uint8_t> BackdropCall(const PresentationSite& site)
        {
            const auto* bytes = reinterpret_cast<const uint8_t*>(site.address);
            if (site.address != 0 && SignatureResolver::IsReadableRange(bytes, site.expected.size()) && bytes[0] == 0xE8)
                return { bytes, bytes + site.expected.size() };
            return site.expected;
        }

        std::unique_ptr<InlinePatch> MakeBackdropPatch(const PresentationSite& site)
        {
            auto original = BackdropCall(site);
            return std::make_unique<InlinePatch>(site.address,
                std::vector<uint8_t>(original.size(), BasicPatch::NOP),
                BasicPatch::Status::INACTIVE, std::move(original));
        }

        void RestorePresentation()
        {
            HudOwnership::Update(HudOwnership::Radar,false);
            for (auto& patch : presentationPatches) patch->SetStatus(false);
        }
    }

    uint64_t ProjectPoint(const float* point,float range)
    {
        return ProjectPresentation(point,range);
    }

    bool ProjectPointExact(const float* point,float range,float& x,float& y)
    {
        return RadarPresentation::ProjectExact(point,range,
            *reinterpret_cast<const int*>(EngineAddresses::Radar::cockpitWireframeProjectionRadius),
            presentationDistance,*BZR::Radar::cockpitWireframeCenterX,
            *BZR::Radar::cockpitWireframeCenterY,x,y);
    }

    void FitProjection(float extent)
    {
        const BZR::BZR_Camera* cam=BZR::Camera::View_Record_MainCam;
        if(!cam||!(cam->Orig_y>0.f))return;
        auto* radius=reinterpret_cast<int*>(EngineAddresses::Radar::cockpitWireframeProjectionRadius);
        *radius=RadarPresentation::FitRadius(*radius,extent,presentationSine,presentationCosine,presentationDistance,
            *BZR::Radar::cockpitWireframeCenterX,
            static_cast<int>(std::floor(cam->Orig_y))*2-*BZR::Radar::cockpitWireframeCenterY);
    }

    bool IsPresentationActive() noexcept
    {
        if(presentationPatches.empty())return false;
        for(const auto& patch:presentationPatches)if(!patch->IsActive())return false;
        return true;
    }

    int SetPresentation(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TBOOLEAN);
        if (!lua_toboolean(L, 1))
        {
            DisableTerrain();
            RestorePresentation();
            lua_pushboolean(L, 1);
            return 1;
        }
        const double degrees = luaL_optnumber(L, 2, 30.0);
        const double distance = luaL_optnumber(L, 3, 8.0);
        if (!std::isfinite(degrees) || degrees < 15 || degrees > 75 ||
            !std::isfinite(distance) || distance < 3 || distance > 20)
            return luaL_error(L, "radar tilt must be 15..75 degrees and distance 3..20");
        if (!RuntimeGate::IsSupported()) { lua_pushboolean(L, 0); return 1; }
        if (presentationPatches.empty())
        {
            for (const auto& site : presentationSites)
            {
                auto payload = site.expected;
                uintptr_t target = 0;
                switch (site.kind)
                {
                case Kind::Backdrop:
                    presentationPatches.emplace_back(MakeBackdropPatch(site));
                    continue;
                case Kind::Project:
                    target = reinterpret_cast<uintptr_t>(&ProjectPresentation) - (site.address + 5);
                    std::memcpy(payload.data() + 1, &target, 4);
                    break;
                case Kind::Sine:
                case Kind::Cosine:
                    target = reinterpret_cast<uintptr_t>(site.kind == Kind::Sine ? &presentationSine : &presentationCosine);
                    std::memcpy(payload.data() + payload.size() - 4, &target, 4);
                    break;
                }
                presentationPatches.emplace_back(std::make_unique<InlinePatch>(
                    site.address, std::move(payload), BasicPatch::Status::INACTIVE, site.expected));
            }
        }
        // Another module may have redirected the backdrop, or put it back, since
        // the patch was made.
        for (size_t i = 0; i < presentationPatches.size(); ++i)
        {
            if (presentationSites[i].kind == Kind::Backdrop && !presentationPatches[i]->IsActive())
                presentationPatches[i] = MakeBackdropPatch(presentationSites[i]);
        }
        // Atomic group: a foreign patch or failed preimage returns the entire
        // native radar, instead of mixing two projections or losing its frame.
        for (auto& patch : presentationPatches)
        {
            patch->SetStatus(true);
            if (!patch->IsActive()) { DisableTerrain(); RestorePresentation(); lua_pushboolean(L, 0); return 1; }
        }
        constexpr double radians = 3.14159265358979323846 / 180.0;
        presentationSine = static_cast<float>(std::sin(degrees * radians));
        presentationCosine = static_cast<float>(std::cos(degrees * radians));
        presentationDistance = static_cast<float>(distance);
        if (HudOwnership::HasProtocol() && !HudOwnership::Update(HudOwnership::Radar,true))
        {DisableTerrain();RestorePresentation();lua_pushboolean(L,0);return 1;}
        lua_pushboolean(L, 1);
        return 1;
    }

    int GetLayout(lua_State* L)
    {
        if (!RuntimeGate::IsSupported()) { lua_pushnil(L); return 1; }
        lua_createtable(L, 0, 5);
        lua_pushinteger(L, *BZR::Radar::cockpitWireframeCenterX); lua_setfield(L, -2, "x");
        lua_pushinteger(L, *BZR::Radar::cockpitWireframeCenterY); lua_setfield(L, -2, "y");
        lua_pushinteger(L, *reinterpret_cast<const int*>(EngineAddresses::Radar::cockpitWireframeProjectionRadius)); lua_setfield(L, -2, "radius");
        lua_pushboolean(L, *reinterpret_cast<const int*>(EngineAddresses::Radar::showRadar) != 0 && state.Read() == 1);
        lua_setfield(L, -2, "visible");
        return 1;
    }

}
