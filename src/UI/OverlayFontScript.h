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

#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Pure Ogre .fontdef text helpers (no Windows/Ogre/Lua dependencies) so host
// tests can exercise custom-font discovery and source extraction directly.
namespace ExtraUtilities::OverlayFontScript
{
	inline std::string TrimLine(std::string_view line)
	{
		const size_t comment = line.find("//");
		if (comment != std::string_view::npos)
		{
			line = line.substr(0, comment);
		}
		const size_t begin = line.find_first_not_of(" \t\r\n");
		if (begin == std::string_view::npos)
		{
			return {};
		}
		const size_t end = line.find_last_not_of(" \t\r\n");
		return std::string(line.substr(begin, end - begin + 1));
	}

	inline std::string Unquote(std::string_view token)
	{
		if (token.size() >= 2 && token.front() == '"' && token.back() == '"')
		{
			return std::string(token.substr(1, token.size() - 2));
		}
		return std::string(token);
	}

	// Returns true when an Ogre .fontdef script defines a top-level font block
	// with the exact name `fontName`. Accepts both legacy ("MyFont\n{") and
	// explicit ("font MyFont\n{") Ogre .fontdef syntax.
	inline bool DefinesFont(const std::string& scriptText, std::string_view fontName)
	{
		if (scriptText.empty() || fontName.empty())
		{
			return false;
		}

		std::istringstream in(scriptText);
		std::string rawLine;
		int braceDepth = 0;
		while (std::getline(in, rawLine))
		{
			const std::string line = TrimLine(rawLine);
			if (line.empty())
			{
				continue;
			}

			if (braceDepth == 0)
			{
				// Strip a trailing '{' on the same line (e.g. "MyFont {").
				std::string_view header = line;
				const size_t bracePos = header.find('{');
				if (bracePos != std::string_view::npos)
				{
					header = header.substr(0, bracePos);
					const size_t end = header.find_last_not_of(" \t");
					header = (end == std::string_view::npos) ? std::string_view{} : header.substr(0, end + 1);
				}

				if (!header.empty())
				{
					// Optional leading "font " keyword.
					if (header.size() > 5
						&& (header.compare(0, 5, "font ") == 0 || header.compare(0, 5, "font\t") == 0))
					{
						const size_t nameStart = header.find_first_not_of(" \t", 5);
						header = (nameStart == std::string_view::npos) ? std::string_view{} : header.substr(nameStart);
					}

					if (Unquote(header) == fontName)
					{
						return true;
					}
				}
			}

			for (const char ch : line)
			{
				if (ch == '{')
				{
					++braceDepth;
				}
				else if (ch == '}' && braceDepth > 0)
				{
					--braceDepth;
				}
			}
		}

		return false;
	}

	// Collects every "source <filename>" asset referenced by a .fontdef script.
	inline std::vector<std::string> CollectSources(const std::string& scriptText)
	{
		std::vector<std::string> sources;
		std::istringstream in(scriptText);
		std::string rawLine;
		while (std::getline(in, rawLine))
		{
			const std::string line = TrimLine(rawLine);
			if (line.size() <= 7 || line.compare(0, 6, "source") != 0
				|| (line[6] != ' ' && line[6] != '\t'))
			{
				continue;
			}
			const size_t nameBegin = line.find_first_not_of(" \t", 6);
			if (nameBegin == std::string::npos)
			{
				continue;
			}
			const std::string source = Unquote(std::string_view(line).substr(nameBegin));
			if (!source.empty())
			{
				sources.push_back(source);
			}
		}
		return sources;
	}
}
