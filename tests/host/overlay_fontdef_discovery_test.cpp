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

#include "UI/OverlayFontDefDiscovery.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
	using namespace ExtraUtilities::Lua::Overlay::FontDefDiscovery;

	void TestExtractStandardAndPrefixedBlocks()
	{
		const std::string script =
			"// Leading comment\n"
			"/* Block comment with FakeFont\n"
			"{\n"
			"    type truetype\n"
			"    source fake.ttf\n"
			"}\n"
			"*/\n"
			"PSPBZoneOverlayFont\n"
			"{\n"
			"    type image\n"
			"    source psp_font.dds // inline comment\n"
			"    glyph u65 0 0 0.1 0.1\n"
			"}\n"
			"\n"
			"font SecondFont {\n"
			"    type truetype\n"
			"    source \"Second.ttf\"\n"
			"    size 24\n"
			"}\n";

		assert(ExtractFontDefBlock(script, "FakeFont").empty());

		const std::string pspBlock = ExtractFontDefBlock(script, "PSPBZoneOverlayFont");
		assert(!pspBlock.empty());
		assert(pspBlock.find("PSPBZoneOverlayFont") != std::string::npos);
		assert(pspBlock.find("psp_font.dds") != std::string::npos);
		assert(pspBlock.find("SecondFont") == std::string::npos);

		const std::vector<std::string> pspSources = ExtractFontDefSources(pspBlock);
		assert(pspSources.size() == 1);
		assert(pspSources[0] == "psp_font.dds");

		const std::string secondBlock = ExtractFontDefBlock(script, "SecondFont");
		assert(!secondBlock.empty());
		assert(secondBlock.find("SecondFont") != std::string::npos);
		assert(secondBlock.find("PSPBZoneOverlayFont") == std::string::npos);

		const std::vector<std::string> secondSources = ExtractFontDefSources(secondBlock);
		assert(secondSources.size() == 1);
		assert(secondSources[0] == "Second.ttf");

		// Case-sensitive lookup.
		assert(ExtractFontDefBlock(script, "pspbzoneoverlayfont").empty());
	}

	void TestExtractQuotedAndInheritedHeaders()
	{
		const std::string script =
			"font \"Quoted Font\" : BaseFont\n"
			"{\n"
			"    type truetype\n"
			"    source quoted.ttf\n"
			"}\n";

		const std::string block = ExtractFontDefBlock(script, "Quoted Font");
		assert(!block.empty());
		const std::vector<std::string> sources = ExtractFontDefSources(block);
		assert(sources.size() == 1 && sources[0] == "quoted.ttf");
	}

	void TestDirectoryDiscoveryPriority()
	{
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		const std::filesystem::path root =
			std::filesystem::temp_directory_path() / ("exu_fontdef_test_" + std::to_string(stamp));
		const std::filesystem::path dirA = root / "first";
		const std::filesystem::path dirB = root / "second";
		std::filesystem::create_directories(dirA);
		std::filesystem::create_directories(dirB);

		{
			std::ofstream f(dirA / "Other.fontdef");
			f << "OtherFont\n{\n\ttype image\n\tsource other.dds\n}\n";
		}
		{
			std::ofstream f(dirB / "PSPBZoneOverlay.fontdef");
			f << "PSPBZoneOverlayFont\n{\n\ttype image\n\tsource psp.dds\n}\n";
		}

		const DiscoveredFontDef found = FindFontDefInDirectories({ dirA, dirB }, "PSPBZoneOverlayFont");
		assert(found.found);
		assert(found.scriptPath == dirB / "PSPBZoneOverlay.fontdef");
		const std::vector<std::string> sources = ExtractFontDefSources(found.blockText);
		assert(sources.size() == 1 && sources[0] == "psp.dds");

		const DiscoveredFontDef missing = FindFontDefInDirectories({ dirA, dirB }, "DoesNotExist");
		assert(!missing.found);

		// First directory wins when both define the same font name.
		{
			std::ofstream f(dirA / "Override.fontdef");
			f << "PSPBZoneOverlayFont\n{\n\ttype image\n\tsource override.dds\n}\n";
		}
		const DiscoveredFontDef priority = FindFontDefInDirectories({ dirA, dirB }, "PSPBZoneOverlayFont");
		assert(priority.found);
		assert(priority.scriptPath == dirA / "Override.fontdef");

		std::error_code ec;
		std::filesystem::remove_all(root, ec);
	}
}

int main()
{
	TestExtractStandardAndPrefixedBlocks();
	TestExtractQuotedAndInheritedHeaders();
	TestDirectoryDiscoveryPriority();
	std::cout << "overlay_fontdef_discovery_test passed\n";
	return 0;
}
