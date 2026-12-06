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

#include "ControlPanel.h"

#include "Hook.h"
#include "Util/AddressBytes.h"
#include "Util/Logging.h"
#include "LuaHelpers.h"
#include "OpenShimBridge.h"
#include "Util/SehGuard.h"
#include "Util/EngineAddresses.generated.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace ExtraUtilities::Lua::ControlPanel
{
	namespace
	{
		const uintptr_t& kScrapPilotHudDrawHookAddress = EngineAddresses::ControlPanel::ScrapPilotHudDrawHook;
		constexpr size_t kScrapPilotHudDrawHookLength = 10;
		const uintptr_t& kScrapLabelColorHookAddress = EngineAddresses::ControlPanel::ScrapLabelColorHook;
		const uintptr_t& kScrapValueColorHookAddress = EngineAddresses::ControlPanel::ScrapValueColorHook;
		const uintptr_t& kPilotLabelColorHookAddress = EngineAddresses::ControlPanel::PilotLabelColorHook;
		const uintptr_t& kPilotValueColorHookAddress = EngineAddresses::ControlPanel::PilotValueColorHook;
		constexpr size_t kScrapHudTextColorHookLength = 6;
		constexpr size_t kPilotHudTextColorHookLength = 7;
		constexpr size_t kScrapGroupStartIndex = 0;
		constexpr size_t kScrapGroupEndIndex = 2;
		constexpr size_t kPilotGroupStartIndex = 2;
		constexpr size_t kPilotGroupEndIndex = 4;
		constexpr uint32_t kDefaultHudTextColor = 0xFFFFFFFFu;
		constexpr size_t kCommandMenuButtonCount = 13;
		constexpr LONG kCommandMenuPointValidationGap = 0x40;

		using HudPaletteSelectorFn = char(__thiscall*)(void*);
		using ApplyScrapPilotHudOffsetFn = void(__cdecl*)();
		using OpenShimGetHudSpriteRectFn = BOOL(WINAPI*)(LPCSTR, int*, int*, int*, int*);
		using OpenShimSetHudSpriteRectFn = BOOL(WINAPI*)(LPCSTR, int, int, int, int);
		using OpenShimSetHudSpriteVisibleFn = BOOL(WINAPI*)(LPCSTR, BOOL);
		using OpenShimRestoreHudSpriteFn = BOOL(WINAPI*)(LPCSTR);
		using OpenShimRestoreAllHudSpritesFn = BOOL(WINAPI*)();
		using OpenShimGetScrapPilotHudTopLeftsFn =
			BOOL(WINAPI*)(int*, int*, int*, int*);
		using OpenShimSetScrapPilotHudTopLeftsFn =
			BOOL(WINAPI*)(int, int, int, int);
		using OpenShimRestoreScrapPilotHudStockFn = BOOL(WINAPI*)();

		OpenShimGetScrapPilotHudTopLeftsFn ResolveScrapPilotHudGetBridge();
		OpenShimSetScrapPilotHudTopLeftsFn ResolveScrapPilotHudSetBridge();
		OpenShimRestoreScrapPilotHudStockFn ResolveScrapPilotHudRestoreBridge();

		struct HudTextPoint
		{
			int* x = nullptr;
			int* y = nullptr;
		};

		struct CommandMenuRect
		{
			LONG left = 0;
			LONG top = 0;
			LONG right = 0;
			LONG bottom = 0;
		};

		enum class HudTextGroup : size_t
		{
			Scrap = 0,
			Pilot = 1
		};

		inline HudPaletteSelectorFn g_hudPaletteSelector = reinterpret_cast<HudPaletteSelectorFn>(EngineAddresses::ControlPanel::HudPaletteSelector);
		inline void* g_hudPaletteSelectorThis = reinterpret_cast<void*>(EngineAddresses::ControlPanel::HudPaletteSelectorThis);
		inline std::array<HudTextPoint, 4> g_scrapPilotHudTextPoints{ {
			{ reinterpret_cast<int*>(EngineAddresses::ControlPanel::scrapLabelX), reinterpret_cast<int*>(EngineAddresses::ControlPanel::scrapLabelY) },
			{ reinterpret_cast<int*>(EngineAddresses::ControlPanel::scrapValueX), reinterpret_cast<int*>(EngineAddresses::ControlPanel::scrapValueY) },
			{ reinterpret_cast<int*>(EngineAddresses::ControlPanel::pilotLabelX), reinterpret_cast<int*>(EngineAddresses::ControlPanel::pilotLabelY) },
			{ reinterpret_cast<int*>(EngineAddresses::ControlPanel::pilotValueX), reinterpret_cast<int*>(EngineAddresses::ControlPanel::pilotValueY) }
		} };
		inline std::array<int, 8> g_scrapPilotHudBaseline{};
		inline std::array<int, 8> g_scrapPilotHudOriginalBaseline{};
		inline std::array<int, 2> g_scrapPilotHudOffsetX{};
		inline std::array<int, 2> g_scrapPilotHudOffsetY{};
		inline std::array<int, 2> g_scrapPilotHudAppliedX{};
		inline std::array<int, 2> g_scrapPilotHudAppliedY{};
		inline uint32_t g_scrapHudColor = kDefaultHudTextColor;
		inline uint32_t g_pilotHudColor = kDefaultHudTextColor;
		inline bool g_scrapPilotHudBaselineValid = false;
		inline bool g_scrapPilotHudOriginalBaselineValid = false;
		inline const CommandMenuRect* g_commandMenuRects = nullptr;
		inline bool g_commandMenuRectsDiscoveryAttempted = false;

		uint32_t CheckHudColor(lua_State* L, int index, const char* label)
		{
			const lua_Number rawColor = luaL_checknumber(L, index);
			if (!std::isfinite(rawColor) ||
				rawColor < 0.0 ||
				rawColor > 4294967295.0 ||
				std::floor(rawColor) != rawColor)
			{
				luaL_error(L, "%s must be an unsigned 32-bit color value", label);
			}

			return static_cast<uint32_t>(rawColor);
		}

		constexpr size_t ToIndex(HudTextGroup group) noexcept
		{
			return static_cast<size_t>(group);
		}

		constexpr HudTextGroup GroupForPointIndex(size_t pointIndex) noexcept
		{
			return (pointIndex < kPilotGroupStartIndex) ? HudTextGroup::Scrap : HudTextGroup::Pilot;
		}

		constexpr size_t GetGroupStartIndex(HudTextGroup group) noexcept
		{
			return (group == HudTextGroup::Scrap) ? kScrapGroupStartIndex : kPilotGroupStartIndex;
		}

		constexpr size_t GetGroupEndIndex(HudTextGroup group) noexcept
		{
			return (group == HudTextGroup::Scrap) ? kScrapGroupEndIndex : kPilotGroupEndIndex;
		}

		void CaptureScrapPilotHudBaseline() noexcept
		{
			if (!RuntimeGate::IsSupported())
			{
				g_scrapPilotHudBaselineValid = false;
				return;
			}

			size_t baselineIndex = 0;
			for (const HudTextPoint& point : g_scrapPilotHudTextPoints)
			{
				if (point.x == nullptr || point.y == nullptr)
				{
					g_scrapPilotHudBaselineValid = false;
					return;
				}

				g_scrapPilotHudBaseline[baselineIndex++] = *point.x;
				g_scrapPilotHudBaseline[baselineIndex++] = *point.y;
			}

			if (!g_scrapPilotHudOriginalBaselineValid)
			{
				g_scrapPilotHudOriginalBaseline = g_scrapPilotHudBaseline;
				g_scrapPilotHudOriginalBaselineValid = true;
			}

			g_scrapPilotHudAppliedX.fill(0);
			g_scrapPilotHudAppliedY.fill(0);
			g_scrapPilotHudBaselineValid = true;
		}

		bool RestoreScrapPilotHudOriginalBaseline() noexcept
		{
			if (OpenShimRestoreScrapPilotHudStockFn fn = ResolveScrapPilotHudRestoreBridge())
			{
				if (!fn())
					return false;
				g_scrapPilotHudBaselineValid = false;
				CaptureScrapPilotHudBaseline();
				g_scrapPilotHudOffsetX.fill(0);
				g_scrapPilotHudOffsetY.fill(0);
				g_scrapPilotHudAppliedX.fill(0);
				g_scrapPilotHudAppliedY.fill(0);
				return g_scrapPilotHudBaselineValid;
			}

			if (!g_scrapPilotHudOriginalBaselineValid)
			{
				CaptureScrapPilotHudBaseline();
			}

			if (!g_scrapPilotHudOriginalBaselineValid)
			{
				return false;
			}

			size_t baselineIndex = 0;
			for (const HudTextPoint& point : g_scrapPilotHudTextPoints)
			{
				if (point.x == nullptr || point.y == nullptr)
				{
					return false;
				}

				*point.x = g_scrapPilotHudOriginalBaseline[baselineIndex++];
				*point.y = g_scrapPilotHudOriginalBaseline[baselineIndex++];
			}

			g_scrapPilotHudBaseline = g_scrapPilotHudOriginalBaseline;
			g_scrapPilotHudOffsetX.fill(0);
			g_scrapPilotHudOffsetY.fill(0);
			g_scrapPilotHudAppliedX.fill(0);
			g_scrapPilotHudAppliedY.fill(0);
			g_scrapPilotHudBaselineValid = true;
			return true;
		}

		bool ScrapPilotHudMatchesExpectedLayout() noexcept
		{
			if (!g_scrapPilotHudBaselineValid)
			{
				return false;
			}

			size_t baselineIndex = 0;
			for (size_t pointIndex = 0; pointIndex < g_scrapPilotHudTextPoints.size(); ++pointIndex)
			{
				const HudTextPoint& point = g_scrapPilotHudTextPoints[pointIndex];
				if (point.x == nullptr || point.y == nullptr)
				{
					return false;
				}

				const size_t groupIndex = ToIndex(GroupForPointIndex(pointIndex));
				const int expectedX = g_scrapPilotHudBaseline[baselineIndex++] + g_scrapPilotHudAppliedX[groupIndex];
				const int expectedY = g_scrapPilotHudBaseline[baselineIndex++] + g_scrapPilotHudAppliedY[groupIndex];
				if (*point.x != expectedX || *point.y != expectedY)
				{
					return false;
				}
			}

			return true;
		}

		void ApplyScrapPilotHudOffset() noexcept
		{
			if (!RuntimeGate::IsSupported())
			{
				return;
			}

			if (!ScrapPilotHudMatchesExpectedLayout())
			{
				CaptureScrapPilotHudBaseline();
			}

			if (!g_scrapPilotHudBaselineValid)
			{
				return;
			}

			if (OpenShimSetScrapPilotHudTopLeftsFn fn = ResolveScrapPilotHudSetBridge())
			{
				int scrapLeft = (std::min)(g_scrapPilotHudBaseline[0], g_scrapPilotHudBaseline[2]);
				int scrapTop = (std::min)(g_scrapPilotHudBaseline[1], g_scrapPilotHudBaseline[3]);
				int pilotLeft = (std::min)(g_scrapPilotHudBaseline[4], g_scrapPilotHudBaseline[6]);
				int pilotTop = (std::min)(g_scrapPilotHudBaseline[5], g_scrapPilotHudBaseline[7]);
				if (fn(
						scrapLeft + g_scrapPilotHudOffsetX[0],
						scrapTop + g_scrapPilotHudOffsetY[0],
						pilotLeft + g_scrapPilotHudOffsetX[1],
						pilotTop + g_scrapPilotHudOffsetY[1]))
				{
					g_scrapPilotHudAppliedX = g_scrapPilotHudOffsetX;
					g_scrapPilotHudAppliedY = g_scrapPilotHudOffsetY;
					return;
				}
			}

			size_t baselineIndex = 0;
			for (size_t pointIndex = 0; pointIndex < g_scrapPilotHudTextPoints.size(); ++pointIndex)
			{
				const HudTextPoint& point = g_scrapPilotHudTextPoints[pointIndex];
				const size_t groupIndex = ToIndex(GroupForPointIndex(pointIndex));

				*point.x = g_scrapPilotHudBaseline[baselineIndex++] + g_scrapPilotHudOffsetX[groupIndex];
				*point.y = g_scrapPilotHudBaseline[baselineIndex++] + g_scrapPilotHudOffsetY[groupIndex];
			}

			g_scrapPilotHudAppliedX = g_scrapPilotHudOffsetX;
			g_scrapPilotHudAppliedY = g_scrapPilotHudOffsetY;
		}

		void RefreshScrapPilotHudFallback() noexcept
		{
			// OpenShim owns persistence and mission-reset behavior when its HUD
			// bridge is available. Reapplying EXU's cached offset every draw would
			// otherwise resurrect a mission override after the shim restored the
			// user's INI baseline.
			if (ResolveScrapPilotHudSetBridge())
			{
				return;
			}

			ApplyScrapPilotHudOffset();
		}

		bool GetScrapPilotHudBaselineTopLeft(int& outLeft, int& outTop) noexcept
		{
			if (!g_scrapPilotHudBaselineValid)
			{
				CaptureScrapPilotHudBaseline();
			}

			if (!g_scrapPilotHudBaselineValid)
			{
				return false;
			}

			outLeft = g_scrapPilotHudBaseline[0];
			outTop = g_scrapPilotHudBaseline[1];
			for (size_t index = 2; index + 1 < g_scrapPilotHudBaseline.size(); index += 2)
			{
				outLeft = (outLeft < g_scrapPilotHudBaseline[index]) ? outLeft : g_scrapPilotHudBaseline[index];
				outTop = (outTop < g_scrapPilotHudBaseline[index + 1]) ? outTop : g_scrapPilotHudBaseline[index + 1];
			}

			return true;
		}

		bool GetHudBaselineTopLeft(HudTextGroup group, int& outLeft, int& outTop) noexcept
		{
			if (!g_scrapPilotHudBaselineValid)
			{
				CaptureScrapPilotHudBaseline();
			}

			if (!g_scrapPilotHudBaselineValid)
			{
				return false;
			}

			size_t startIndex = GetGroupStartIndex(group) * 2;
			const size_t endIndex = GetGroupEndIndex(group) * 2;
			outLeft = g_scrapPilotHudBaseline[startIndex];
			outTop = g_scrapPilotHudBaseline[startIndex + 1];
			for (size_t index = startIndex + 2; index + 1 < endIndex; index += 2)
			{
				outLeft = (outLeft < g_scrapPilotHudBaseline[index]) ? outLeft : g_scrapPilotHudBaseline[index];
				outTop = (outTop < g_scrapPilotHudBaseline[index + 1]) ? outTop : g_scrapPilotHudBaseline[index + 1];
			}

			return true;
		}

		bool GetHudCurrentTopLeft(HudTextGroup group, int& outLeft, int& outTop) noexcept
		{
			if (OpenShimGetScrapPilotHudTopLeftsFn fn = ResolveScrapPilotHudGetBridge())
			{
				int scrapLeft = 0;
				int scrapTop = 0;
				int pilotLeft = 0;
				int pilotTop = 0;
				if (fn(&scrapLeft, &scrapTop, &pilotLeft, &pilotTop))
				{
					outLeft = group == HudTextGroup::Scrap ? scrapLeft : pilotLeft;
					outTop = group == HudTextGroup::Scrap ? scrapTop : pilotTop;
					return true;
				}
			}

			if (!GetHudBaselineTopLeft(group, outLeft, outTop))
			{
				return false;
			}

			const size_t groupIndex = ToIndex(group);
			outLeft += g_scrapPilotHudAppliedX[groupIndex];
			outTop += g_scrapPilotHudAppliedY[groupIndex];
			return true;
		}

		void SetHudGroupOffset(HudTextGroup group, int x, int y) noexcept
		{
			const size_t groupIndex = ToIndex(group);
			g_scrapPilotHudOffsetX[groupIndex] = x;
			g_scrapPilotHudOffsetY[groupIndex] = y;
		}

		inline ApplyScrapPilotHudOffsetFn g_applyScrapPilotHudOffsetFn = &RefreshScrapPilotHudFallback;

		OpenShimGetHudSpriteRectFn ResolveHudSpriteGetRectBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimGetHudSpriteRectFn> bridge{
				"OpenShimGetHudSpriteRect",
				"[EXU::ControlPanel] OpenShim HUD sprite get-rect bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetHudSpriteRectFn ResolveHudSpriteRectBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetHudSpriteRectFn> bridge{
				"OpenShimSetHudSpriteRect",
				"[EXU::ControlPanel] OpenShim HUD sprite rect bridge unavailable" };
			return bridge.Get();
		}

		OpenShimSetHudSpriteVisibleFn ResolveHudSpriteVisibleBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetHudSpriteVisibleFn> bridge{
				"OpenShimSetHudSpriteVisible",
				"[EXU::ControlPanel] OpenShim HUD sprite visibility bridge unavailable" };
			return bridge.Get();
		}

		OpenShimRestoreHudSpriteFn ResolveRestoreHudSpriteBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimRestoreHudSpriteFn> bridge{
				"OpenShimRestoreHudSprite",
				"[EXU::ControlPanel] OpenShim HUD sprite restore bridge unavailable" };
			return bridge.Get();
		}

		OpenShimRestoreAllHudSpritesFn ResolveRestoreAllHudSpritesBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimRestoreAllHudSpritesFn> bridge{
				"OpenShimRestoreAllHudSprites",
				"[EXU::ControlPanel] OpenShim HUD sprite restore-all bridge unavailable" };
			return bridge.Get();
		}

		OpenShimGetScrapPilotHudTopLeftsFn ResolveScrapPilotHudGetBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimGetScrapPilotHudTopLeftsFn> bridge{ "OpenShimGetScrapPilotHudTopLefts" };
			return bridge.Get();
		}

		OpenShimSetScrapPilotHudTopLeftsFn ResolveScrapPilotHudSetBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimSetScrapPilotHudTopLeftsFn> bridge{ "OpenShimSetScrapPilotHudTopLefts" };
			return bridge.Get();
		}

		OpenShimRestoreScrapPilotHudStockFn ResolveScrapPilotHudRestoreBridge()
		{
			static constinit OpenShimBridge::CachedExport<OpenShimRestoreScrapPilotHudStockFn> bridge{ "OpenShimRestoreScrapPilotHudStock" };
			return bridge.Get();
		}

		bool IsReasonableCommandMenuRect(const CommandMenuRect& rect) noexcept
		{
			const LONG width = rect.right - rect.left;
			const LONG height = rect.bottom - rect.top;
			return rect.left >= 0 &&
				rect.left <= 200 &&
				rect.top >= 0 &&
				rect.top <= 400 &&
				rect.right > rect.left &&
				rect.right <= 500 &&
				rect.bottom > rect.top &&
				rect.bottom <= 500 &&
				width >= 200 &&
				width <= 400 &&
				height >= 12 &&
				height <= 40;
		}

		bool MatchesCommandMenuRectArray(const CommandMenuRect* rects) noexcept
		{
			if (rects == nullptr)
			{
				return false;
			}

			__try
			{
				const CommandMenuRect& first = rects[0];
				if (!IsReasonableCommandMenuRect(first))
				{
					return false;
				}

				const LONG expectedLeft = first.left;
				const LONG expectedRight = first.right;
				LONG previousTop = first.top;
				LONG previousBottom = first.bottom;

				for (size_t index = 1; index < kCommandMenuButtonCount; ++index)
				{
					const CommandMenuRect& rect = rects[index];
					if (!IsReasonableCommandMenuRect(rect))
					{
						return false;
					}

					if (std::abs(rect.left - expectedLeft) > 4 ||
						std::abs(rect.right - expectedRight) > 4)
					{
						return false;
					}

					if (rect.top < previousTop || rect.bottom < previousBottom)
					{
						return false;
					}

					const LONG topStep = rect.top - previousTop;
					const LONG bottomStep = rect.bottom - previousBottom;
					if (topStep < 8 || topStep > 40 || bottomStep < 8 || bottomStep > 40)
					{
						return false;
					}

					previousTop = rect.top;
					previousBottom = rect.bottom;
				}

				return (rects[kCommandMenuButtonCount - 1].bottom - first.top) >= 200;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}

			return false;
		}

		bool MatchesCommandMenuPointArray(const POINT* points, const CommandMenuRect* rects) noexcept
		{
			if (points == nullptr || rects == nullptr)
			{
				return false;
			}

			__try
			{
				LONG previousX = points[0].x;
				for (size_t index = 0; index < kCommandMenuButtonCount; ++index)
				{
					const POINT& point = points[index];
					const CommandMenuRect& rect = rects[index];
					const LONG midpointY = (rect.top + rect.bottom) / 2;

					if (point.x < (rect.left + 8) || point.x > (rect.right - 8))
					{
						return false;
					}

					if (std::abs(point.y - midpointY) > 3)
					{
						return false;
					}

					if (index > 0 && std::abs(point.x - previousX) > 4)
					{
						return false;
					}

					previousX = point.x;
				}

				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}

			return false;
		}

		bool DiscoverCommandMenuRects() noexcept
		{
			if (g_commandMenuRectsDiscoveryAttempted)
			{
				return g_commandMenuRects != nullptr;
			}

			g_commandMenuRectsDiscoveryAttempted = true;

			HMODULE module = GetModuleHandleA(nullptr);
			if (module == nullptr)
			{
				return false;
			}

			auto* dosHeader = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
			if (dosHeader->e_magic != IMAGE_DOS_SIGNATURE)
			{
				return false;
			}

			auto* ntHeaders = reinterpret_cast<const IMAGE_NT_HEADERS*>(
				reinterpret_cast<const uint8_t*>(module) + dosHeader->e_lfanew);
			if (ntHeaders->Signature != IMAGE_NT_SIGNATURE)
			{
				return false;
			}

			auto* section = IMAGE_FIRST_SECTION(const_cast<IMAGE_NT_HEADERS*>(ntHeaders));
			for (unsigned sectionIndex = 0; sectionIndex < ntHeaders->FileHeader.NumberOfSections; ++sectionIndex, ++section)
			{
				if (std::memcmp(section->Name, ".data", 5) != 0)
				{
					continue;
				}

				const auto* sectionBase = reinterpret_cast<const uint8_t*>(module) + section->VirtualAddress;
				const size_t scanSize = static_cast<size_t>(section->SizeOfRawData);
				const size_t rectSpan = sizeof(CommandMenuRect) * kCommandMenuButtonCount;
				if (scanSize < rectSpan)
				{
					return false;
				}

				for (size_t offset = 0; offset + rectSpan <= scanSize; offset += sizeof(LONG))
				{
					const auto* candidate = reinterpret_cast<const CommandMenuRect*>(sectionBase + offset);
					if (!MatchesCommandMenuRectArray(candidate))
					{
						continue;
					}

					const auto* pointSearchBase = reinterpret_cast<const uint8_t*>(candidate) + rectSpan;
					bool matchedPointArray = false;
					for (LONG gap = 0; gap <= kCommandMenuPointValidationGap; gap += sizeof(LONG))
					{
						const auto* pointCandidate = reinterpret_cast<const POINT*>(pointSearchBase + gap);
						if (MatchesCommandMenuPointArray(pointCandidate, candidate))
						{
							matchedPointArray = true;
							break;
						}
					}

					if (!matchedPointArray)
					{
						continue;
					}

					g_commandMenuRects = candidate;
					Logging::LogMessage(
						"[EXU::ControlPanel] command menu rect table discovered at 0x%p (%ld,%ld,%ld,%ld)",
						candidate,
						candidate[0].left,
						candidate[0].top,
						candidate[kCommandMenuButtonCount - 1].right,
						candidate[kCommandMenuButtonCount - 1].bottom);
					return true;
				}

				return false;
			}

			return false;
		}

		bool GetCommandMenuRectBounds(CommandMenuRect& outRect) noexcept
		{
			if (!g_commandMenuRects && !DiscoverCommandMenuRects())
			{
				return false;
			}

			if (g_commandMenuRects == nullptr)
			{
				return false;
			}

			__try
			{
				outRect = g_commandMenuRects[0];
				for (size_t index = 1; index < kCommandMenuButtonCount; ++index)
				{
					const CommandMenuRect& rect = g_commandMenuRects[index];
					outRect.left = (rect.left < outRect.left) ? rect.left : outRect.left;
					outRect.top = (rect.top < outRect.top) ? rect.top : outRect.top;
					outRect.right = (rect.right > outRect.right) ? rect.right : outRect.right;
					outRect.bottom = (rect.bottom > outRect.bottom) ? rect.bottom : outRect.bottom;
				}

				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}

			g_commandMenuRects = nullptr;
			g_commandMenuRectsDiscoveryAttempted = false;
			return false;
		}

		static void __declspec(naked) ScrapPilotHudDrawHook()
		{
			__asm
			{
				mov ecx, dword ptr [g_hudPaletteSelectorThis]
				call dword ptr [g_hudPaletteSelector]
				mov byte ptr [ebp-0x19], al

				pushfd
				pushad
				call dword ptr [g_applyScrapPilotHudOffsetFn]
				popad
				popfd

				ret
			}
		}

		static void __declspec(naked) ScrapLabelColorHook()
		{
			__asm
			{
				pop ecx
				mov eax, dword ptr [g_scrapHudColor]
				push eax
				push ecx
				ret
			}
		}

		static void __declspec(naked) ScrapValueColorHook()
		{
			__asm
			{
				pop ecx
				mov eax, dword ptr [g_scrapHudColor]
				push eax
				push ecx
				ret
			}
		}

		static void __declspec(naked) PilotLabelColorHook()
		{
			__asm
			{
				pop ecx
				mov edx, dword ptr [g_pilotHudColor]
				push edx
				push ecx
				ret
			}
		}

		static void __declspec(naked) PilotValueColorHook()
		{
			__asm
			{
				pop ecx
				mov edx, dword ptr [g_pilotHudColor]
				push edx
				push ecx
				ret
			}
		}

		// The colour hooks start off; ApplyHudColorOwnership turns them on
		// from Init when OpenShim does not own HUD text colour. Deciding in the
		// static initializer called into winmm.dll under the loader lock and
		// froze the answer for the life of the DLL.
		constexpr BasicPatch::Status ScrapPilotColorHookInitialStatus()
		{
			return BasicPatch::Status::INACTIVE;
		}

		inline Hook g_scrapPilotHudDrawHook(
			kScrapPilotHudDrawHookAddress,
			&ScrapPilotHudDrawHook,
			kScrapPilotHudDrawHookLength,
			BasicPatch::Status::ACTIVE,
			AddressBytes::With({ 0xB9, 0x00, 0x00, 0x00, 0x00, 0xE8, 0x76, 0x50, 0xEB, 0xFF }, 1,
				EngineAddresses::ControlPanel::HudPaletteSelectorThis));
		inline Hook g_scrapLabelColorHook(
			kScrapLabelColorHookAddress,
			&ScrapLabelColorHook,
			kScrapHudTextColorHookLength,
			ScrapPilotColorHookInitialStatus(),
			{ 0xA1, 0x5C, 0x75, 0x91, 0x00, 0x50 });
		inline Hook g_scrapValueColorHook(
			kScrapValueColorHookAddress,
			&ScrapValueColorHook,
			kPilotHudTextColorHookLength,
			ScrapPilotColorHookInitialStatus(),
			{ 0x8B, 0x15, 0x5C, 0x75, 0x91, 0x00, 0x52 });
		inline Hook g_pilotLabelColorHook(
			kPilotLabelColorHookAddress,
			&PilotLabelColorHook,
			kPilotHudTextColorHookLength,
			ScrapPilotColorHookInitialStatus(),
			{ 0x8B, 0x15, 0x5C, 0x75, 0x91, 0x00, 0x52 });
		inline Hook g_pilotValueColorHook(
			kPilotValueColorHookAddress,
			&PilotValueColorHook,
			kPilotHudTextColorHookLength,
			ScrapPilotColorHookInitialStatus(),
			{ 0x8B, 0x0D, 0x5C, 0x75, 0x91, 0x00, 0x51 });
	}

	bool ApplyHudColorOwnership()
	{
		// OpenShim owns the persistent stock/legacy HUD policy. Its legacy
		// implementation patches these same color-load instructions directly;
		// installing EXU's white-default hooks afterward masks those colors.
		const bool openShimOwns = OpenShimBridge::HasExport("OpenShimRestoreScrapPilotHudStock");
		for (Hook* hook : { &g_scrapLabelColorHook, &g_scrapValueColorHook, &g_pilotLabelColorHook, &g_pilotValueColorHook })
		{
			hook->SetStatus(!openShimOwns);
		}
		return openShimOwns;
	}

	void ResetMissionState() noexcept
	{
		const bool moved =
			g_scrapPilotHudOffsetX[0] != 0 || g_scrapPilotHudOffsetX[1] != 0 ||
			g_scrapPilotHudOffsetY[0] != 0 || g_scrapPilotHudOffsetY[1] != 0;
		if (moved)
		{
			RestoreScrapPilotHudOriginalBaseline();
		}
		g_scrapHudColor = kDefaultHudTextColor;
		g_pilotHudColor = kDefaultHudTextColor;
	}

	bool TryGetScrapPilotHudTopLefts(int& scrapLeft, int& scrapTop, int& pilotLeft, int& pilotTop) noexcept
	{
		return GetHudCurrentTopLeft(HudTextGroup::Scrap, scrapLeft, scrapTop) &&
			GetHudCurrentTopLeft(HudTextGroup::Pilot, pilotLeft, pilotTop);
	}

	bool RestoreScrapPilotHudTopLefts(
		int scrapLeft,
		int scrapTop,
		int pilotLeft,
		int pilotTop) noexcept
	{
		CaptureScrapPilotHudBaseline();

		int scrapBaselineLeft = 0;
		int scrapBaselineTop = 0;
		if (!GetHudBaselineTopLeft(HudTextGroup::Scrap, scrapBaselineLeft, scrapBaselineTop))
		{
			return false;
		}

		int pilotBaselineLeft = 0;
		int pilotBaselineTop = 0;
		if (!GetHudBaselineTopLeft(HudTextGroup::Pilot, pilotBaselineLeft, pilotBaselineTop))
		{
			return false;
		}

		SetHudGroupOffset(
			HudTextGroup::Scrap,
			scrapLeft - scrapBaselineLeft,
			scrapTop - scrapBaselineTop);
		SetHudGroupOffset(
			HudTextGroup::Pilot,
			pilotLeft - pilotBaselineLeft,
			pilotTop - pilotBaselineTop);
		ApplyScrapPilotHudOffset();
		return true;
	}

	int GetScrapPilotHudOffset(lua_State* L)
	{
		int baselineLeft = 0;
		int baselineTop = 0;
		int currentLeft = 0;
		int currentTop = 0;
		if (!GetScrapPilotHudBaselineTopLeft(baselineLeft, baselineTop) ||
			!GetHudCurrentTopLeft(HudTextGroup::Scrap, currentLeft, currentTop))
		{
			lua_pushnil(L);
			lua_pushnil(L);
			return 2;
		}

		int pilotLeft = 0;
		int pilotTop = 0;
		if (GetHudCurrentTopLeft(HudTextGroup::Pilot, pilotLeft, pilotTop))
		{
			currentLeft = (currentLeft < pilotLeft) ? currentLeft : pilotLeft;
			currentTop = (currentTop < pilotTop) ? currentTop : pilotTop;
		}

		lua_pushinteger(L, currentLeft - baselineLeft);
		lua_pushinteger(L, currentTop - baselineTop);
		return 2;
	}

	int SetScrapPilotHudOffset(lua_State* L)
	{
		const int offsetX = static_cast<int>(luaL_checkinteger(L, 1));
		const int offsetY = static_cast<int>(luaL_checkinteger(L, 2));
		SetHudGroupOffset(HudTextGroup::Scrap, offsetX, offsetY);
		SetHudGroupOffset(HudTextGroup::Pilot, offsetX, offsetY);

		ApplyScrapPilotHudOffset();
		Logging::LogMessage(
			"exu: scrap/pilot HUD text offset set to x=%d y=%d",
			offsetX,
			offsetY);
		return 0;
	}

	int RestoreScrapPilotHudDefault(lua_State* L)
	{
		(void)L;
		if (!RestoreScrapPilotHudOriginalBaseline())
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		Logging::LogMessage("exu: scrap/pilot HUD text restored to stock baseline");
		lua_pushboolean(L, 1);
		return 1;
	}

	int GetScrapPilotHudTopLeft(lua_State* L)
	{
		int scrapLeft = 0;
		int scrapTop = 0;
		int pilotLeft = 0;
		int pilotTop = 0;
		if (!GetHudCurrentTopLeft(HudTextGroup::Scrap, scrapLeft, scrapTop) ||
			!GetHudCurrentTopLeft(HudTextGroup::Pilot, pilotLeft, pilotTop))
		{
			lua_pushnil(L);
			lua_pushnil(L);
			return 2;
		}

		lua_pushinteger(L, (scrapLeft < pilotLeft) ? scrapLeft : pilotLeft);
		lua_pushinteger(L, (scrapTop < pilotTop) ? scrapTop : pilotTop);
		return 2;
	}

	int SetScrapPilotHudTopLeft(lua_State* L)
	{
		const int targetLeft = static_cast<int>(luaL_checkinteger(L, 1));
		const int targetTop = static_cast<int>(luaL_checkinteger(L, 2));

		int baselineLeft = 0;
		int baselineTop = 0;
		if (!GetScrapPilotHudBaselineTopLeft(baselineLeft, baselineTop))
		{
			return luaL_error(L, "scrap/pilot HUD baseline is not available");
		}

		const int offsetX = targetLeft - baselineLeft;
		const int offsetY = targetTop - baselineTop;
		SetHudGroupOffset(HudTextGroup::Scrap, offsetX, offsetY);
		SetHudGroupOffset(HudTextGroup::Pilot, offsetX, offsetY);
		ApplyScrapPilotHudOffset();

		Logging::LogMessage(
			"exu: scrap/pilot HUD top-left set to x=%d y=%d (offset x=%d y=%d)",
			targetLeft,
			targetTop,
			offsetX,
			offsetY);
		return 0;
	}

	int GetScrapHudTopLeft(lua_State* L)
	{
		int left = 0;
		int top = 0;
		if (!GetHudCurrentTopLeft(HudTextGroup::Scrap, left, top))
		{
			lua_pushnil(L);
			lua_pushnil(L);
			return 2;
		}

		lua_pushinteger(L, left);
		lua_pushinteger(L, top);
		return 2;
	}

	int SetScrapHudTopLeft(lua_State* L)
	{
		const int targetLeft = static_cast<int>(luaL_checkinteger(L, 1));
		const int targetTop = static_cast<int>(luaL_checkinteger(L, 2));

		int baselineLeft = 0;
		int baselineTop = 0;
		if (!GetHudBaselineTopLeft(HudTextGroup::Scrap, baselineLeft, baselineTop))
		{
			return luaL_error(L, "scrap HUD baseline is not available");
		}

		SetHudGroupOffset(
			HudTextGroup::Scrap,
			targetLeft - baselineLeft,
			targetTop - baselineTop);
		ApplyScrapPilotHudOffset();

		Logging::LogMessage(
			"exu: scrap HUD top-left set to x=%d y=%d",
			targetLeft,
			targetTop);
		return 0;
	}

	int GetPilotHudTopLeft(lua_State* L)
	{
		int left = 0;
		int top = 0;
		if (!GetHudCurrentTopLeft(HudTextGroup::Pilot, left, top))
		{
			lua_pushnil(L);
			lua_pushnil(L);
			return 2;
		}

		lua_pushinteger(L, left);
		lua_pushinteger(L, top);
		return 2;
	}

	int SetPilotHudTopLeft(lua_State* L)
	{
		const int targetLeft = static_cast<int>(luaL_checkinteger(L, 1));
		const int targetTop = static_cast<int>(luaL_checkinteger(L, 2));

		int baselineLeft = 0;
		int baselineTop = 0;
		if (!GetHudBaselineTopLeft(HudTextGroup::Pilot, baselineLeft, baselineTop))
		{
			return luaL_error(L, "pilot HUD baseline is not available");
		}

		SetHudGroupOffset(
			HudTextGroup::Pilot,
			targetLeft - baselineLeft,
			targetTop - baselineTop);
		ApplyScrapPilotHudOffset();

		Logging::LogMessage(
			"exu: pilot HUD top-left set to x=%d y=%d",
			targetLeft,
			targetTop);
		return 0;
	}

	int GetScrapHudColor(lua_State* L)
	{
		lua_pushnumber(L, static_cast<lua_Number>(g_scrapHudColor));
		return 1;
	}

	int SetScrapHudColor(lua_State* L)
	{
		g_scrapHudColor = CheckHudColor(L, 1, "scrap HUD color");
		Logging::LogMessage(
			"exu: scrap HUD color set to 0x%08X",
			g_scrapHudColor);
		return 0;
	}

	int GetPilotHudColor(lua_State* L)
	{
		lua_pushnumber(L, static_cast<lua_Number>(g_pilotHudColor));
		return 1;
	}

	int SetPilotHudColor(lua_State* L)
	{
		g_pilotHudColor = CheckHudColor(L, 1, "pilot HUD color");
		Logging::LogMessage(
			"exu: pilot HUD color set to 0x%08X",
			g_pilotHudColor);
		return 0;
	}

	int GetCommandMenuRect(lua_State* L)
	{
		CommandMenuRect rect = {};
		if (!GetCommandMenuRectBounds(rect))
		{
			lua_pushnil(L);
			lua_pushnil(L);
			lua_pushnil(L);
			lua_pushnil(L);
			return 4;
		}

		lua_pushinteger(L, rect.left);
		lua_pushinteger(L, rect.top);
		lua_pushinteger(L, rect.right);
		lua_pushinteger(L, rect.bottom);
		return 4;
	}

	int GetHudSpriteRect(lua_State* L)
	{
		const char* spriteName = luaL_checkstring(L, 1);
		if (spriteName == nullptr || spriteName[0] == '\0')
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: sprite name must not be empty");
		}

		int x = 0;
		int y = 0;
		int w = 0;
		int h = 0;
		if (OpenShimGetHudSpriteRectFn fn = ResolveHudSpriteGetRectBridge())
		{
			if (fn(spriteName, &x, &y, &w, &h))
			{
				lua_pushinteger(L, x);
				lua_pushinteger(L, y);
				lua_pushinteger(L, w);
				lua_pushinteger(L, h);
				return 4;
			}
		}

		lua_pushnil(L);
		lua_pushnil(L);
		lua_pushnil(L);
		lua_pushnil(L);
		return 4;
	}

	int SetHudSpriteRect(lua_State* L)
	{
		const char* spriteName = luaL_checkstring(L, 1);
		const int x = static_cast<int>(luaL_checkinteger(L, 2));
		const int y = static_cast<int>(luaL_checkinteger(L, 3));
		const int w = static_cast<int>(luaL_checkinteger(L, 4));
		const int h = static_cast<int>(luaL_checkinteger(L, 5));
		if (spriteName == nullptr || spriteName[0] == '\0')
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: sprite name must not be empty");
		}

		if (OpenShimSetHudSpriteRectFn fn = ResolveHudSpriteRectBridge())
		{
			const BOOL ok = fn(spriteName, x, y, w, h) ? TRUE : FALSE;
			Logging::LogMessage(
				"exu: SetHudSpriteRect('%s', %d, %d, %d, %d) => %s",
				spriteName,
				x,
				y,
				w,
				h,
				ok ? "true" : "false");
			lua_pushboolean(L, ok ? 1 : 0);
			return 1;
		}

		Logging::LogMessage("exu: SetHudSpriteRect('%s', ...) bridge unavailable", spriteName);
		lua_pushboolean(L, 0);
		return 1;
	}

	int SetHudSpriteVisible(lua_State* L)
	{
		const char* spriteName = luaL_checkstring(L, 1);
		const bool visible = lua_toboolean(L, 2) != 0;
		if (spriteName == nullptr || spriteName[0] == '\0')
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: sprite name must not be empty");
		}

		if (OpenShimSetHudSpriteVisibleFn fn = ResolveHudSpriteVisibleBridge())
		{
			const BOOL ok = fn(spriteName, visible ? TRUE : FALSE) ? TRUE : FALSE;
			Logging::LogMessage(
				"exu: SetHudSpriteVisible('%s', %s) => %s",
				spriteName,
				visible ? "true" : "false",
				ok ? "true" : "false");
			lua_pushboolean(L, ok ? 1 : 0);
			return 1;
		}

		Logging::LogMessage("exu: SetHudSpriteVisible('%s', %s) bridge unavailable",
			spriteName,
			visible ? "true" : "false");
		lua_pushboolean(L, 0);
		return 1;
	}

	int RestoreHudSprite(lua_State* L)
	{
		const char* spriteName = luaL_checkstring(L, 1);
		if (spriteName == nullptr || spriteName[0] == '\0')
		{
			return luaL_argerror(L, 1, "Extra Utilities Error: sprite name must not be empty");
		}

		if (OpenShimRestoreHudSpriteFn fn = ResolveRestoreHudSpriteBridge())
		{
			const BOOL ok = fn(spriteName) ? TRUE : FALSE;
			Logging::LogMessage(
				"exu: RestoreHudSprite('%s') => %s",
				spriteName,
				ok ? "true" : "false");
			lua_pushboolean(L, ok ? 1 : 0);
			return 1;
		}

		Logging::LogMessage("exu: RestoreHudSprite('%s') bridge unavailable", spriteName);
		lua_pushboolean(L, 0);
		return 1;
	}

	int RestoreAllHudSprites(lua_State* L)
	{
		if (OpenShimRestoreAllHudSpritesFn fn = ResolveRestoreAllHudSpritesBridge())
		{
			lua_pushboolean(L, fn() ? 1 : 0);
			return 1;
		}

		lua_pushboolean(L, 0);
		return 1;
	}

	int SelectAdd(lua_State* L)
	{
		BZR::handle h = CheckHandle(L, 1);
		BZR::GameObject* obj = BZR::GameObject::GetObj(h);
		if (obj != nullptr)
		{
			BZR::ControlPanel::SelectAdd(controlPanel, obj);
		}
		return 0;
	}

	int SelectNone(lua_State*)
	{
		if (RuntimeGate::IsSupported())
		{
			BZR::ControlPanel::SelectNone(controlPanel);
		}
		return 0;
	}

	int SelectOne(lua_State* L)
	{
		BZR::handle h = CheckHandle(L, 1);
		BZR::GameObject* obj = BZR::GameObject::GetObj(h);
		if (obj != nullptr)
		{
			BZR::ControlPanel::SelectOne(controlPanel, obj);
		}
		return 0;
	}

	// Command-menu keys. ControlPanel::Render (GOG 0x004A08E0) reads the
	// COMMAND_CONTROLS bytes through BUTTON_MAP: a set byte for slot i picks
	// menu item i (decomp FUN_004a08e0 lines 1355-1377; slot command id at
	// ControlPanel+0x102C+i*0x18, label from CommandNameTable line 1396).
	// The per-frame input update FUN_006210a0 zeroes every bound byte before
	// it ORs in key edges, so a byte set here acts like one key press seen by
	// the next Render.
	namespace
	{
		constexpr size_t kCommandMenuSlotCount = 10;
		constexpr size_t kCommandControlsSize = 52;
		constexpr size_t kCommandSlotStride = 0x18;
		constexpr uintptr_t kPanelSelectedCountOffset = 0x188; // FUN_004a08e0 lines 512-528
		constexpr uintptr_t kPanelSlotCommandOffset = 0x102C;  // FUN_004a08e0 lines 1355, 980
		constexpr int kCommandNameCount = 26;                  // 0 No Action .. 25 Decloak

		// No network gate: EXU APIs leave multiplayer opt-in to the calling script.
		bool IsCommandMenuApiAllowed() noexcept
		{
			return RuntimeGate::IsSupported();
		}

		// Change-only decision log for the supported-build gate.
		void LogCommandMenuGateChange(bool allowed)
		{
			static int lastState = -1;
			const int gateState = allowed ? 1 : 0;
			if (gateState != lastState)
			{
				lastState = gateState;
				Logging::LogMessage("exu: command menu API %s",
					allowed ? "allowed (supported build)" : "refused (unsupported build)");
			}
		}

		// Maps 1-9/0 and the named keys to a BUTTON_MAP index; -1 if unknown.
		int CommandMenuKeyToButtonIndex(lua_State* L, int idx)
		{
			if (lua_type(L, idx) == LUA_TNUMBER)
			{
				const lua_Number value = lua_tonumber(L, idx);
				const int digit = static_cast<int>(value);
				if (static_cast<lua_Number>(digit) != value || digit < 0 || digit > 9)
				{
					return -1;
				}
				return digit == 0 ? 9 : digit - 1;
			}

			if (lua_type(L, idx) != LUA_TSTRING)
			{
				return -1;
			}

			const char* key = lua_tostring(L, idx);
			if (key[0] >= '0' && key[0] <= '9' && key[1] == '\0')
			{
				const int digit = key[0] - '0';
				return digit == 0 ? 9 : digit - 1;
			}
			if (std::strcmp(key, "space") == 0 || std::strcmp(key, "command") == 0)
			{
				return 10;
			}
			if (std::strcmp(key, "alt") == 0)
			{
				return 11;
			}
			if (std::strcmp(key, "back") == 0)
			{
				return 12;
			}
			return -1;
		}

		bool WriteCommandMenuButton(int buttonIndex) noexcept
		{
			__try
			{
				auto* const* buttonMap = reinterpret_cast<unsigned char* const*>(
					static_cast<uintptr_t>(EngineAddresses::ControlPanel::CommandButtonMap));
				unsigned char* target = buttonMap[buttonIndex];
				const uintptr_t begin = EngineAddresses::ControlPanel::CommandControlsBegin;
				const uintptr_t address = reinterpret_cast<uintptr_t>(target);
				if (address < begin || address >= begin + kCommandControlsSize)
				{
					return false;
				}
				*target = 1;
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}
			return false;
		}

		struct CommandMenuSnapshot
		{
			int selectedCount;
			int commandIds[kCommandMenuSlotCount];
			const char* names[kCommandMenuSlotCount];
		};

		bool ReadCommandMenuSnapshot(CommandMenuSnapshot& snapshot) noexcept
		{
			__try
			{
				// 0x00978E20 is the ControlPanel object itself, not a pointer:
				// static init FUN_004054e0 runs ctor FUN_0049f8e0 on it and registers
				// dtor FUN_00866970 (which references 0x00978E20 at 0x00866973).
				const uintptr_t panel = reinterpret_cast<uintptr_t>(controlPanel);
				if (panel == 0)
				{
					return false;
				}

				const auto* nameTable = reinterpret_cast<const char* const*>(
					static_cast<uintptr_t>(EngineAddresses::ControlPanel::CommandNameTable));
				snapshot.selectedCount = *reinterpret_cast<const int*>(panel + kPanelSelectedCountOffset);
				for (size_t slot = 0; slot < kCommandMenuSlotCount; ++slot)
				{
					const int id = *reinterpret_cast<const int*>(
						panel + kPanelSlotCommandOffset + slot * kCommandSlotStride);
					snapshot.commandIds[slot] = id;
					snapshot.names[slot] = (id > 0 && id < kCommandNameCount) ? nameTable[id * 2] : nullptr;
				}
				return true;
			}
			__except (Seh::Filter(GetExceptionCode()))
			{
			}
			return false;
		}
	}

	int PressCommandMenuKey(lua_State* L)
	{
		const int buttonIndex = CommandMenuKeyToButtonIndex(L, 1);
		if (buttonIndex < 0)
		{
			return luaL_argerror(L, 1, "expected 0-9, \"0\"-\"9\", \"space\", \"command\", \"alt\" or \"back\"");
		}

		const bool allowed = IsCommandMenuApiAllowed();
		LogCommandMenuGateChange(allowed);
		if (!allowed)
		{
			lua_pushboolean(L, 0);
			return 1;
		}

		const bool pressed = WriteCommandMenuButton(buttonIndex);
		if (!pressed)
		{
			Logging::LogMessage("exu: PressCommandMenuKey button %d -> failed", buttonIndex);
		}
		lua_pushboolean(L, pressed ? 1 : 0);
		return 1;
	}

	int GetCommandMenuItems(lua_State* L)
	{
		CommandMenuSnapshot snapshot = {};
		const bool allowed = IsCommandMenuApiAllowed();
		LogCommandMenuGateChange(allowed);
		if (!allowed || !ReadCommandMenuSnapshot(snapshot))
		{
			lua_pushnil(L);
			return 1;
		}

		static constexpr const char* kSlotKeys[kCommandMenuSlotCount] = {
			"1", "2", "3", "4", "5", "6", "7", "8", "9", "0" };

		lua_createtable(L, static_cast<int>(kCommandMenuSlotCount), 1);
		lua_pushinteger(L, snapshot.selectedCount);
		lua_setfield(L, -2, "selected");
		for (size_t slot = 0; slot < kCommandMenuSlotCount; ++slot)
		{
			lua_createtable(L, 0, 3);
			lua_pushstring(L, kSlotKeys[slot]);
			lua_setfield(L, -2, "key");
			lua_pushinteger(L, snapshot.commandIds[slot]);
			lua_setfield(L, -2, "id");
			if (snapshot.names[slot] != nullptr)
			{
				lua_pushstring(L, snapshot.names[slot]);
				lua_setfield(L, -2, "name");
			}
			lua_rawseti(L, -2, static_cast<int>(slot + 1));
		}
		return 1;
	}
}
