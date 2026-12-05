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

#include "Steam.h"
#include "Game/SteamIdentity.h"
#include "bzr.h"

#include <Windows.h>
#include <string>
#include "LuaHelpers.h"
#include "Util/FeatureQualification.h"
#include "Util/SehGuard.h"

namespace ExtraUtilities::Lua::Steam
{
	namespace
	{
		// Asks the game's own steam_api.dll (SDK of SteamClient017/SteamUser019,
		// the versions the exe requests) for the logged-in user, as OpenShim's
		// SteamPublicListing does. 0 when Steam is not running for this process
		// (GOG without Steam: the handles are 0) or the ID is not an individual.
		uint64_t ReadLocalSteam64() noexcept
		{
			using FnHandle = int(__cdecl*)();
			using FnClient = void*(__cdecl*)();
			using FnGetUser = void*(__cdecl*)(void* client, int user, int pipe, const char* version);
			using FnGetSteamId = uint64_t(__cdecl*)(void* steamUser);
			const HMODULE dll = GetModuleHandleW(L"steam_api.dll");
			if (!dll) return 0;
			const auto user = reinterpret_cast<FnHandle>(GetProcAddress(dll, "SteamAPI_GetHSteamUser"));
			const auto pipe = reinterpret_cast<FnHandle>(GetProcAddress(dll, "SteamAPI_GetHSteamPipe"));
			const auto client = reinterpret_cast<FnClient>(GetProcAddress(dll, "SteamClient"));
			const auto getUser = reinterpret_cast<FnGetUser>(GetProcAddress(dll, "SteamAPI_ISteamClient_GetISteamUser"));
			const auto getId = reinterpret_cast<FnGetSteamId>(GetProcAddress(dll, "SteamAPI_ISteamUser_GetSteamID"));
			if (!user || !pipe || !client || !getUser || !getId) return 0;
			__try
			{
				const int u = user(), p = pipe();
				void* const c = (u && p) ? client() : nullptr;
				void* const steamUser = c ? getUser(c, u, p, "SteamUser019") : nullptr;
				uint64_t out = 0;
				return steamUser && SteamIdentity::Decode(1, getId(steamUser), out) ? out : 0;
			}
			__except (Seh::Filter(GetExceptionCode())) { return 0; }
		}
	}

	int GetSteam64(lua_State* L)
	{
		static uint64_t cached = 0; // the logged-in user cannot change mid-process
		if (!cached) cached = ReadLocalSteam64();
		const auto text = std::to_string(cached);
		lua_pushlstring(L, text.data(), text.size());
		return 1;
	}
}
namespace ExtraUtilities::Lua::Steam
{
    namespace
    {
        bool ReadPlayerSteam64(unsigned short id, uint64_t& out) noexcept
        {
            using FindFn = void*(__cdecl*)(unsigned short);
            __try
            {
                if (!*BZR::Multiplayer::isNetGame) return false;
                const auto* player = static_cast<const unsigned char*>(reinterpret_cast<FindFn>(EngineAddresses::Multiplayer::FindNetPlayer)(id));
                if (!player || *reinterpret_cast<const unsigned short*>(player + 0x28) != id) return false;
                // The released NetPlayer constructor copies its UserId to +0x30.
                // UserId's Steam constructor writes tag 1 and the 64-bit ID at +8;
                // the Steam converter rejects all other tags (including GOG).
                if (*reinterpret_cast<const uint32_t*>(player + 0x30) != 1) return false;
                const uint64_t value = *reinterpret_cast<const uint64_t*>(player + 0x38);
                return SteamIdentity::Decode(1, value, out);
            }
            __except (Seh::Filter(GetExceptionCode())) { return false; }
        }
    }

    bool TryGetPlayerSteam64(unsigned short id, uint64_t& out) noexcept
    {
        out = 0;
        if (!RuntimeGate::IsSupported()) return false;
        static bool qualified = false;
        if (!qualified) qualified = QualifyFeature("Player identity ", 4);
        return qualified && ReadPlayerSteam64(id, out);
    }

    int GetPlayerSteam64(lua_State* L)
    {
        const int id = luaL_checkint(L, 1);
        if (id < 0 || id > 65535) return luaL_argerror(L, 1, "network player id must be in 0..65535");
        uint64_t value = 0;
        if (!TryGetPlayerSteam64(static_cast<unsigned short>(id), value)) return PushUnsupportedBuild(L);
        const auto text = std::to_string(value);
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    }
}
