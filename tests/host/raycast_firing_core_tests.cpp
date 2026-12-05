// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "Game/RaycastFiringCore.h"
#include <cassert>
#include <cmath>
#include <limits>

using namespace ExtraUtilities::RaycastFiringCore;

static bool Approx(double a, double b, double eps = 1e-3)
{
    return std::fabs(a - b) <= eps;
}

int main()
{
    const double nan = std::numeric_limits<double>::quiet_NaN();

    // 1. Segment & step validation
    double len = 0.0;
    assert(IsValidSegment({ 0, 0, 0 }, { 10, 0, 0 }, len) && Approx(len, 10.0));
    assert(!IsValidSegment({ 0, 0, 0 }, { 0, 0, 0 }, len));
    assert(!IsValidSegment({ 0, 0, 0 }, { 20000, 0, 0 }, len));
    assert(!IsValidSegment({ nan, 0, 0 }, { 10, 0, 0 }, len));
    assert(IsValidTerrainStep(0.25) && IsValidTerrainStep(4.0) && IsValidTerrainStep(64.0));
    assert(!IsValidTerrainStep(0.1) && !IsValidTerrainStep(100.0) && !IsValidTerrainStep(nan));

    // 2. Terrain raycast: flat plane y = 0
    {
        auto flat = [](double, double, double& y) { y = 0.0; return true; };
        TerrainHit hit{};
        assert(RaycastTerrain({ 0, 10, 0 }, { 20, -10, 0 }, 4.0, flat, hit));
        assert(Approx(hit.point.x, 10.0, 0.05) && Approx(hit.point.y, 0.0, 0.05));
        assert(Approx(hit.normal.x, 0.0) && Approx(hit.normal.y, 1.0) && Approx(hit.normal.z, 0.0));
        assert(Approx(hit.distance, std::sqrt(200.0), 0.05));

        // Above plane: no hit
        assert(!RaycastTerrain({ 0, 10, 0 }, { 20, 5, 0 }, 4.0, flat, hit));

        // Starting underground: immediate hit at t = 0
        assert(RaycastTerrain({ 5, -2, 3 }, { 20, 10, 3 }, 4.0, flat, hit));
        assert(Approx(hit.distance, 0.0) && Approx(hit.point.x, 5.0));
    }

    // 3. Terrain raycast: sloped hill y = 0.5 * x
    {
        auto slope = [](double x, double, double& y) { y = 0.5 * x; return true; };
        TerrainHit hit{};
        // Ray from (0, 10, 0) horizontally along +X hits y = 0.5*x at x = 20
        assert(RaycastTerrain({ 0, 10, 0 }, { 40, 10, 0 }, 4.0, slope, hit));
        assert(Approx(hit.point.x, 20.0, 0.05) && Approx(hit.point.y, 10.0, 0.05));
        // Normal to y = 0.5*x is normalize(-0.5, 1, 0)
        const double inv = 1.0 / std::sqrt(1.25);
        assert(Approx(hit.normal.x, -0.5 * inv, 1e-3) && Approx(hit.normal.y, inv, 1e-3) && Approx(hit.normal.z, 0.0, 1e-3));
    }

    // 4. Broadphase sphere-segment test
    {
        const Vec3 dir = { 1.0, 0.0, 0.0 };
        assert(SphereNearSegment({ 0, 0, 0 }, dir, 100.0, { 50, 10, 0 }, 15.0));
        assert(!SphereNearSegment({ 0, 0, 0 }, dir, 100.0, { 50, 20, 0 }, 15.0));
        assert(!SphereNearSegment({ 0, 0, 0 }, dir, 100.0, { 120, 0, 0 }, 15.0));
        assert(SphereNearSegment({ 0, 0, 0 }, dir, 100.0, { 110, 0, 0 }, 15.0));
        assert(!SphereNearSegment({ 0, 0, 0 }, dir, 100.0, { -20, 0, 0 }, 15.0));
    }

    // 5. Direct-fire intercept (gravity = 0)
    {
        FiringSolution sol{};
        // Stationary target at (100, 0, 0), speed 50 -> t = 2s, aim = (1, 0, 0)
        assert(ComputeFiringSolution({ 0, 0, 0 }, { 100, 0, 0 }, { 0, 0, 0 }, 50.0, 0.0, false, sol));
        assert(Approx(sol.flightTime, 2.0) && Approx(sol.aimDir.x, 1.0) && Approx(sol.intercept.x, 100.0));

        // Moving target crossing perpendicular: target at (0, 0, 100), vel (30, 0, 0), speed 50
        // (30t)^2 + 100^2 = (50t)^2 -> 1600 t^2 = 10000 -> t = 2.5s, intercept = (75, 0, 100)
        assert(ComputeFiringSolution({ 0, 0, 0 }, { 0, 0, 100 }, { 30, 0, 0 }, 50.0, 0.0, false, sol));
        assert(Approx(sol.flightTime, 2.5) && Approx(sol.intercept.x, 75.0) && Approx(sol.intercept.z, 100.0));
        assert(Approx(sol.aimDir.x, 0.6) && Approx(sol.aimDir.z, 0.8));

        // Linear case |targetVel| == speed (target moving perpendicular at same speed as shot)
        assert(ComputeFiringSolution({ 0, 0, 0 }, { 100, 0, 0 }, { -50, 0, 0 }, 50.0, 0.0, false, sol));
        assert(Approx(sol.flightTime, 1.0) && Approx(sol.intercept.x, 50.0));

        // Target fleeing faster than projectile -> no solution
        assert(!ComputeFiringSolution({ 0, 0, 0 }, { 100, 0, 0 }, { 60, 0, 0 }, 50.0, 0.0, false, sol));
    }

    // 6. Ballistic firing solution (gravity = 9.8, stationary)
    {
        const double g = 9.8;
        const double s = 50.0;
        FiringSolution low{}, high{};
        assert(ComputeFiringSolution({ 0, 0, 0 }, { 150, 0, 0 }, { 0, 0, 0 }, s, g, false, low));
        assert(ComputeFiringSolution({ 0, 0, 0 }, { 150, 0, 0 }, { 0, 0, 0 }, s, g, true, high));
        assert(high.flightTime > low.flightTime);
        assert(high.aimDir.y > low.aimDir.y);

        // Verify kinematics hit target exactly for both arcs
        auto checkArc = [&](const FiringSolution& sol, const Vec3& target) {
            const double t = sol.flightTime;
            const double px = sol.aimDir.x * s * t;
            const double py = sol.aimDir.y * s * t - 0.5 * g * t * t;
            const double pz = sol.aimDir.z * s * t;
            assert(Approx(px, target.x, 0.01) && Approx(py, target.y, 0.01) && Approx(pz, target.z, 0.01));
        };
        checkArc(low, { 150, 0, 0 });
        checkArc(high, { 150, 0, 0 });

        // Out of ballistic range (max range at 50 m/s is 2500 / 9.8 ≈ 255.1m)
        assert(!ComputeFiringSolution({ 0, 0, 0 }, { 300, 0, 0 }, { 0, 0, 0 }, s, g, false, low));
    }

    // 7. Ballistic firing solution against a moving target
    {
        const double g = 9.8;
        const double s = 60.0;
        const Vec3 origin{ 10, 5, -20 };
        const Vec3 tPos{ 110, 12, 40 };
        const Vec3 tVel{ -8, 0, 12 };
        FiringSolution sol{};
        assert(ComputeFiringSolution(origin, tPos, tVel, s, g, false, sol));
        const double t = sol.flightTime;
        const Vec3 projEnd{
            origin.x + sol.aimDir.x * s * t,
            origin.y + sol.aimDir.y * s * t - 0.5 * g * t * t,
            origin.z + sol.aimDir.z * s * t
        };
        const Vec3 targetEnd = Add(tPos, Scale(tVel, t));
        assert(Length(Sub(projEnd, targetEnd)) < 0.01);
        assert(Length(Sub(sol.intercept, targetEnd)) < 0.01);
    }

    return 0;
}
