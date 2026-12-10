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

// dllmain.cpp : Defines the entry point for the DLL application.

#include "BasicPatch.h"
#include "CrtFailure.h"
#include "LuaState.h"

#include <Windows.h>

static_assert(_WIN32); // BZR is 32 bit

BOOL WINAPI DllMain(
    HINSTANCE,
    DWORD fdwReason,
    LPVOID lpReserved)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        // Keep loader-lock work intentionally minimal. Normal runtime setup is
        // performed when luaopen_exu attaches EXU to the mission Lua state.
        // No DisableThreadLibraryCalls: Microsoft says not to use it in a DLL
        // linked to the static CRT (/MT).
        ExtraUtilities::CrtFailure::Install();
        break;

    case DLL_PROCESS_DETACH:
        // The Lua-state __gc sentinel normally unloads patches before we reach
        // here. Keep only a narrow emergency fallback for explicit FreeLibrary
        // so no native hook can remain pointed at an unloaded EXU DLL.
        if (lpReserved == nullptr && ExtraUtilities::Lua::state.Get() != nullptr)
        {
            ExtraUtilities::BasicPatch::UnloadAllPatches();
        }
        ExtraUtilities::Lua::state.Clear();
        break;
    }
    return TRUE;
}
