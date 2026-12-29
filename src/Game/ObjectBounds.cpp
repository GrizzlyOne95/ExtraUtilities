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

#include "Game/ObjectBounds.h"
#include "Game/ObjectBoundsCore.h"
#include "Game/GameObjectHandle.h"
#include "LuaHelpers.h"
#include "Util/EngineAddresses.generated.h"
#include "Util/RuntimeGate.h"
#include "Util/SehGuard.h"
#include "bzr.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ExtraUtilities::Lua::ObjectBounds
{
	namespace
	{
		namespace Core = ObjectBoundsCore;

		using ObjBoundingBoxFn = void(__cdecl*)(void* obj76, float* outMin, float* outMax);

		// Verified GOG Redux 2.2.301 offsets:
		//   tagENTITY + 0x14: float sphereRadius (FUN_0062e590 / FUN_0062c4a0)
		//   GameObjectClass + 0x10C: float boxMin[3]
		//   GameObjectClass + 0x118: float boxMax[3]
		//   GameObjectClass + 0x130: float sphereRadius (-1e30f when unbuilt)
		//   OBJ76 + 0x20: MAT_3D transform
		//   OBJ76 + 0x78: OBJ76* parent
		//   OBJ76 + 0x7C: OBJ76* sibling
		constexpr std::size_t kEntSphereRadius = 0x14;
		constexpr std::size_t kClassBoxMin = 0x10C;
		constexpr std::size_t kClassBoxMax = 0x118;
		constexpr std::size_t kClassSphereRadius = 0x130;
		constexpr std::size_t kObjTransform = 0x20;
		constexpr std::size_t kObjParent = 0x78;
		constexpr std::size_t kObjSibling = 0x7C;
		constexpr int kMaxParentDepth = 32;
		constexpr double kBroadphaseSlack = 2.0;

		Core::Mat3D ReadObjMat(const void* obj76) noexcept
		{
			const auto& m = *reinterpret_cast<const BZR::MAT_3D*>(
				static_cast<const std::uint8_t*>(obj76) + kObjTransform);
			Core::Mat3D out{};
			out.right[0] = m.right_x; out.right[1] = m.right_y; out.right[2] = m.right_z;
			out.up[0] = m.up_x;       out.up[1] = m.up_y;       out.up[2] = m.up_z;
			out.front[0] = m.front_x; out.front[1] = m.front_y; out.front[2] = m.front_z;
			out.posit[0] = m.posit_x; out.posit[1] = m.posit_y; out.posit[2] = m.posit_z;
			return out;
		}

		bool ReadWorldTransformRaw(void* obj76, void* ent, Core::Mat3D& outWorldMat) noexcept
		{
			if (obj76 == nullptr)
			{
				return false;
			}

			Core::Mat3D mat = ReadObjMat(obj76);
			if (ent == nullptr)
			{
				// Attached child object (e.g. cargo on a tug): compose up the
				// OBJ76 parent chain to get the world transform.
				void* seen[kMaxParentDepth]{};
				int seenCount = 0;
				seen[seenCount++] = obj76;

				void* parent = *reinterpret_cast<void* const*>(
					static_cast<const std::uint8_t*>(obj76) + kObjParent);
				while (parent != nullptr && seenCount < kMaxParentDepth)
				{
					for (int i = 0; i < seenCount; ++i)
					{
						if (seen[i] == parent)
						{
							return false;
						}
					}
					seen[seenCount++] = parent;
					mat = Core::Compose(mat, ReadObjMat(parent));
					parent = *reinterpret_cast<void* const*>(
						static_cast<const std::uint8_t*>(parent) + kObjParent);
				}
				if (parent != nullptr)
				{
					return false;
				}
			}

			if (!Core::IsValidMat(mat))
			{
				return false;
			}
			outWorldMat = mat;
			return true;
		}

		bool ReadClassLocalBoxRaw(void* cls, Core::Box& outBox) noexcept
		{
			if (cls == nullptr)
			{
				return false;
			}
			const auto* bytes = static_cast<const std::uint8_t*>(cls);
			const float classRadius = *reinterpret_cast<const float*>(bytes + kClassSphereRadius);
			if (!Core::IsValidRadius(classRadius))
			{
				return false;
			}
			const auto* bmin = reinterpret_cast<const float*>(bytes + kClassBoxMin);
			const auto* bmax = reinterpret_cast<const float*>(bytes + kClassBoxMax);
			const Core::Box box{
				{ bmin[0], bmin[1], bmin[2] },
				{ bmax[0], bmax[1], bmax[2] },
			};
			if (!Core::IsValidBox(box))
			{
				return false;
			}
			outBox = box;
			return true;
		}

		bool ReadLocalBoxRaw(void* obj76, void* cls, Core::Box& outLocalBox) noexcept
		{
			if (obj76 == nullptr)
			{
				return false;
			}

			// ObjBoundingBox walks obj->sibling at +0x7C. Top-level roots have
			// sibling == nullptr; if an attached child has siblings, calling
			// ObjBoundingBox would include the parent's other children, so use
			// the class local box instead.
			void* sibling = *reinterpret_cast<void* const*>(
				static_cast<const std::uint8_t*>(obj76) + kObjSibling);
			const uintptr_t objBoundingBoxAddr = EngineAddresses::PathBlock::ObjBoundingBox;
			if (sibling == nullptr && objBoundingBoxAddr != 0)
			{
				float rawMin[3]{};
				float rawMax[3]{};
				reinterpret_cast<ObjBoundingBoxFn>(objBoundingBoxAddr)(obj76, rawMin, rawMax);
				const Core::Box box{
					{ rawMin[0], rawMin[1], rawMin[2] },
					{ rawMax[0], rawMax[1], rawMax[2] },
				};
				if (Core::IsValidBox(box))
				{
					outLocalBox = box;
					return true;
				}
			}

			return ReadClassLocalBoxRaw(cls, outLocalBox);
		}

		bool ReadRadiusRaw(void* ent, void* cls, double& outRadius) noexcept
		{
			const double entRadius = ent != nullptr
				? static_cast<double>(*reinterpret_cast<const float*>(
					static_cast<const std::uint8_t*>(ent) + kEntSphereRadius))
				: 0.0;
			const double clsRadius = cls != nullptr
				? static_cast<double>(*reinterpret_cast<const float*>(
					static_cast<const std::uint8_t*>(cls) + kClassSphereRadius))
				: 0.0;
			return Core::SelectRadius(entRadius, clsRadius, outRadius);
		}

		bool TryGetObjectBoundsSeh(BZR::GameObject* gameObj, Core::Box& outWorldBox) noexcept
		{
			__try
			{
				if (gameObj == nullptr)
				{
					return false;
				}
				void* ent = gameObj->ent;
				void* obj76 = gameObj->obj;
				void* cls = gameObj->objClass;
				Core::Mat3D worldMat{};
				Core::Box localBox{};
				if (!ReadWorldTransformRaw(obj76, ent, worldMat))
				{
					return false;
				}
				if (!ReadLocalBoxRaw(obj76, cls, localBox))
				{
					return false;
				}
				return Core::ComputeWorldAabb(localBox, worldMat, outWorldBox);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool TryGetObjectRadiusSeh(BZR::GameObject* gameObj, double& outRadius) noexcept
		{
			__try
			{
				if (gameObj == nullptr)
				{
					return false;
				}
				return ReadRadiusRaw(gameObj->ent, gameObj->objClass, outRadius);
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		bool IsIgnoredHandle(BZR::handle h, const BZR::handle* ignored, std::size_t ignoredCount) noexcept
		{
			for (std::size_t i = 0; i < ignoredCount; ++i)
			{
				if (ignored[i] == h)
				{
					return true;
				}
			}
			return false;
		}

		// Returns true if the scan succeeded; outClear is set to true when no
		// non-ignored live object intersects the sphere (center, radius).
		bool TryIsAreaClearSeh(
			const Core::Vec3& center,
			double radius,
			const BZR::handle* ignored,
			std::size_t ignoredCount,
			bool& outClear) noexcept
		{
			outClear = true;
			__try
			{
				const uintptr_t arenaBase = BZR::GameObject::kArenaBase;
				if (arenaBase == 0)
				{
					return false;
				}

				for (std::uint32_t slot = 0; slot < BZR::GameObject::kArenaSlotCount; ++slot)
				{
					const uintptr_t slotAddr = arenaBase + static_cast<uintptr_t>(slot) * BZR::GameObject::kArenaSlotSize;
					const std::uint32_t serial = *reinterpret_cast<const std::uint32_t*>(slotAddr + BZR::GameObject::kSerialOffset);
					if (serial == 0)
					{
						continue;
					}

					const BZR::handle h = (slot << 20) | (serial & 0xFFFFFu);
					if (ignoredCount != 0 && IsIgnoredHandle(h, ignored, ignoredCount))
					{
						continue;
					}

					auto* gameObj = reinterpret_cast<BZR::GameObject*>(slotAddr);
					void* ent = gameObj->ent;
					void* obj76 = gameObj->obj;
					void* cls = gameObj->objClass;

					double objRadius = 0.0;
					const bool hasRadius = ReadRadiusRaw(ent, cls, objRadius);

					const Core::Vec3 objPos{ gameObj->pos.x, gameObj->pos.y, gameObj->pos.z };
					const bool hasPos = Core::IsValidVec3(objPos);

					// Broadphase: skip distant top-level objects before computing
					// local bounds. Attached objects (ent == nullptr) skip
					// broadphase because gameObj->pos may not reflect the parent.
					// Double the bounding radius plus slack covers boxes whose
					// center is offset from gameObj->pos.
					if (ent != nullptr && hasRadius && hasPos &&
						!Core::SphereIntersectsSphere(center, radius, objPos, objRadius * 2.0 + kBroadphaseSlack))
					{
						continue;
					}

					Core::Mat3D worldMat{};
					Core::Box localBox{};
					if (ReadWorldTransformRaw(obj76, ent, worldMat))
					{
						if (ReadLocalBoxRaw(obj76, cls, localBox))
						{
							bool obbHit = false;
							if (Core::TrySphereIntersectsObb(center, radius, localBox, worldMat, obbHit))
							{
								if (obbHit)
								{
									outClear = false;
									return true;
								}
								continue;
							}
						}
						if (hasRadius)
						{
							const Core::Vec3 sphereCenter{ worldMat.posit[0], worldMat.posit[1], worldMat.posit[2] };
							if (Core::SphereIntersectsSphere(center, radius, sphereCenter, objRadius))
							{
								outClear = false;
								return true;
							}
						}
					}
					else if (hasRadius && hasPos)
					{
						if (Core::SphereIntersectsSphere(center, radius, objPos, objRadius))
						{
							outClear = false;
							return true;
						}
					}
				}

				outClear = true;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
				return false;
			}
		}

		// Validates ignoreHandle before any C++ heap allocations so a Lua
		// type error cannot longjmp past a C++ destructor.
		void ValidateIgnoreHandles(lua_State* L, int argIndex)
		{
			if (lua_isnoneornil(L, argIndex))
			{
				return;
			}
			if (lua_istable(L, argIndex))
			{
				const int len = static_cast<int>(lua_objlen(L, argIndex));
				for (int i = 1; i <= len; ++i)
				{
					lua_rawgeti(L, argIndex, i);
					const bool ok = lua_isnil(L, -1) || lua_islightuserdata(L, -1);
					lua_pop(L, 1);
					if (!ok)
					{
						luaL_argerror(L, argIndex, "ignoreHandle table must contain handles");
					}
				}
				return;
			}
			if (!lua_islightuserdata(L, argIndex))
			{
				luaL_typerror(L, argIndex, "handle");
			}
		}

		// Reads already-validated ignoreHandle(s) without calling any throwing
		// Lua API.
		void ReadValidatedIgnoreHandles(lua_State* L, int argIndex, std::vector<BZR::handle>& out)
		{
			if (lua_isnoneornil(L, argIndex))
			{
				return;
			}
			if (lua_istable(L, argIndex))
			{
				const int len = static_cast<int>(lua_objlen(L, argIndex));
				out.reserve(static_cast<std::size_t>(len));
				for (int i = 1; i <= len; ++i)
				{
					lua_rawgeti(L, argIndex, i);
					if (lua_islightuserdata(L, -1))
					{
						const auto h = static_cast<BZR::handle>(reinterpret_cast<uintptr_t>(lua_touserdata(L, -1)));
						if (h != 0)
						{
							out.push_back(h);
						}
					}
					lua_pop(L, 1);
				}
				return;
			}
			const auto h = static_cast<BZR::handle>(reinterpret_cast<uintptr_t>(lua_touserdata(L, argIndex)));
			if (h != 0)
			{
				out.push_back(h);
			}
		}
	}

	int GetObjectBounds(lua_State* L)
	{
		if (lua_isnoneornil(L, 1))
		{
			lua_pushnil(L);
			return 1;
		}
		const BZR::handle rawHandle = CheckHandle(L, 1);
		if (!RuntimeGate::IsSupported())
		{
			return PushUnsupportedBuild(L);
		}

		BZR::handle resolvedHandle = 0;
		BZR::GameObject* gameObj = nullptr;
		if (!GameObject::Detail::TryResolveHandleValue(static_cast<std::uint32_t>(rawHandle), resolvedHandle, gameObj))
		{
			lua_pushnil(L);
			return 1;
		}

		Core::Box worldBox{};
		const bool ok = Seh::CatchCpp("GetObjectBounds", [&] {
			return TryGetObjectBoundsSeh(gameObj, worldBox);
		}, false);
		if (!ok)
		{
			lua_pushnil(L);
			return 1;
		}

		lua_createtable(L, 0, 2);
		PushVector(L, BZR::VECTOR_3D{
			static_cast<float>(worldBox.min.x),
			static_cast<float>(worldBox.min.y),
			static_cast<float>(worldBox.min.z),
		});
		lua_setfield(L, -2, "min");
		PushVector(L, BZR::VECTOR_3D{
			static_cast<float>(worldBox.max.x),
			static_cast<float>(worldBox.max.y),
			static_cast<float>(worldBox.max.z),
		});
		lua_setfield(L, -2, "max");
		return 1;
	}

	int GetObjectRadius(lua_State* L)
	{
		if (lua_isnoneornil(L, 1))
		{
			lua_pushnil(L);
			return 1;
		}
		const BZR::handle rawHandle = CheckHandle(L, 1);
		if (!RuntimeGate::IsSupported())
		{
			return PushUnsupportedBuild(L);
		}

		BZR::handle resolvedHandle = 0;
		BZR::GameObject* gameObj = nullptr;
		if (!GameObject::Detail::TryResolveHandleValue(static_cast<std::uint32_t>(rawHandle), resolvedHandle, gameObj))
		{
			lua_pushnil(L);
			return 1;
		}

		double radius = 0.0;
		const bool ok = Seh::CatchCpp("GetObjectRadius", [&] {
			return TryGetObjectRadiusSeh(gameObj, radius);
		}, false);
		if (!ok)
		{
			lua_pushnil(L);
			return 1;
		}

		lua_pushnumber(L, radius);
		return 1;
	}

	int IsAreaClear(lua_State* L)
	{
		const bool posIsTableOrUserdata = lua_isuserdata(L, 1) || lua_istable(L, 1);
		const BZR::VECTOR_3D pos = CheckVectorOrSingles(L, 1);
		const int radiusArg = posIsTableOrUserdata ? 2 : 4;
		const int ignoreArg = radiusArg + 1;

		const Core::Vec3 center{ pos.x, pos.y, pos.z };
		if (!Core::IsValidVec3(center))
		{
			return luaL_argerror(L, 1, "position must be finite");
		}

		const double radius = luaL_checknumber(L, radiusArg);
		if (!std::isfinite(radius) || radius < 0.0 || radius >= Core::kMaxValidCoord)
		{
			return luaL_argerror(L, radiusArg, "radius must be a finite non-negative number");
		}

		ValidateIgnoreHandles(L, ignoreArg);

		if (!RuntimeGate::IsSupported())
		{
			return PushUnsupportedBuild(L);
		}

		std::vector<BZR::handle> ignored;
		ReadValidatedIgnoreHandles(L, ignoreArg, ignored);

		bool clear = true;
		const bool ok = Seh::CatchCpp("IsAreaClear", [&] {
			return TryIsAreaClearSeh(center, radius, ignored.data(), ignored.size(), clear);
		}, false);
		if (!ok)
		{
			lua_pushnil(L);
			return 1;
		}

		lua_pushboolean(L, clear ? 1 : 0);
		return 1;
	}
}
