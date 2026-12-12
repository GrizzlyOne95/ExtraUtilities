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

#include "Util/DiagnosticReportApi.h"

#include "About.h"
#include "Util/BuildValidation.h"
#include "Util/DiagnosticReport.h"
#include "Util/EngineBuildSelection.h"
#include "Util/Logging.h"
#include "Util/RuntimeGate.h"

#include <Windows.h>

#include <cstdio>
#include <mutex>
#include <string>

namespace ExtraUtilities::Lua::DiagnosticReportApi
{
	namespace
	{
		namespace Report = ExtraUtilities::DiagnosticReport;

		std::mutex g_mutex;
		Report::State g_state;
		bool g_loggedWriteFailure = false;

		const char* StoreName() noexcept
		{
			switch (BuildValidation::GetBzrDistribution())
			{
			case BuildValidation::BzrDistribution::GOG:
				return "GOG";
			case BuildValidation::BzrDistribution::Steam:
				return "Steam";
			default:
				return "unknown";
			}
		}

		// wine_get_version is exported by Wine's (and Proton's) ntdll only.
		const char* WineVersion() noexcept
		{
			using WineGetVersionFn = const char*(__cdecl*)();
			const HMODULE ntdll = GetModuleHandleA("ntdll.dll");
			const auto getVersion = ntdll != nullptr
				? reinterpret_cast<WineGetVersionFn>(GetProcAddress(ntdll, "wine_get_version"))
				: nullptr;
			return getVersion != nullptr ? getVersion() : nullptr;
		}

		// Steam sets STEAM_COMPAT_DATA_PATH for a game it starts through
		// Proton. Only its presence is reported: the value holds a user path.
		bool IsProton() noexcept
		{
			return GetEnvironmentVariableA("STEAM_COMPAT_DATA_PATH", nullptr, 0) > 0;
		}

		std::string Header()
		{
			Report::HeaderFacts facts;
			facts.exuVersion = version.c_str();
			facts.buildLabel = EngineAddresses::SelectedBuildLabel();
			const BzrBuildProfile::BuildProfile* profile = BuildValidation::SelectedProfile();
			facts.profileId = profile != nullptr ? profile->profileId : nullptr;
			facts.supported = RuntimeGate::IsSupported();
			facts.store = StoreName();
			facts.wineVersion = WineVersion();
			facts.proton = IsProton();
			return Report::FormatHeader(facts);
		}

		bool WriteReportFile(const std::string& bytes, bool truncate)
		{
			const std::string path = Logging::GetLogFilePath(Report::kFileName);
			FILE* file = nullptr;
			if (fopen_s(&file, path.c_str(), truncate ? "wb" : "ab") != 0 || file == nullptr)
			{
				return false;
			}
			const bool wrote = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
			const bool closed = std::fclose(file) == 0;
			return wrote && closed;
		}

		// No Lua calls in here: std::string locals must not be skipped by a
		// Lua error's longjmp. Returns nullptr on success, else a static
		// message for Lua.
		const char* Write(const char* text, std::size_t length, bool newReport)
		{
			std::lock_guard<std::mutex> lock(g_mutex);

			if (length > Report::kMaxChunkBytes)
			{
				return "text is longer than the 16 KiB a call may write";
			}

			const std::string chunk = Report::SanitizeChunk(text, length);
			const std::string header = newReport ? Header() : std::string();
			const Report::Verdict verdict =
				Report::Decide(g_state, newReport, length, header.size() + chunk.size());
			switch (verdict)
			{
			case Report::Verdict::RejectNoReport:
				return "no report started; call with newReport = true first";
			case Report::Verdict::RejectTooLong:
				return "text is longer than the 16 KiB a call may write";
			case Report::Verdict::RejectCapReached:
				return "report size cap reached";
			default:
				break;
			}

			const std::string bytes = header +
				(verdict == Report::Verdict::Write ? chunk : std::string(Report::kCapMarker));
			if (!WriteReportFile(bytes, newReport))
			{
				if (newReport)
				{
					g_state = Report::State{};
				}
				if (!g_loggedWriteFailure)
				{
					g_loggedWriteFailure = true;
					Logging::LogMessage("exu: WriteDiagnosticReport could not write logs\\%s", Report::kFileName);
				}
				return "could not write logs\\exu_selftest.txt";
			}

			Report::Commit(g_state, verdict, newReport, bytes.size());
			return verdict == Report::Verdict::Write ? nullptr : "report size cap reached";
		}
	}

	int WriteDiagnosticReport(lua_State* L)
	{
		std::size_t length = 0;
		const char* text = luaL_checklstring(L, 1, &length);
		if (!lua_isnoneornil(L, 2))
		{
			luaL_checktype(L, 2, LUA_TBOOLEAN);
		}
		const bool newReport = lua_toboolean(L, 2) != 0;

		const char* error = Write(text, length, newReport);
		lua_pushboolean(L, error == nullptr);
		if (error == nullptr)
		{
			return 1;
		}
		lua_pushstring(L, error);
		return 2;
	}
}
