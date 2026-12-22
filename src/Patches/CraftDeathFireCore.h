#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace ExtraUtilities::Patch::CraftDeathFire
{
	// The class constructor stores its name as "%.8s.odf".
	constexpr std::size_t kMaxOdfName = 8;

	// "ZVTNK.odf" -> "zvtnk". Empty when the text is not a plausible ODF name.
	inline std::string NormalizeOdf(std::string_view name)
	{
		std::string out;
		for (const char c : name)
		{
			if (c == '.')
				break;
			if (c <= ' ' || c > '~' || out.size() == kMaxOdfName)
				return {};
			out.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c);
		}
		return out;
	}
}
