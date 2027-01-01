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

#include "Util/AsciiString.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Pure host-testable .fontdef parsing and discovery helpers (no Windows,
// Ogre, or Lua dependencies). Used by OverlayFontAssets.cpp to locate custom
// mod fonts in addon/<mod>/ and other candidate directories without mounting
// a mod's root directory into an EXU Ogre resource group.

namespace ExtraUtilities::Lua::Overlay::FontDefDiscovery
{
	struct DiscoveredFontDef
	{
		bool found = false;
		std::filesystem::path scriptPath;
		std::string blockText;
	};

	namespace Detail
	{
		inline std::string_view TrimAscii(std::string_view text) noexcept
		{
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
			{
				text.remove_prefix(1);
			}
			while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
			{
				text.remove_suffix(1);
			}
			return text;
		}

		// Strips // and /* ... */ comments from a single line, updating block-comment
		// state across lines.
		inline std::string StripCommentsFromLine(std::string_view line, bool& inBlockComment)
		{
			std::string out;
			out.reserve(line.size());
			size_t i = 0;
			while (i < line.size())
			{
				if (inBlockComment)
				{
					const size_t close = line.find("*/", i);
					if (close == std::string_view::npos)
					{
						return out;
					}
					inBlockComment = false;
					i = close + 2;
					continue;
				}

				if (i + 1 < line.size() && line[i] == '/' && line[i + 1] == '/')
				{
					break;
				}
				if (i + 1 < line.size() && line[i] == '/' && line[i + 1] == '*')
				{
					inBlockComment = true;
					i += 2;
					continue;
				}
				out.push_back(line[i]);
				++i;
			}
			return out;
		}

		inline std::string_view UnquoteToken(std::string_view token) noexcept
		{
			if (token.size() >= 2 && token.front() == '"' && token.back() == '"')
			{
				token.remove_prefix(1);
				token.remove_suffix(1);
			}
			return token;
		}

		// Parses a top-level Ogre .fontdef header (the text before '{'):
		//   FontName
		//   font FontName
		//   font "Font Name"
		//   FontName : BaseFont
		inline std::string ParseFontHeaderName(std::string_view header)
		{
			std::string_view trimmed = TrimAscii(header);
			if (trimmed.empty())
			{
				return {};
			}

			// Strip optional inheritance suffix (": BaseFont") outside quotes.
			bool inQuotes = false;
			for (size_t i = 0; i < trimmed.size(); ++i)
			{
				if (trimmed[i] == '"')
				{
					inQuotes = !inQuotes;
				}
				else if (!inQuotes && trimmed[i] == ':')
				{
					trimmed = TrimAscii(trimmed.substr(0, i));
					break;
				}
			}

			if (trimmed.empty())
			{
				return {};
			}

			// Optional leading "font" keyword followed by whitespace.
			if (trimmed.size() > 4
				&& AsciiString::ToLowerAscii(std::string(trimmed.substr(0, 4))) == "font"
				&& std::isspace(static_cast<unsigned char>(trimmed[4])))
			{
				trimmed = TrimAscii(trimmed.substr(4));
			}

			return std::string(UnquoteToken(trimmed));
		}
	}

	// Finds and extracts the single top-level .fontdef block defining `fontName`.
	// Returns an empty string if `fontName` is not defined in `scriptText`.
	inline std::string ExtractFontDefBlock(const std::string& scriptText, std::string_view fontName)
	{
		if (fontName.empty() || scriptText.empty())
		{
			return {};
		}

		std::istringstream input(scriptText);
		std::string rawLine;
		bool inBlockComment = false;
		int braceDepth = 0;

		bool pendingHeaderMatch = false;
		std::string pendingHeaderLine;
		bool capturing = false;
		std::string captured;

		while (std::getline(input, rawLine))
		{
			if (!rawLine.empty() && rawLine.back() == '\r')
			{
				rawLine.pop_back();
			}

			const std::string code = Detail::StripCommentsFromLine(rawLine, inBlockComment);
			const std::string_view trimmed = Detail::TrimAscii(code);

			if (!capturing)
			{
				if (braceDepth == 0)
				{
					if (trimmed.empty())
					{
						continue;
					}

					const size_t openPos = trimmed.find('{');
					if (openPos != std::string_view::npos)
					{
						const std::string_view beforeBrace = Detail::TrimAscii(trimmed.substr(0, openPos));
						bool matched = false;
						if (!beforeBrace.empty())
						{
							matched = (Detail::ParseFontHeaderName(beforeBrace) == fontName);
							pendingHeaderMatch = false;
							pendingHeaderLine.clear();
						}
						else if (pendingHeaderMatch)
						{
							matched = true;
							captured = pendingHeaderLine;
							captured.push_back('\n');
							pendingHeaderMatch = false;
							pendingHeaderLine.clear();
						}

						if (matched)
						{
							capturing = true;
							captured.append(rawLine);
							captured.push_back('\n');
						}

						for (size_t i = openPos; i < trimmed.size(); ++i)
						{
							if (trimmed[i] == '{')
							{
								++braceDepth;
							}
							else if (trimmed[i] == '}')
							{
								--braceDepth;
								if (capturing && braceDepth == 0)
								{
									return captured;
								}
							}
						}
						if (braceDepth < 0)
						{
							braceDepth = 0;
						}
					}
					else
					{
						// Header line before '{' on a subsequent line.
						const std::string parsedName = Detail::ParseFontHeaderName(trimmed);
						pendingHeaderMatch = (!parsedName.empty() && parsedName == fontName);
						if (pendingHeaderMatch)
						{
							pendingHeaderLine = rawLine;
						}
						else
						{
							pendingHeaderLine.clear();
						}
					}
				}
				else
				{
					for (char ch : trimmed)
					{
						if (ch == '{')
						{
							++braceDepth;
						}
						else if (ch == '}')
						{
							--braceDepth;
							if (braceDepth <= 0)
							{
								braceDepth = 0;
								pendingHeaderMatch = false;
								pendingHeaderLine.clear();
							}
						}
					}
				}
			}
			else
			{
				captured.append(rawLine);
				captured.push_back('\n');

				for (char ch : trimmed)
				{
					if (ch == '{')
					{
						++braceDepth;
					}
					else if (ch == '}')
					{
						--braceDepth;
						if (braceDepth <= 0)
						{
							return captured;
						}
					}
				}
			}
		}

		return {};
	}

	// Extracts every `source <asset>` filename referenced by a .fontdef block.
	inline std::vector<std::string> ExtractFontDefSources(const std::string& scriptText)
	{
		std::vector<std::string> sources;
		std::istringstream input(scriptText);
		std::string rawLine;
		bool inBlockComment = false;

		while (std::getline(input, rawLine))
		{
			const std::string code = Detail::StripCommentsFromLine(rawLine, inBlockComment);
			const std::string_view trimmed = Detail::TrimAscii(code);
			if (trimmed.size() <= 6)
			{
				continue;
			}
			if (AsciiString::ToLowerAscii(std::string(trimmed.substr(0, 6))) != "source"
				|| !std::isspace(static_cast<unsigned char>(trimmed[6])))
			{
				continue;
			}

			const std::string_view value = Detail::UnquoteToken(Detail::TrimAscii(trimmed.substr(6)));
			if (!value.empty())
			{
				sources.emplace_back(value);
			}
		}
		return sources;
	}

	// Scans candidate directories in priority order for any *.fontdef file that
	// defines `fontName`, returning the first match and its extracted block.
	inline DiscoveredFontDef FindFontDefInDirectories(
		const std::vector<std::filesystem::path>& directories,
		std::string_view fontName)
	{
		DiscoveredFontDef result;
		if (fontName.empty())
		{
			return result;
		}

		for (const std::filesystem::path& directory : directories)
		{
			std::error_code error;
			if (directory.empty() || !std::filesystem::is_directory(directory, error))
			{
				continue;
			}

			std::vector<std::filesystem::path> fontdefFiles;
			for (std::filesystem::directory_iterator it(directory, std::filesystem::directory_options::skip_permission_denied, error), end;
				!error && it != end;
				it.increment(error))
			{
				std::error_code fileError;
				if (!it->is_regular_file(fileError))
				{
					continue;
				}
				const std::filesystem::path& filePath = it->path();
				if (AsciiString::ToLowerAscii(filePath.extension().string()) == ".fontdef")
				{
					fontdefFiles.push_back(filePath);
				}
			}

			std::sort(fontdefFiles.begin(), fontdefFiles.end());

			for (const std::filesystem::path& filePath : fontdefFiles)
			{
				std::ifstream file(filePath, std::ios::binary);
				if (!file)
				{
					continue;
				}
				const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
				std::string block = ExtractFontDefBlock(text, fontName);
				if (!block.empty())
				{
					result.found = true;
					result.scriptPath = filePath;
					result.blockText = std::move(block);
					return result;
				}
			}
		}

		return result;
	}
}
