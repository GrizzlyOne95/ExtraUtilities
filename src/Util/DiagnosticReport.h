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

// The rules behind exu.WriteDiagnosticReport (DiagnosticReportApi.cpp): one
// fixed file, logs\exu_selftest.txt, that OpenShim's troubleshooting bundle
// picks up with every other logs\*.txt. A report is started with
// newReport = true (the file is truncated and a header of facts only native
// code knows is written first) and then grows by whole lines up to a fixed
// cap, so a looping script can never fill the disk.
//
// Standard headers only: tests/host builds this with g++ and MSVC.

#include <cstddef>
#include <string>

namespace ExtraUtilities::DiagnosticReport
{
	// The only file the API writes. Callers cannot choose a name or path.
	inline constexpr const char* kFileName = "exu_selftest.txt";

	// One call may add at most this many bytes of caller text.
	inline constexpr std::size_t kMaxChunkBytes = 16u * 1024u;

	// A whole report, header included, never grows past this.
	inline constexpr std::size_t kMaxReportBytes = 256u * 1024u;

	// Written once, as the report's last line, when a write would pass the cap.
	inline constexpr const char kCapMarker[] = "TRUNCATED report size cap reached\n";
	inline constexpr std::size_t kCapMarkerBytes = sizeof(kCapMarker) - 1u;

	enum class Verdict
	{
		Write,            // write the chunk (after the header when starting)
		WriteCapMarker,   // the chunk does not fit: write only kCapMarker
		RejectNoReport,   // appending before any report was started
		RejectTooLong,    // the chunk is over kMaxChunkBytes
		RejectCapReached, // the cap marker is already written
	};

	struct State
	{
		bool started = false;
		bool capped = false;
		std::size_t written = 0;
	};

	// The caller's text as it goes to the file: printable ASCII, tab and
	// newline kept, carriage returns dropped (the file is written in binary
	// mode, one "\n" per line), anything else replaced by '?', and a final
	// newline added when the text does not end with one. Empty text stays
	// empty.
	inline std::string SanitizeChunk(const char* data, std::size_t length)
	{
		std::string out;
		if (data == nullptr || length == 0)
		{
			return out;
		}
		out.reserve(length + 1u);
		for (std::size_t index = 0; index < length; ++index)
		{
			const unsigned char c = static_cast<unsigned char>(data[index]);
			if (c == '\r')
			{
				continue;
			}
			if (c == '\n' || c == '\t' || (c >= 0x20u && c <= 0x7Eu))
			{
				out.push_back(static_cast<char>(c));
			}
			else
			{
				out.push_back('?');
			}
		}
		if (!out.empty() && out.back() != '\n')
		{
			out.push_back('\n');
		}
		return out;
	}

	// What to do with a call whose raw (unsanitized) text is rawLength bytes
	// and whose file bytes, header included, would be bytes long. A new report
	// resets the state first, so it can always start again after the cap.
	inline Verdict Decide(const State& state, bool newReport, std::size_t rawLength, std::size_t bytes) noexcept
	{
		if (rawLength > kMaxChunkBytes)
		{
			return Verdict::RejectTooLong;
		}
		if (newReport)
		{
			return bytes + kCapMarkerBytes <= kMaxReportBytes ? Verdict::Write : Verdict::WriteCapMarker;
		}
		if (!state.started)
		{
			return Verdict::RejectNoReport;
		}
		if (state.capped)
		{
			return Verdict::RejectCapReached;
		}
		// Room for the marker is always kept, so it can still be written.
		if (state.written + bytes + kCapMarkerBytes <= kMaxReportBytes)
		{
			return Verdict::Write;
		}
		return Verdict::WriteCapMarker;
	}

	// The state after the write a verdict asked for succeeded; writtenBytes is
	// everything that went to the file (header, chunk or marker). The caller
	// leaves the state alone when a write fails, except that a failed new
	// report leaves no report started (see DiagnosticReportApi.cpp).
	inline void Commit(State& state, Verdict verdict, bool newReport, std::size_t writtenBytes) noexcept
	{
		if (verdict != Verdict::Write && verdict != Verdict::WriteCapMarker)
		{
			return;
		}
		if (newReport)
		{
			state = State{};
			state.started = true;
		}
		state.written += writtenBytes;
		if (verdict == Verdict::WriteCapMarker)
		{
			state.capped = true;
		}
	}

	// Facts for the header. Null strings print as "unknown".
	struct HeaderFacts
	{
		const char* exuVersion = nullptr;
		const char* buildLabel = nullptr;  // exu.json build label picked by PE stamp
		const char* profileId = nullptr;   // build profile id, or null when none qualified
		bool supported = false;            // runtime gate: native patches enabled
		const char* store = nullptr;       // "GOG", "Steam" or "unknown"
		const char* wineVersion = nullptr; // ntdll wine_get_version(), or null on Windows
		bool proton = false;               // STEAM_COMPAT_DATA_PATH is set
	};

	namespace Detail
	{
		inline void AppendField(std::string& out, const char* label, const char* value)
		{
			out += label;
			out += ": ";
			const char* text = (value != nullptr && value[0] != '\0') ? value : "unknown";
			// Facts can come from outside EXU (wine_get_version); keep them to
			// one printable line of bounded length.
			std::size_t count = 0;
			for (const char* p = text; *p != '\0' && count < 64u; ++p, ++count)
			{
				const unsigned char c = static_cast<unsigned char>(*p);
				out.push_back((c >= 0x20u && c <= 0x7Eu) ? static_cast<char>(c) : '?');
			}
			out.push_back('\n');
		}
	}

	// The header block a new report starts with. The Lua side adds what only
	// Lua can see (render profile, mission) in its own lines after it.
	inline std::string FormatHeader(const HeaderFacts& facts)
	{
		std::string out = "EXU SELFTEST REPORT\n";
		Detail::AppendField(out, "EXU version", facts.exuVersion);
		Detail::AppendField(out, "Engine build", facts.buildLabel);
		Detail::AppendField(out, "Build profile", facts.profileId != nullptr ? facts.profileId : "none qualified");
		Detail::AppendField(out, "Native patches", facts.supported ? "enabled" : "disabled");
		Detail::AppendField(out, "Store", facts.store);
		Detail::AppendField(out, "Wine", facts.wineVersion != nullptr ? facts.wineVersion : "no");
		Detail::AppendField(out, "Proton", facts.proton ? "yes" : "no");
		return out;
	}
}
