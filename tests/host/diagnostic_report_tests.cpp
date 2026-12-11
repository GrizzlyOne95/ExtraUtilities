// Copyright (C) 2026 GrizzlyOne95. LGPL-3.0-or-later.
//
// The pure rules behind exu.WriteDiagnosticReport: what reaches the file, when a
// write is refused, and the size cap.
#include "Util/DiagnosticReport.h"
#include "HostTest.h"

#include <cstring>
#include <string>

namespace
{
	using namespace ExtraUtilities::DiagnosticReport;
	using HostTest::Expect;

	std::string Sanitize(const std::string& text)
	{
		return SanitizeChunk(text.data(), text.size());
	}

	void TestSanitize()
	{
		Expect(Sanitize("").empty(), "empty text stays empty");
		Expect(SanitizeChunk(nullptr, 4).empty(), "null text stays empty");
		Expect(Sanitize("PASS a") == "PASS a\n", "final newline added");
		Expect(Sanitize("PASS a\n") == "PASS a\n", "existing final newline kept");
		Expect(Sanitize("a\r\nb\r\n") == "a\nb\n", "carriage returns dropped");
		Expect(Sanitize("tab\there") == "tab\there\n", "tab kept");
		Expect(Sanitize(std::string("a\0b", 3)) == "a?b\n", "embedded NUL replaced");
		Expect(Sanitize("\x1b[31mred\x7f") == "?[31mred?\n", "escape and DEL replaced");
		Expect(Sanitize("\xc3\xa9") == "??\n", "non-ASCII bytes replaced");
		Expect(Sanitize("\r").empty(), "a lone carriage return writes nothing");
	}

	void TestDecide()
	{
		State fresh;
		Expect(Decide(fresh, false, 4, 5) == Verdict::RejectNoReport, "append before a report is refused");
		Expect(Decide(fresh, true, 4, 300) == Verdict::Write, "a new report is written");
		Expect(Decide(fresh, true, kMaxChunkBytes + 1, 10) == Verdict::RejectTooLong, "over-long chunk refused");
		Expect(Decide(fresh, true, kMaxChunkBytes, kMaxChunkBytes + 1) == Verdict::Write, "a chunk at the limit is accepted");

		State started;
		Commit(started, Verdict::Write, true, 300);
		Expect(started.started && !started.capped && started.written == 300, "new report commits header and chunk");
		Expect(Decide(started, false, 10, 11) == Verdict::Write, "append inside the cap");

		State nearCap = started;
		nearCap.written = kMaxReportBytes - kCapMarkerBytes - 11;
		Expect(Decide(nearCap, false, 10, 11) == Verdict::Write, "append that leaves exactly the marker's room");
		Expect(Decide(nearCap, false, 11, 12) == Verdict::WriteCapMarker, "append one byte over writes the marker");

		State capped = nearCap;
		Commit(capped, Verdict::WriteCapMarker, false, kCapMarkerBytes);
		Expect(capped.capped, "marker sets capped");
		Expect(capped.written == kMaxReportBytes - 11, "marker bytes counted");
		Expect(capped.written <= kMaxReportBytes, "never past the cap");
		Expect(Decide(capped, false, 1, 2) == Verdict::RejectCapReached, "appends after the marker are refused");
		Expect(Decide(capped, true, 1, 100) == Verdict::Write, "a new report starts again after the cap");

		State restarted = capped;
		Commit(restarted, Verdict::Write, true, 100);
		Expect(restarted.started && !restarted.capped && restarted.written == 100, "a new report resets the count");

		State unchanged = started;
		Commit(unchanged, Verdict::RejectCapReached, false, 50);
		Expect(unchanged.written == started.written, "a refusal commits nothing");
	}

	// Filling a report with maximum chunks never passes the cap, and ends in
	// exactly one marker.
	void TestFillToCap()
	{
		State state;
		Commit(state, Verdict::Write, true, 200);
		int markers = 0;
		for (int call = 0; call < 100; ++call)
		{
			const Verdict verdict = Decide(state, false, kMaxChunkBytes, kMaxChunkBytes + 1);
			if (verdict == Verdict::Write)
			{
				Commit(state, verdict, false, kMaxChunkBytes + 1);
			}
			else if (verdict == Verdict::WriteCapMarker)
			{
				Commit(state, verdict, false, kCapMarkerBytes);
				++markers;
			}
		}
		Expect(markers == 1, "exactly one cap marker");
		Expect(state.capped && state.written <= kMaxReportBytes, "filled report stays within the cap");
	}

	void TestHeader()
	{
		HeaderFacts facts;
		facts.exuVersion = "1.3.6";
		facts.buildLabel = "2.2.301";
		facts.profileId = "bzr-2.2.301";
		facts.supported = true;
		facts.store = "Steam";
		facts.wineVersion = "9.0\nfake: line";
		facts.proton = true;
		const std::string header = FormatHeader(facts);
		Expect(header.rfind("EXU SELFTEST REPORT\n", 0) == 0, "header title first");
		Expect(header.find("EXU version: 1.3.6\n") != std::string::npos, "version line");
		Expect(header.find("Engine build: 2.2.301\n") != std::string::npos, "build line");
		Expect(header.find("Build profile: bzr-2.2.301\n") != std::string::npos, "profile line");
		Expect(header.find("Native patches: enabled\n") != std::string::npos, "patches line");
		Expect(header.find("Store: Steam\n") != std::string::npos, "store line");
		Expect(header.find("Wine: 9.0?fake: line\n") != std::string::npos, "Wine version kept to one line");
		Expect(header.find("Proton: yes\n") != std::string::npos, "Proton line");

		const std::string empty = FormatHeader(HeaderFacts{});
		Expect(empty.find("EXU version: unknown\n") != std::string::npos, "missing version is unknown");
		Expect(empty.find("Build profile: none qualified\n") != std::string::npos, "no profile");
		Expect(empty.find("Native patches: disabled\n") != std::string::npos, "patches default disabled");
		Expect(empty.find("Store: unknown\n") != std::string::npos, "missing store is unknown");
		Expect(empty.find("Wine: no\n") != std::string::npos, "no Wine on Windows");
		Expect(empty.find("Proton: no\n") != std::string::npos, "no Proton");

		const std::string longValue(200, 'w');
		facts.wineVersion = longValue.c_str();
		const std::string capped = FormatHeader(facts);
		Expect(capped.find("Wine: " + std::string(64, 'w') + "\n") != std::string::npos, "long facts truncated to 64");
		Expect(std::strlen(kFileName) > 0 && std::string(kFileName) == "exu_selftest.txt", "fixed file name");
		Expect(FormatHeader(HeaderFacts{}).size() + kCapMarkerBytes + kMaxChunkBytes < kMaxReportBytes,
			"a new report with a full chunk always fits");
	}
}

int main()
{
	TestSanitize();
	TestDecide();
	TestFillToCap();
	TestHeader();
	return HostTest::Finish("diagnostic report");
}
