// Copyright (C) 2026 GrizzlyOne95
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

// Pure engine-independent math for terrain raycasting, line-of-sight broadphase,
// and direct-fire / ballistic firing solutions. Unit-tested on the host without
// the game executable.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ExtraUtilities::RaycastFiringCore
{
    struct Vec3
    {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };

    inline bool IsFinite(const Vec3& v) noexcept
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }

    inline Vec3 Add(const Vec3& a, const Vec3& b) noexcept { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
    inline Vec3 Sub(const Vec3& a, const Vec3& b) noexcept { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
    inline Vec3 Scale(const Vec3& v, double s) noexcept { return { v.x * s, v.y * s, v.z * s }; }
    inline double Dot(const Vec3& a, const Vec3& b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
    inline double LengthSq(const Vec3& v) noexcept { return Dot(v, v); }
    inline double Length(const Vec3& v) noexcept { return std::sqrt(LengthSq(v)); }

    inline bool Normalize(const Vec3& v, Vec3& out) noexcept
    {
        const double len = Length(v);
        if (!std::isfinite(len) || len < 1e-12) return false;
        out = { v.x / len, v.y / len, v.z / len };
        return true;
    }

    // ---- Segment validation ------------------------------------------------
    constexpr double kMinRayLength = 1e-6;
    constexpr double kMaxRayLength = 10000.0;
    constexpr double kDefaultTerrainStep = 4.0;
    constexpr double kMinTerrainStep = 0.25;
    constexpr double kMaxTerrainStep = 64.0;
    constexpr int kTerrainBisectIterations = 8;

    inline bool IsValidSegment(const Vec3& from, const Vec3& to, double& outLength) noexcept
    {
        if (!IsFinite(from) || !IsFinite(to)) return false;
        const double len = Length(Sub(to, from));
        if (!std::isfinite(len) || len < kMinRayLength || len > kMaxRayLength) return false;
        outLength = len;
        return true;
    }

    inline bool IsValidTerrainStep(double step) noexcept
    {
        return std::isfinite(step) && step >= kMinTerrainStep && step <= kMaxTerrainStep;
    }

    // ---- Terrain raycast (coarse march + bisection + central-diff normal) --
    struct TerrainHit
    {
        Vec3 point{};
        Vec3 normal{ 0.0, 1.0, 0.0 };
        double distance = 0.0;
    };

    template <class HeightAt>
    Vec3 EstimateTerrainNormal(double x, double z, HeightAt&& heightAt, double delta = 0.5) noexcept
    {
        double hL = 0.0, hR = 0.0, hD = 0.0, hU = 0.0;
        if (!heightAt(x - delta, z, hL) || !heightAt(x + delta, z, hR) ||
            !heightAt(x, z - delta, hD) || !heightAt(x, z + delta, hU))
        {
            return { 0.0, 1.0, 0.0 };
        }
        const double dhdx = (hR - hL) / (2.0 * delta);
        const double dhdz = (hU - hD) / (2.0 * delta);
        Vec3 n{};
        if (!Normalize({ -dhdx, 1.0, -dhdz }, n)) return { 0.0, 1.0, 0.0 };
        return n;
    }

    // Marches along segment [from, to] in steps of `step`, bisecting the first
    // crossing where ray.y <= terrainHeight(x, z). heightAt(x, z, outY) returns
    // false outside the playable/readable terrain.
    template <class HeightAt>
    bool RaycastTerrain(const Vec3& from, const Vec3& to, double step, HeightAt&& heightAt, TerrainHit& out) noexcept
    {
        double length = 0.0;
        if (!IsValidSegment(from, to, length) || !IsValidTerrainStep(step)) return false;

        const Vec3 dir = Scale(Sub(to, from), 1.0 / length);
        auto clearanceAt = [&](double dist, double& outClearance) noexcept -> bool {
            const double x = from.x + dir.x * dist;
            const double y = from.y + dir.y * dist;
            const double z = from.z + dir.z * dist;
            double ground = 0.0;
            if (!heightAt(x, z, ground) || !std::isfinite(ground)) return false;
            outClearance = y - ground;
            return true;
        };

        double prevT = 0.0;
        double prevC = 0.0;
        if (!clearanceAt(0.0, prevC)) return false;
        if (prevC <= 0.0)
        {
            out.point = from;
            out.normal = EstimateTerrainNormal(from.x, from.z, heightAt);
            out.distance = 0.0;
            return true;
        }

        double t = step;
        bool reachedEnd = false;
        while (!reachedEnd)
        {
            if (t >= length)
            {
                t = length;
                reachedEnd = true;
            }
            double currC = 0.0;
            if (!clearanceAt(t, currC)) return false;
            if (currC <= 0.0)
            {
                double lo = prevT;
                double hi = t;
                for (int i = 0; i < kTerrainBisectIterations; ++i)
                {
                    const double mid = 0.5 * (lo + hi);
                    double midC = 0.0;
                    if (!clearanceAt(mid, midC)) break;
                    if (midC <= 0.0) hi = mid;
                    else lo = mid;
                }
                const double hitT = hi;
                out.point = { from.x + dir.x * hitT, from.y + dir.y * hitT, from.z + dir.z * hitT };
                out.normal = EstimateTerrainNormal(out.point.x, out.point.z, heightAt);
                out.distance = hitT;
                return true;
            }
            prevT = t;
            t += step;
        }
        return false;
    }

    // ---- Broadphase: sphere vs segment [from, from + dir * maxDist] --------
    inline bool SphereNearSegment(const Vec3& from, const Vec3& unitDir, double maxDist,
                                  const Vec3& center, double radius) noexcept
    {
        if (maxDist <= 0.0 || radius <= 0.0) return false;
        const Vec3 rel = Sub(center, from);
        const double proj = Dot(rel, unitDir);
        if (proj < -radius || proj > maxDist + radius) return false;
        const double clamped = std::clamp(proj, 0.0, maxDist);
        const Vec3 closest = Add(from, Scale(unitDir, clamped));
        const double distSq = LengthSq(Sub(center, closest));
        return distSq <= radius * radius;
    }

    // ---- Firing solution solver (direct-fire + ballistic arc) --------------
    struct FiringSolution
    {
        Vec3 aimDir{};
        Vec3 intercept{};
        double flightTime = 0.0;
    };

    inline bool SolveDirectFire(const Vec3& origin, const Vec3& targetPos, const Vec3& targetVel,
                                double speed, FiringSolution& out) noexcept
    {
        if (!IsFinite(origin) || !IsFinite(targetPos) || !IsFinite(targetVel) ||
            !std::isfinite(speed) || speed <= 1e-6)
        {
            return false;
        }
        const Vec3 r = Sub(targetPos, origin);
        const double c = Dot(r, r);
        if (c < 1e-12)
        {
            // Target is at origin; aim along velocity or +Z fallback.
            Vec3 fallback{};
            out.aimDir = Normalize(targetVel, fallback) ? fallback : Vec3{ 0.0, 0.0, 1.0 };
            out.intercept = targetPos;
            out.flightTime = 0.0;
            return true;
        }
        const double a = Dot(targetVel, targetVel) - speed * speed;
        const double b = 2.0 * Dot(r, targetVel);

        double t = -1.0;
        if (std::fabs(a) < 1e-9)
        {
            // Linear: b*t + c = 0
            if (b < -1e-9) t = -c / b;
        }
        else
        {
            const double disc = b * b - 4.0 * a * c;
            if (disc < 0.0) return false;
            const double sq = std::sqrt(disc);
            const double t1 = (-b - sq) / (2.0 * a);
            const double t2 = (-b + sq) / (2.0 * a);
            if (t1 > 0.0 && t2 > 0.0) t = (std::min)(t1, t2);
            else if (t1 > 0.0) t = t1;
            else if (t2 > 0.0) t = t2;
        }
        if (!(t > 0.0) || !std::isfinite(t)) return false;

        const Vec3 intercept = Add(targetPos, Scale(targetVel, t));
        Vec3 aim{};
        if (!Normalize(Sub(intercept, origin), aim)) return false;
        out.aimDir = aim;
        out.intercept = intercept;
        out.flightTime = t;
        return true;
    }

    // Exact stationary ballistic arc under gravity `g > 0` on -Y:
    // P(t) = origin + aimDir * speed * t - (0, 0.5 * g * t^2, 0).
    inline bool SolveBallisticStationary(const Vec3& origin, const Vec3& targetPos,
                                         double speed, double gravity, bool highArc,
                                         FiringSolution& out) noexcept
    {
        if (!IsFinite(origin) || !IsFinite(targetPos) ||
            !std::isfinite(speed) || speed <= 1e-6 ||
            !std::isfinite(gravity) || gravity <= 1e-6)
        {
            return false;
        }
        const Vec3 r = Sub(targetPos, origin);
        const double horizSq = r.x * r.x + r.z * r.z;
        const double horiz = std::sqrt(horizSq);
        const double dy = r.y;

        if (horiz < 1e-6)
        {
            // Pure vertical shot: y(t) = v_y * t - 0.5 * g * t^2 = dy
            // With v_y = +speed (upward) or -speed (downward if target is below).
            const double vy = (dy >= 0.0 || highArc) ? speed : -speed;
            const double disc = vy * vy - 2.0 * gravity * dy;
            if (disc < 0.0) return false;
            const double sq = std::sqrt(disc);
            const double t1 = (vy - sq) / gravity;
            const double t2 = (vy + sq) / gravity;
            double t = -1.0;
            if (highArc) t = (std::max)(t1, t2);
            else t = (t1 > 0.0) ? t1 : t2;
            if (!(t > 0.0) || !std::isfinite(t)) return false;
            out.aimDir = { 0.0, vy >= 0.0 ? 1.0 : -1.0, 0.0 };
            out.intercept = targetPos;
            out.flightTime = t;
            return true;
        }

        const double s2 = speed * speed;
        const double s4 = s2 * s2;
        const double disc = s4 - gravity * (gravity * horizSq + 2.0 * dy * s2);
        if (disc < 0.0) return false;

        const double sq = std::sqrt(disc);
        const double tanTheta = (highArc ? (s2 + sq) : (s2 - sq)) / (gravity * horiz);
        const double cosTheta = 1.0 / std::sqrt(1.0 + tanTheta * tanTheta);
        const double sinTheta = tanTheta * cosTheta;
        const double t = horiz / (speed * cosTheta);
        if (!(t > 0.0) || !std::isfinite(t)) return false;

        const double invHoriz = 1.0 / horiz;
        out.aimDir = { r.x * invHoriz * cosTheta, sinTheta, r.z * invHoriz * cosTheta };
        out.intercept = targetPos;
        out.flightTime = t;
        return true;
    }

    // General firing solution: direct-fire when gravity == 0, ballistic when gravity > 0.
    inline bool ComputeFiringSolution(const Vec3& origin, const Vec3& targetPos, const Vec3& targetVel,
                                      double speed, double gravity, bool highArc,
                                      FiringSolution& out) noexcept
    {
        if (!std::isfinite(gravity) || gravity < 0.0) return false;
        if (gravity <= 1e-6)
        {
            return SolveDirectFire(origin, targetPos, targetVel, speed, out);
        }
        if (LengthSq(targetVel) < 1e-12)
        {
            return SolveBallisticStationary(origin, targetPos, speed, gravity, highArc, out);
        }

        // Fixed-point iteration for moving target under gravity.
        const double initialDist = Length(Sub(targetPos, origin));
        double t = initialDist > 1e-6 ? (initialDist / speed) : 0.1;
        FiringSolution candidate{};
        bool solved = false;
        for (int iter = 0; iter < 16; ++iter)
        {
            const Vec3 pred = Add(targetPos, Scale(targetVel, t));
            if (!SolveBallisticStationary(origin, pred, speed, gravity, highArc, candidate))
                return false;
            const double dt = std::fabs(candidate.flightTime - t);
            t = candidate.flightTime;
            if (dt < 1e-5)
            {
                solved = true;
                break;
            }
        }
        if (!solved)
        {
            // Verify residual even if oscillation occurred near max range.
            const Vec3 pred = Add(targetPos, Scale(targetVel, candidate.flightTime));
            const Vec3 projPos = {
                origin.x + candidate.aimDir.x * speed * candidate.flightTime,
                origin.y + candidate.aimDir.y * speed * candidate.flightTime - 0.5 * gravity * candidate.flightTime * candidate.flightTime,
                origin.z + candidate.aimDir.z * speed * candidate.flightTime
            };
            if (Length(Sub(projPos, pred)) > 0.05) return false;
        }
        out = candidate;
        return true;
    }
}
