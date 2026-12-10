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


#pragma once

#include <Windows.h>

#include <csignal>
#include <cstdint>
#include <cstdlib>

namespace ExtraUtilities::CrtFailure
{
	// EXU has its own static CRT, so handlers a crash logger sets in another
	// CRT never see its failures, and the CRT's default ends the process with
	// no report. Raise an ordinary exception instead: the process's unhandled
	// exception filter (OpenShim's crash logger) then reports it.
	inline void __cdecl OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t)
	{
		RaiseException(0xC0000417, EXCEPTION_NONCONTINUABLE, 0, nullptr); // STATUS_INVALID_CRUNTIME_PARAMETER
	}

	// abort(), and so also std::terminate and pure virtual calls.
	inline void __cdecl OnAbort(int)
	{
		RaiseException(0x40000015, EXCEPTION_NONCONTINUABLE, 0, nullptr); // STATUS_FATAL_APP_EXIT
	}

	inline void Install()
	{
		_set_invalid_parameter_handler(&OnInvalidParameter);
		std::signal(SIGABRT, &OnAbort);
	}
}
