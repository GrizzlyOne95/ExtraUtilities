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

#include "Game/ObjectBoundsCore.h"
#include "HostTest.h"

#include <cmath>
#include <limits>

namespace
{
	namespace Core = ExtraUtilities::ObjectBoundsCore;

	bool Near(double a, double b, double eps = 1.0e-6) noexcept
	{
		return std::fabs(a - b) <= eps;
	}

	Core::Mat3D MakeYawTransform(double radians, double px, double py, double pz) noexcept
	{
		const double c = std::cos(radians);
		const double s = std::sin(radians);
		Core::Mat3D m{};
		m.right[0] = c;  m.right[1] = 0.0; m.right[2] = -s;
		m.up[0] = 0.0;   m.up[1] = 1.0;    m.up[2] = 0.0;
		m.front[0] = s;  m.front[1] = 0.0; m.front[2] = c;
		m.posit[0] = px; m.posit[1] = py;  m.posit[2] = pz;
		return m;
	}

	void TestValidation()
	{
		const double nan = std::numeric_limits<double>::quiet_NaN();
		const double inf = std::numeric_limits<double>::infinity();

		HostTest::Expect(Core::IsValidBox({ { -1, 0, -2 }, { 1, 3, 2 } }), "normal box is valid");
		HostTest::Expect(Core::IsValidBox({ { 0, 0, 0 }, { 0, 0, 0 } }), "zero-volume point box is valid");
		HostTest::Expect(!Core::IsValidBox({ { 1e7, 1e7, 1e7 }, { -1e7, -1e7, -1e7 } }), "unseeded ObjBoundingBox sentinel is invalid");
		HostTest::Expect(!Core::IsValidBox({ { 2, 0, 0 }, { 1, 1, 1 } }), "inverted x box is invalid");
		HostTest::Expect(!Core::IsValidBox({ { nan, 0, 0 }, { 1, 1, 1 } }), "NaN box is invalid");
		HostTest::Expect(!Core::IsValidBox({ { -1, 0, 0 }, { inf, 1, 1 } }), "Inf box is invalid");

		HostTest::Expect(Core::IsValidRadius(5.5), "positive radius is valid");
		HostTest::Expect(!Core::IsValidRadius(0.0), "zero radius is invalid");
		HostTest::Expect(!Core::IsValidRadius(-1.0e30), "unbuilt class sentinel radius is invalid");
		HostTest::Expect(!Core::IsValidRadius(nan), "NaN radius is invalid");
		HostTest::Expect(!Core::IsValidRadius(1.0e7), "sentinel huge radius is invalid");
	}

	void TestSelectRadius()
	{
		double r = 0.0;
		HostTest::Expect(Core::SelectRadius(4.2, 5.0, r) && Near(r, 4.2), "prefers live entity radius");
		HostTest::Expect(Core::SelectRadius(0.0, 5.0, r) && Near(r, 5.0), "falls back to class radius when entity radius is zero");
		HostTest::Expect(Core::SelectRadius(-1.0, 3.5, r) && Near(r, 3.5), "falls back to class radius when entity radius is negative");
		HostTest::Expect(!Core::SelectRadius(0.0, -1.0e30, r), "rejects when neither radius is valid");
	}

	void TestWorldAabbIdentityAndTranslation()
	{
		const Core::Box local{ { -2.0, 0.0, -5.0 }, { 2.0, 4.0, 5.0 } };
		const Core::Mat3D mat = MakeYawTransform(0.0, 100.0, 12.5, -40.0);

		Core::Box world{};
		HostTest::Expect(Core::ComputeWorldAabb(local, mat, world), "translated AABB succeeds");
		HostTest::Expect(Near(world.min.x, 98.0) && Near(world.max.x, 102.0), "translated AABB x");
		HostTest::Expect(Near(world.min.y, 12.5) && Near(world.max.y, 16.5), "translated AABB y");
		HostTest::Expect(Near(world.min.z, -45.0) && Near(world.max.z, -35.0), "translated AABB z");
	}

	void TestWorldAabbRotation()
	{
		// Rectangular box: width 4 (X: -2..2), height 2 (Y: 0..2), length 10 (Z: -5..5).
		const Core::Box local{ { -2.0, 0.0, -5.0 }, { 2.0, 2.0, 5.0 } };

		// 90 degree yaw swaps X and Z extents.
		constexpr double kPi = 3.14159265358979323846;
		Core::Box rot90{};
		HostTest::Expect(Core::ComputeWorldAabb(local, MakeYawTransform(kPi * 0.5, 10.0, 0.0, 20.0), rot90), "90-deg yaw AABB");
		HostTest::Expect(Near(rot90.min.x, 5.0) && Near(rot90.max.x, 15.0), "90-deg yaw expands X to length");
		HostTest::Expect(Near(rot90.min.y, 0.0) && Near(rot90.max.y, 2.0), "90-deg yaw keeps Y");
		HostTest::Expect(Near(rot90.min.z, 18.0) && Near(rot90.max.z, 22.0), "90-deg yaw shrinks Z to width");

		// 45 degree yaw expands both X and Z to (ex + ez) * sqrt(2)/2 = 7 * 0.70710678.
		Core::Box rot45{};
		const double half45 = (2.0 + 5.0) * std::sqrt(0.5);
		HostTest::Expect(Core::ComputeWorldAabb(local, MakeYawTransform(kPi * 0.25, 0.0, 0.0, 0.0), rot45), "45-deg yaw AABB");
		HostTest::Expect(Near(rot45.min.x, -half45) && Near(rot45.max.x, half45), "45-deg yaw X extent");
		HostTest::Expect(Near(rot45.min.z, -half45) && Near(rot45.max.z, half45), "45-deg yaw Z extent");
	}

	void TestAttachedHierarchyCompose()
	{
		// Parent rotated +90 deg yaw at (50, 0, 0); child offset (0, 2, 3) in parent space.
		// Under +90 deg yaw, parent front is (1, 0, 0), so child world posit is (53, 2, 0).
		constexpr double kPi = 3.14159265358979323846;
		const Core::Mat3D parent = MakeYawTransform(kPi * 0.5, 50.0, 0.0, 0.0);
		const Core::Mat3D child = MakeYawTransform(0.0, 0.0, 2.0, 3.0);
		const Core::Mat3D world = Core::Compose(child, parent);

		HostTest::Expect(Near(world.posit[0], 53.0) && Near(world.posit[1], 2.0) && Near(world.posit[2], 0.0),
			"composed child world position");

		const Core::Box local{ { -1.0, -1.0, -1.0 }, { 1.0, 1.0, 1.0 } };
		Core::Box worldBox{};
		HostTest::Expect(Core::ComputeWorldAabb(local, world, worldBox), "composed child world AABB");
		HostTest::Expect(Near(worldBox.min.x, 52.0) && Near(worldBox.max.x, 54.0), "composed child AABB x");
		HostTest::Expect(Near(worldBox.min.y, 1.0) && Near(worldBox.max.y, 3.0), "composed child AABB y");
		HostTest::Expect(Near(worldBox.min.z, -1.0) && Near(worldBox.max.z, 1.0), "composed child AABB z");
	}

	void TestSphereIntersectsObb()
	{
		// Long narrow building: X in [-2, 2], Y in [0, 6], Z in [-10, 10], rotated 45 deg at origin.
		constexpr double kPi = 3.14159265358979323846;
		const Core::Box local{ { -2.0, 0.0, -10.0 }, { 2.0, 6.0, 10.0 } };
		const Core::Mat3D world = MakeYawTransform(kPi * 0.25, 0.0, 0.0, 0.0);

		// Center of box always hits.
		HostTest::Expect(Core::SphereIntersectsObb({ 0.0, 3.0, 0.0 }, 0.0, local, world), "zero-radius point inside OBB hits");

		// A point at (6, 3, -6) is inside the world AABB (~8.48 wide),
		// but in local space it is at right=(6,0,-6).(c,0,-s) = 6*sqrt(2) = 8.485 (outside [-2, 2])
		// and front=(6,0,-6).(s,0,c) = 0. Distance to OBB face is 8.485 - 2 = 6.485.
		HostTest::Expect(!Core::SphereIntersectsObb({ 6.0, 3.0, -6.0 }, 2.0, local, world),
			"sphere in AABB corner but clear of rotated OBB does not hit");
		HostTest::Expect(Core::SphereIntersectsObb({ 6.0, 3.0, -6.0 }, 6.6, local, world),
			"sphere reaching rotated OBB side hits");

		// Just beyond the +Z tip in world space: tip is along front=(s, 0, c) at distance 10.
		const double s = std::sqrt(0.5);
		HostTest::Expect(Core::SphereIntersectsObb({ 11.0 * s, 3.0, 11.0 * s }, 1.1, local, world),
			"sphere touching rotated OBB tip hits");
		HostTest::Expect(!Core::SphereIntersectsObb({ 11.0 * s, 3.0, 11.0 * s }, 0.9, local, world),
			"sphere just outside rotated OBB tip does not hit");

		// Above the roof (y = 6).
		HostTest::Expect(!Core::SphereIntersectsObb({ 0.0, 8.0, 0.0 }, 1.9, local, world),
			"sphere above OBB roof misses");
		HostTest::Expect(Core::SphereIntersectsObb({ 0.0, 8.0, 0.0 }, 2.1, local, world),
			"sphere touching OBB roof hits");

		// Degenerate matrix reports failure so callers can fall back to sphere-sphere.
		Core::Mat3D zeroMat{};
		zeroMat.right[0] = 0.0;
		bool hit = true;
		HostTest::Expect(!Core::TrySphereIntersectsObb({ 0.0, 0.0, 0.0 }, 5.0, local, zeroMat, hit) && !hit,
			"degenerate matrix returns false from TrySphereIntersectsObb");
		HostTest::Expect(!Core::SphereIntersectsObb({ 0.0, 0.0, 0.0 }, 5.0, local, zeroMat),
			"degenerate matrix fails closed");
	}
}

int main()
{
	TestValidation();
	TestSelectRadius();
	TestWorldAabbIdentityAndTranslation();
	TestWorldAabbRotation();
	TestAttachedHierarchyCompose();
	TestSphereIntersectsObb();
	return HostTest::Finish("ObjectBoundsCore");
}
