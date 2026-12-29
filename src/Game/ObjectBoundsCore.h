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

// Engine-free math for object bounds, bounding-sphere radius selection,
// hierarchy transform composition, and sphere-vs-OBB clearance queries.

#include <cmath>

namespace ExtraUtilities::ObjectBoundsCore
{
	// ObjBoundingBox seeds min/max at +/-1e7; anything at or beyond 1e6 is
	// treated as uninitialized or corrupt rather than real world geometry.
	constexpr double kMaxValidCoord = 1.0e6;
	constexpr double kMinDet = 1.0e-12;

	struct Vec3
	{
		double x = 0.0;
		double y = 0.0;
		double z = 0.0;
	};

	struct Box
	{
		Vec3 min;
		Vec3 max;
	};

	// BZ row-vector 3x4 transform: world = x*right + y*up + z*front + posit.
	struct Mat3D
	{
		double right[3] = { 1.0, 0.0, 0.0 };
		double up[3] = { 0.0, 1.0, 0.0 };
		double front[3] = { 0.0, 0.0, 1.0 };
		double posit[3] = { 0.0, 0.0, 0.0 };
	};

	inline bool IsFiniteCoord(double v) noexcept
	{
		return std::isfinite(v) && std::fabs(v) < kMaxValidCoord;
	}

	inline bool IsValidVec3(const Vec3& v) noexcept
	{
		return IsFiniteCoord(v.x) && IsFiniteCoord(v.y) && IsFiniteCoord(v.z);
	}

	inline bool IsValidBox(const Box& box) noexcept
	{
		return IsValidVec3(box.min) && IsValidVec3(box.max) &&
			box.min.x <= box.max.x &&
			box.min.y <= box.max.y &&
			box.min.z <= box.max.z;
	}

	inline bool IsValidRadius(double radius) noexcept
	{
		return std::isfinite(radius) && radius > 0.0 && radius < kMaxValidCoord;
	}

	inline bool IsValidMat(const Mat3D& m) noexcept
	{
		for (int i = 0; i < 3; ++i)
		{
			if (!std::isfinite(m.right[i]) ||
				!std::isfinite(m.up[i]) ||
				!std::isfinite(m.front[i]) ||
				!IsFiniteCoord(m.posit[i]))
			{
				return false;
			}
		}
		return true;
	}

	// Prefer the live entity's radius when positive and finite; fall back to
	// the class radius for attached or non-entity objects.
	inline bool SelectRadius(double entityRadius, double classRadius, double& outRadius) noexcept
	{
		if (IsValidRadius(entityRadius))
		{
			outRadius = entityRadius;
			return true;
		}
		if (IsValidRadius(classRadius))
		{
			outRadius = classRadius;
			return true;
		}
		return false;
	}

	inline void Rotate(const Mat3D& m, const double v[3], double out[3]) noexcept
	{
		for (int k = 0; k < 3; ++k)
		{
			out[k] = v[0] * m.right[k] + v[1] * m.up[k] + v[2] * m.front[k];
		}
	}

	inline void Apply(const Mat3D& m, const double v[3], double out[3]) noexcept
	{
		Rotate(m, v, out);
		for (int k = 0; k < 3; ++k)
		{
			out[k] += m.posit[k];
		}
	}

	// Compose child local transform followed by parent transform.
	inline Mat3D Compose(const Mat3D& child, const Mat3D& parent) noexcept
	{
		Mat3D out{};
		Rotate(parent, child.right, out.right);
		Rotate(parent, child.up, out.up);
		Rotate(parent, child.front, out.front);
		Apply(parent, child.posit, out.posit);
		return out;
	}

	// Compute the tight world-aligned AABB enclosing localBox transformed by worldMat.
	inline bool ComputeWorldAabb(const Box& localBox, const Mat3D& worldMat, Box& outWorldBox) noexcept
	{
		if (!IsValidBox(localBox) || !IsValidMat(worldMat))
		{
			return false;
		}

		const double cx = 0.5 * (localBox.min.x + localBox.max.x);
		const double cy = 0.5 * (localBox.min.y + localBox.max.y);
		const double cz = 0.5 * (localBox.min.z + localBox.max.z);
		const double ex = 0.5 * (localBox.max.x - localBox.min.x);
		const double ey = 0.5 * (localBox.max.y - localBox.min.y);
		const double ez = 0.5 * (localBox.max.z - localBox.min.z);

		double wMin[3]{};
		double wMax[3]{};
		for (int k = 0; k < 3; ++k)
		{
			const double wc = cx * worldMat.right[k] + cy * worldMat.up[k] + cz * worldMat.front[k] + worldMat.posit[k];
			const double wh = ex * std::fabs(worldMat.right[k]) + ey * std::fabs(worldMat.up[k]) + ez * std::fabs(worldMat.front[k]);
			wMin[k] = wc - wh;
			wMax[k] = wc + wh;
		}

		const Box result{ { wMin[0], wMin[1], wMin[2] }, { wMax[0], wMax[1], wMax[2] } };
		if (!IsValidBox(result))
		{
			return false;
		}
		outWorldBox = result;
		return true;
	}

	inline double Dot(const double a[3], const double b[3]) noexcept
	{
		return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	}

	inline void Cross(const double a[3], const double b[3], double out[3]) noexcept
	{
		out[0] = a[1] * b[2] - a[2] * b[1];
		out[1] = a[2] * b[0] - a[0] * b[2];
		out[2] = a[0] * b[1] - a[1] * b[0];
	}

	// Invert worldPos = lx*right + ly*up + lz*front + posit using Cramer's rule.
	inline bool WorldToLocal(const Vec3& worldPos, const Mat3D& worldMat, Vec3& outLocal) noexcept
	{
		if (!IsValidVec3(worldPos) || !IsValidMat(worldMat))
		{
			return false;
		}

		double uCrossF[3]{};
		Cross(worldMat.up, worldMat.front, uCrossF);
		const double det = Dot(worldMat.right, uCrossF);
		if (!std::isfinite(det) || std::fabs(det) < kMinDet)
		{
			return false;
		}

		const double d[3] = {
			worldPos.x - worldMat.posit[0],
			worldPos.y - worldMat.posit[1],
			worldPos.z - worldMat.posit[2],
		};

		double fCrossR[3]{};
		double rCrossU[3]{};
		Cross(worldMat.front, worldMat.right, fCrossR);
		Cross(worldMat.right, worldMat.up, rCrossU);

		const double invDet = 1.0 / det;
		const Vec3 local{
			Dot(d, uCrossF) * invDet,
			Dot(d, fCrossR) * invDet,
			Dot(d, rCrossU) * invDet,
		};
		if (!std::isfinite(local.x) || !std::isfinite(local.y) || !std::isfinite(local.z))
		{
			return false;
		}
		outLocal = local;
		return true;
	}

	inline double Clamp(double v, double lo, double hi) noexcept
	{
		return v < lo ? lo : (v > hi ? hi : v);
	}

	inline bool SphereIntersectsSphere(const Vec3& a, double radiusA, const Vec3& b, double radiusB) noexcept
	{
		if (!IsValidVec3(a) || !IsValidVec3(b) || !std::isfinite(radiusA) || !std::isfinite(radiusB) ||
			radiusA < 0.0 || radiusB < 0.0)
		{
			return false;
		}
		const double dx = a.x - b.x;
		const double dy = a.y - b.y;
		const double dz = a.z - b.z;
		const double sum = radiusA + radiusB;
		return dx * dx + dy * dy + dz * dz <= sum * sum;
	}

	// Test whether a world-space sphere (center, radius) intersects the oriented
	// bounding box defined by localBox and worldMat. Assumes rigid or
	// uniform-scale orthogonal transforms (standard BZR MAT_3D).
	// Returns false if inputs or worldMat are invalid/degenerate (outIntersects
	// is set to false); otherwise returns true with the intersection result.
	inline bool TrySphereIntersectsObb(
		const Vec3& center,
		double radius,
		const Box& localBox,
		const Mat3D& worldMat,
		bool& outIntersects) noexcept
	{
		outIntersects = false;
		if (!IsValidVec3(center) || !std::isfinite(radius) || radius < 0.0 || !IsValidBox(localBox) || !IsValidMat(worldMat))
		{
			return false;
		}

		Vec3 localCenter{};
		if (!WorldToLocal(center, worldMat, localCenter))
		{
			return false;
		}

		const double localClosest[3] = {
			Clamp(localCenter.x, localBox.min.x, localBox.max.x),
			Clamp(localCenter.y, localBox.min.y, localBox.max.y),
			Clamp(localCenter.z, localBox.min.z, localBox.max.z),
		};

		double worldClosest[3]{};
		Apply(worldMat, localClosest, worldClosest);

		const double dx = center.x - worldClosest[0];
		const double dy = center.y - worldClosest[1];
		const double dz = center.z - worldClosest[2];
		outIntersects = (dx * dx + dy * dy + dz * dz <= radius * radius);
		return true;
	}

	inline bool SphereIntersectsObb(const Vec3& center, double radius, const Box& localBox, const Mat3D& worldMat) noexcept
	{
		bool intersects = false;
		return TrySphereIntersectsObb(center, radius, localBox, worldMat, intersects) && intersects;
	}
}
