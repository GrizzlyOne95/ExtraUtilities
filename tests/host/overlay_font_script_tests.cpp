#include "UI/OverlayFontScript.h"

#include "test_check.h"

#include <cstdio>

using namespace ExtraUtilities::OverlayFontScript;

int main()
{
	const std::string imageFont =
		"// Custom PSP HUD bitmap font\n"
		"PSPBZoneOverlayFont\n"
		"{\n"
		"\ttype image\n"
		"\tsource psph_font.png\n"
		"\tglyph u65 0.0 0.0 0.1 0.1\n"
		"}\n";

	CHECK(DefinesFont(imageFont, "PSPBZoneOverlayFont"));
	CHECK(!DefinesFont(imageFont, "CRBZoneOverlayFont"));
	CHECK(!DefinesFont(imageFont, "type"));
	CHECK(!DefinesFont(imageFont, "source"));

	const std::string explicitFont =
		"font \"My Custom Font\" {\n"
		"    type truetype\n"
		"    source \"MyFont.ttf\" // inline comment\n"
		"}\n";

	CHECK(DefinesFont(explicitFont, "My Custom Font"));
	CHECK(!DefinesFont(explicitFont, "type truetype"));

	const auto imageSources = CollectSources(imageFont);
	CHECK(imageSources.size() == 1 && imageSources[0] == "psph_font.png");

	const auto explicitSources = CollectSources(explicitFont);
	CHECK(explicitSources.size() == 1 && explicitSources[0] == "MyFont.ttf");

	const std::string multiFont =
		"FirstFont\n{\n\ttype image\n\tsource first.png\n}\n"
		"SecondFont\n{\n\ttype image\n\tsource second.png\n}\n";
	CHECK(DefinesFont(multiFont, "FirstFont"));
	CHECK(DefinesFont(multiFont, "SecondFont"));
	const auto multiSources = CollectSources(multiFont);
	CHECK(multiSources.size() == 2 && multiSources[0] == "first.png" && multiSources[1] == "second.png");

	if (OpenShimTest::FailureCount() != 0)
	{
		std::fprintf(stderr, "overlay_font_script_tests: %d check(s) failed\n", OpenShimTest::FailureCount());
		return 1;
	}
	std::printf("overlay_font_script_tests: all checks passed\n");
	return 0;
}
