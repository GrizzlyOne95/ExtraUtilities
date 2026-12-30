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

#include "OverlayInternal.h"
#include "OverlayFontScript.h"

#include "Util/AsciiString.h"
#include "Util/ModulePath.h"

#include <fstream>
#include <iterator>
#include <sstream>

// Runtime overlay resources: EXU's resource groups and the runtime font (font
// script, then TrueType, then the stock font sheet), and the
// filesystem search that finds their assets.
//
// Ownership (audit P2-8): EXU provides one default overlay font. Its name,
// CRBZoneOverlayFont, and asset names (CRBZoneOverlay.fontdef, BZONE.ttf) are
// kept for compatibility with Campaign Reimagined, which ships them in an
// OverlayFont folder and binds the font by that name. Directories a mission
// registers with exu.AddOverlayFontDirectory are searched first; the legacy
// discovery (EXU's own folder and its ancestors, the game root, the addon,
// mods and packaged_mods folders, and the Steam Workshop content folder)
// remains the fallback. With no assets anywhere the font is built from the
// stock bzfont.dds sheet, so the default font exists on every install.

namespace ExtraUtilities::Lua::Overlay
{
	namespace
	{
		constexpr const char* kOverlayRuntimeResourceGroup = "EXUOverlayRuntime";
		constexpr const char* kOverlayRuntimeFontResourceGroup = "EXUOverlayFontRuntime";
		constexpr const char* kOverlayRuntimeFontName = "CRBZoneOverlayFont";
		constexpr const char* kOverlayRuntimeFontScript = "CRBZoneOverlay.fontdef";
		constexpr const char* kOverlayRuntimeTrueTypeSource = "BZONE.ttf";
		constexpr float kOverlayRuntimeTrueTypeSize = 32.0f;
		constexpr unsigned int kOverlayRuntimeTrueTypeResolution = 96u;
		constexpr unsigned int kOverlayRuntimeFirstCodePoint = 32u;
		constexpr unsigned int kOverlayRuntimeLastCodePoint = 126u;
		constexpr const char* kOverlayRuntimeFontSource = "bzfont.dds";

		// Where the stock font sheet has the characters 32 to 126, in units of
		// 1/256 of its width and 1/128 of its height. Each is 9 units high.
		struct SheetGlyph
		{
			unsigned char u;
			unsigned char v;
			unsigned char width;
		};
		constexpr int kSheetGlyphHeight = 9;
		constexpr SheetGlyph kSheetGlyphs[] = {
			{ 0, 0, 6 }, { 8, 0, 2 }, { 12, 0, 6 }, { 20, 0, 10 }, { 32, 0, 10 }, { 44, 0, 10 }, { 56, 0, 10 }, { 68, 0, 4 },
			{ 74, 0, 6 }, { 82, 0, 6 }, { 90, 0, 10 }, { 102, 0, 10 }, { 114, 0, 4 }, { 120, 0, 10 }, { 132, 0, 2 }, { 136, 0, 10 },
			{ 148, 0, 10 }, { 160, 0, 10 }, { 172, 0, 10 }, { 184, 0, 10 }, { 196, 0, 10 }, { 208, 0, 10 }, { 220, 0, 10 }, { 232, 0, 10 },
			{ 244, 0, 10 }, { 0, 10, 10 }, { 12, 10, 2 }, { 16, 10, 2 }, { 20, 10, 6 }, { 28, 10, 10 }, { 40, 10, 6 }, { 48, 10, 10 },
			{ 60, 10, 10 }, { 72, 10, 10 }, { 84, 10, 10 }, { 96, 10, 10 }, { 108, 10, 10 }, { 120, 10, 10 }, { 132, 10, 10 }, { 144, 10, 10 },
			{ 156, 10, 10 }, { 168, 10, 2 }, { 172, 10, 10 }, { 184, 10, 10 }, { 196, 10, 10 }, { 208, 10, 10 }, { 220, 10, 10 }, { 232, 10, 10 },
			{ 244, 10, 10 }, { 0, 20, 10 }, { 12, 20, 10 }, { 24, 20, 10 }, { 36, 20, 10 }, { 48, 20, 10 }, { 60, 20, 10 }, { 72, 20, 10 },
			{ 84, 20, 10 }, { 96, 20, 10 }, { 108, 20, 10 }, { 120, 20, 6 }, { 128, 20, 10 }, { 140, 20, 6 }, { 148, 20, 10 }, { 160, 20, 10 },
			{ 172, 20, 4 }, { 178, 20, 10 }, { 190, 20, 10 }, { 202, 20, 10 }, { 214, 20, 10 }, { 226, 20, 10 }, { 238, 20, 10 }, { 0, 30, 10 },
			{ 12, 30, 10 }, { 24, 30, 2 }, { 28, 30, 10 }, { 40, 30, 10 }, { 52, 30, 10 }, { 64, 30, 10 }, { 76, 30, 10 }, { 88, 30, 10 },
			{ 100, 30, 10 }, { 112, 30, 10 }, { 124, 30, 10 }, { 136, 30, 10 }, { 148, 30, 10 }, { 160, 30, 10 }, { 172, 30, 10 }, { 184, 30, 10 },
			{ 196, 30, 10 }, { 208, 30, 10 }, { 220, 30, 10 }, { 232, 30, 6 }, { 240, 30, 2 }, { 244, 30, 6 }, { 0, 40, 10 },
		};
		static_assert(std::size(kSheetGlyphs) == kOverlayRuntimeLastCodePoint - kOverlayRuntimeFirstCodePoint + 1);

		constexpr const char* kBattlezoneWorkshopAppId = "301650";

		// Mission-scoped: filled by exu.AddOverlayFontDirectory, cleared when
		// the mission's Lua state closes.
		std::vector<std::filesystem::path> registeredFontDirectories;

		// Session-scoped cache of custom font names not found in any candidate
		// .fontdef, so repeated SetOverlayTextFont calls do not rescan disk.
		// Cleared when a directory is registered or cleared.
		std::unordered_set<std::string> customFontMissCache;

		// Monotonic counter for isolated custom-font staging dirs and Ogre
		// resource groups (EXUOverlayCustomFont_<n>).
		unsigned int nextCustomFontGroupId = 0;

		// First directory of the last resource discovery that has the default
		// font's TrueType source; empty when none does.
		std::filesystem::path overlayRuntimeTrueTypeDirectory;

		std::string GetCurrentModuleDirectory()
		{
			HMODULE module = nullptr;
			if (!GetModuleHandleExA(
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCSTR>(&GetCurrentModuleDirectory),
				&module) || module == nullptr)
			{
				return {};
			}

			return ModulePath::GetModuleDirectory(module);
		}

		bool IsRegularFile(const std::filesystem::path& path)
		{
			std::error_code error;
			return std::filesystem::is_regular_file(path, error);
		}

		bool IsDirectory(const std::filesystem::path& path)
		{
			std::error_code error;
			return std::filesystem::is_directory(path, error);
		}

		void AppendUniquePath(std::vector<std::filesystem::path>& paths, std::unordered_set<std::string>& seen, const std::filesystem::path& path)
		{
			if (path.empty())
			{
				return;
			}

			std::error_code error;
			const std::filesystem::path normalized = path.lexically_normal();
			const std::string key = normalized.string();
			if (key.empty() || !seen.insert(key).second)
			{
				return;
			}

			paths.push_back(normalized);
		}

		bool ContainsOverlayRuntimeFontAsset(const std::filesystem::path& directory)
		{
			if (!IsDirectory(directory))
			{
				return false;
			}

			return IsRegularFile(directory / kOverlayRuntimeFontScript)
				|| IsRegularFile(directory / kOverlayRuntimeTrueTypeSource);
		}

		void AppendOverlayFontCandidatesForBase(
			const std::filesystem::path& base,
			std::vector<std::filesystem::path>& candidates,
			std::unordered_set<std::string>& seen)
		{
			if (base.empty())
			{
				return;
			}

			AppendUniquePath(candidates, seen, base / "OverlayFont");
			AppendUniquePath(candidates, seen, base);
		}

		void AppendNearbyOverlayFontCandidates(
			const std::filesystem::path& start,
			size_t maxAncestorDepth,
			std::vector<std::filesystem::path>& candidates,
			std::unordered_set<std::string>& seen)
		{
			std::filesystem::path current = start;
			for (size_t depth = 0; !current.empty() && depth <= maxAncestorDepth; ++depth)
			{
				AppendOverlayFontCandidatesForBase(current, candidates, seen);

				const std::filesystem::path parent = current.parent_path();
				if (parent.empty() || parent == current)
				{
					break;
				}

				current = parent;
			}
		}

		void AppendOverlayFontCandidatesUnder(
			const std::filesystem::path& root,
			size_t maxDepth,
			std::vector<std::filesystem::path>& candidates,
			std::unordered_set<std::string>& seen)
		{
			if (!IsDirectory(root))
			{
				return;
			}

			std::error_code error;
			for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, error), end;
				it != end;
				it.increment(error))
			{
				if (error)
				{
					error.clear();
					continue;
				}

				if (it.depth() > static_cast<int>(maxDepth))
				{
					it.disable_recursion_pending();
					continue;
				}

				if (!it->is_directory(error))
				{
					error.clear();
					continue;
				}

				AppendUniquePath(candidates, seen, it->path());
			}
		}

		std::filesystem::path GetWorkshopContentDirectory(const std::filesystem::path& gameRootDirectory)
		{
			if (gameRootDirectory.empty())
			{
				return {};
			}

			const std::filesystem::path commonDirectory = gameRootDirectory.parent_path();
			if (commonDirectory.empty())
			{
				return {};
			}

			const std::filesystem::path steamappsDirectory = commonDirectory.parent_path();
			if (steamappsDirectory.empty())
			{
				return {};
			}

			return steamappsDirectory / "workshop" / "content" / kBattlezoneWorkshopAppId;
		}

		// The overlay font's glyph table addresses the bzfont.dds sprite sheet.
		// A mod may ship its own sheet on the same grid (ISDF Chronicles ships
		// the BZ2/BZCC face), and the HUD then draws with it. Ogre textures are
		// global by name, so whichever resource group loads bzfont.dds first
		// decides it for every user. On DX11 the overlay font loads before the
		// HUD, so pointing these groups at the stock sheet put the BZ98 face
		// back on the whole HUD under DX11 only. Prefer the loading mod's sheet.
		std::string ResolveFontTextureDirectory(const std::string& moduleDirectory, const std::string& gameRootDirectory)
		{
			if (!moduleDirectory.empty() && IsRegularFile(std::filesystem::path(moduleDirectory) / "bzfont.dds"))
			{
				return moduleDirectory;
			}
			return gameRootDirectory + "\\BZ_ASSETS\\pc\\textures\\MISC_DDS";
		}

		// Ogre finds the group for an autodetected resource by asking each group
		// in turn, and a mesh then looks for its skeleton only in that group. So
		// a mod's root folder must never become a location of the overlay group:
		// a mod mesh that uses a stock skeleton would be found there, miss its
		// skeleton and fail to load. Copy the mod's sheet into this process's
		// stage directory and expose only that copy. The font script stage clears
		// its own files but leaves this subdirectory alone.
		std::string StageFontTextureDirectory(const std::string& moduleDirectory, const std::string& gameRootDirectory)
		{
			const std::string source = ResolveFontTextureDirectory(moduleDirectory, gameRootDirectory);
			if (source != moduleDirectory)
			{
				return source;
			}

			const std::string stockDirectory = ResolveFontTextureDirectory(std::string(), gameRootDirectory);
			std::error_code error;
			const std::filesystem::path tempDirectory = std::filesystem::temp_directory_path(error);
			if (error)
			{
				Logging::LogMessage("[EXU::Overlay] font sheet not staged (no temp directory); using the stock sheet");
				return stockDirectory;
			}

			const std::filesystem::path stageDirectory = tempDirectory / "EXUOverlayFontRuntime"
				/ std::to_string(GetCurrentProcessId()) / "sheet";
			std::filesystem::create_directories(stageDirectory, error);
			std::error_code copyError;
			std::filesystem::copy_file(
				std::filesystem::path(source) / kOverlayRuntimeFontSource,
				stageDirectory / kOverlayRuntimeFontSource,
				std::filesystem::copy_options::overwrite_existing,
				copyError);
			if (copyError)
			{
				Logging::LogMessage(
					"[EXU::Overlay] font sheet not staged path=%s error=%d; using the stock sheet",
					stageDirectory.string().c_str(),
					copyError.value());
				return stockDirectory;
			}
			return stageDirectory.string();
		}

		std::vector<std::filesystem::path> CollectOverlayFontCandidateDirectories(
			const std::string& moduleDirectory,
			const std::string& gameRootDirectory,
			size_t* outRegisteredCount = nullptr)
		{
			std::vector<std::filesystem::path> fontDirectories;
			std::unordered_set<std::string> seenFontDirectories;

			for (const std::filesystem::path& registered : registeredFontDirectories)
			{
				AppendOverlayFontCandidatesForBase(registered, fontDirectories, seenFontDirectories);
			}
			if (outRegisteredCount != nullptr)
			{
				*outRegisteredCount = fontDirectories.size();
			}

			// Legacy discovery, kept as the fallback so Campaign Reimagined's
			// OverlayFont folder and standalone mod addon/<mod>/ folders resolve
			// without requiring manual registration.
			if (!moduleDirectory.empty())
			{
				AppendNearbyOverlayFontCandidates(std::filesystem::path(moduleDirectory), 5, fontDirectories, seenFontDirectories);
			}
			if (!gameRootDirectory.empty())
			{
				const std::filesystem::path gameRootDirectoryPath(gameRootDirectory);
				AppendOverlayFontCandidatesForBase(gameRootDirectoryPath, fontDirectories, seenFontDirectories);
				AppendOverlayFontCandidatesUnder(gameRootDirectoryPath / "addon", 2, fontDirectories, seenFontDirectories);
				AppendOverlayFontCandidatesUnder(gameRootDirectoryPath / "mods", 2, fontDirectories, seenFontDirectories);
				AppendOverlayFontCandidatesUnder(gameRootDirectoryPath / "packaged_mods", 2, fontDirectories, seenFontDirectories);
				AppendOverlayFontCandidatesUnder(GetWorkshopContentDirectory(gameRootDirectoryPath), 3, fontDirectories, seenFontDirectories);
			}
			return fontDirectories;
		}

		void EnsureOverlayRuntimeResources()
		{
			if (overlayRuntimeResourcesReady || overlayRuntimeResourcesAttempted)
			{
				return;
			}

			overlayRuntimeResourcesAttempted = true;
			EnsureOverlaySupport();

			const std::string moduleDirectory = GetCurrentModuleDirectory();
			if (moduleDirectory.empty())
			{
				Logging::LogMessage("[EXU::Overlay] overlay runtime resources failed to resolve EXU module directory");
				return;
			}

			const std::string gameRootDirectory = ModulePath::GetGameRootDirectory();
			if (gameRootDirectory.empty())
			{
				Logging::LogMessage("[EXU::Overlay] overlay runtime resources failed to resolve game root directory");
				return;
			}

			size_t registeredCandidateCount = 0;
			const std::vector<std::filesystem::path> fontDirectories =
				CollectOverlayFontCandidateDirectories(moduleDirectory, gameRootDirectory, &registeredCandidateCount);
			std::vector<std::string> addedFontDirectories;

			bool addedAnyFontLocation = false;
			bool scriptFromRegisteredDirectory = false;
			overlayRuntimeTrueTypeDirectory.clear();
			for (size_t index = 0; index < fontDirectories.size(); ++index)
			{
				const std::filesystem::path& fontDirectory = fontDirectories[index];
				if (!ContainsOverlayRuntimeFontAsset(fontDirectory))
				{
					continue;
				}

				const std::string fontDirectoryString = fontDirectory.string();
				const std::filesystem::path fontScriptPath = fontDirectory / kOverlayRuntimeFontScript;
				if (IsRegularFile(fontScriptPath) && !scriptFromRegisteredDirectory)
				{
					if (index < registeredCandidateCount)
					{
						// A registered directory's script wins over any discovered one.
						overlayRuntimeFontScriptPath = fontScriptPath.string();
						scriptFromRegisteredDirectory = true;
					}
					else
					{
						const bool currentIsOverlayFont = !overlayRuntimeFontScriptPath.empty()
							&& std::filesystem::path(overlayRuntimeFontScriptPath).parent_path().filename() == "OverlayFont";
						const bool candidateIsOverlayFont = fontDirectory.filename() == "OverlayFont";
						if (overlayRuntimeFontScriptPath.empty() || (candidateIsOverlayFont && !currentIsOverlayFont))
						{
							overlayRuntimeFontScriptPath = fontScriptPath.string();
						}
					}
				}
				if (overlayRuntimeTrueTypeDirectory.empty() && IsRegularFile(fontDirectory / kOverlayRuntimeTrueTypeSource))
				{
					overlayRuntimeTrueTypeDirectory = fontDirectory;
				}
				if (Native::TryAddResourceLocation(fontDirectoryString.c_str(), kOverlayRuntimeResourceGroup))
				{
					addedAnyFontLocation = true;
					addedFontDirectories.push_back(fontDirectoryString);
				}
			}

			if (!addedAnyFontLocation)
			{
				// Not fatal: the default font falls back to the stock font sheet.
				Logging::LogMessage(
					"[EXU::Overlay] overlay runtime resources found no font asset directory module=%s gameRoot=%s; using the stock bzfont.dds fallback",
					moduleDirectory.c_str(),
					gameRootDirectory.c_str());
			}

			const std::string stockTextureDirectory = StageFontTextureDirectory(moduleDirectory, gameRootDirectory);
			if (!Native::TryAddResourceLocation(stockTextureDirectory.c_str(), kOverlayRuntimeResourceGroup))
			{
				return;
			}

			overlayRuntimeResourcesReady = true;
			Logging::LogMessage(
				"[EXU::Overlay] overlay runtime resources ready group=%s moduleDir=%s gameRoot=%s stockTextures=%s fontLocationCount=%zu",
				kOverlayRuntimeResourceGroup,
				moduleDirectory.c_str(),
				gameRootDirectory.c_str(),
				stockTextureDirectory.c_str(),
				addedFontDirectories.size());
			for (const std::string& fontDirectory : addedFontDirectories)
			{
				Logging::LogMessage(
					"[EXU::Overlay] overlay runtime font location group=%s path=%s",
					kOverlayRuntimeResourceGroup,
					fontDirectory.c_str());
			}
		}
	}

	namespace Detail
	{
		const char* GetOverlayRuntimeFontName() noexcept
		{
			return kOverlayRuntimeFontName;
		}

		std::string ReadFontScript(const std::filesystem::path& path);
		void RemoveDeadOverlayFontStages(const std::filesystem::path& stageRoot);

		// Stages a standalone mod's .fontdef and its referenced source asset(s)
		// into an isolated per-script directory and Ogre resource group so
		// initialiseResourceGroup never collides with .material/.mesh files in
		// the mod's addon/<mod>/ folder.
		bool StageAndParseCustomFontScript(
			const std::filesystem::path& scriptPath,
			const std::string& scriptText,
			const std::vector<std::filesystem::path>& assetDirectories)
		{
			if (scriptText.empty())
			{
				return false;
			}

			std::error_code error;
			const std::filesystem::path stageRoot =
				std::filesystem::temp_directory_path(error) / "EXUOverlayFontRuntime";
			if (error)
			{
				return false;
			}
			RemoveDeadOverlayFontStages(stageRoot);

			const unsigned int groupId = ++nextCustomFontGroupId;
			const std::filesystem::path stageDirectory =
				stageRoot / std::to_string(GetCurrentProcessId()) / "custom" / std::to_string(groupId);
			std::filesystem::create_directories(stageDirectory, error);
			if (error)
			{
				return false;
			}

			const std::string scriptFileName = scriptPath.filename().string();
			std::ofstream staged(stageDirectory / scriptFileName, std::ios::binary | std::ios::trunc);
			staged << scriptText;
			staged.close();
			if (!staged)
			{
				return false;
			}

			for (const std::string& sourceName : OverlayFontScript::CollectSources(scriptText))
			{
				const std::filesystem::path sourceFile = std::filesystem::path(sourceName).filename();
				for (const std::filesystem::path& directory : assetDirectories)
				{
					std::error_code copyError;
					if (!directory.empty()
						&& std::filesystem::copy_file(directory / sourceFile, stageDirectory / sourceFile,
							std::filesystem::copy_options::overwrite_existing, copyError))
					{
						break;
					}
				}
			}

			const std::string groupName = "EXUOverlayCustomFont_" + std::to_string(groupId);
			const std::string stageString = stageDirectory.string();
			if (!Native::TryAddResourceLocation(stageString.c_str(), groupName.c_str()))
			{
				return false;
			}
			return Native::TryParseFontScript(scriptFileName.c_str(), groupName.c_str());
		}

		bool RegisterOverlayFontDirectory(const char* directory, unsigned int& outParsedScripts)
		{
			outParsedScripts = 0;
			if (directory == nullptr || directory[0] == '\0')
			{
				return false;
			}

			std::filesystem::path path(directory);
			if (path.is_relative())
			{
				const std::string gameRootDirectory = ModulePath::GetGameRootDirectory();
				if (gameRootDirectory.empty())
				{
					return false;
				}
				path = std::filesystem::path(gameRootDirectory) / path;
			}
			path = path.lexically_normal();

			if (!IsDirectory(path))
			{
				Logging::LogMessage("[EXU::Overlay] AddOverlayFontDirectory rejected path=%s reason=not-a-directory", path.string().c_str());
				return false;
			}

			if (std::find(registeredFontDirectories.begin(), registeredFontDirectories.end(), path) == registeredFontDirectories.end())
			{
				registeredFontDirectories.push_back(path);
			}
			customFontMissCache.clear();

			// The default font has not been built yet this session: rerun
			// discovery on next use so this directory is searched first.
			if (!overlayRuntimeFontReady)
			{
				overlayRuntimeResourcesReady = false;
				overlayRuntimeResourcesAttempted = false;
				overlayRuntimeFontAttempted = false;
				overlayRuntimeFontScriptPath.clear();
			}

			// Stage and parse any other .fontdef in the directory into its own
			// isolated resource group so sibling .material/.mesh files in the
			// mod folder are never exposed to EXUOverlayRuntime.
			EnsureOverlaySupport();
			const std::string pathString = path.string();

			std::error_code error;
			for (std::filesystem::directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, error), end;
				!error && it != end;
				it.increment(error))
			{
				if (!it->is_regular_file(error))
				{
					error.clear();
					continue;
				}

				const std::filesystem::path& file = it->path();
				const std::string extension = AsciiString::ToLowerAscii(file.extension().string());
				const std::string fileName = file.filename().string();
				if (extension != ".fontdef" || _stricmp(fileName.c_str(), kOverlayRuntimeFontScript) == 0)
				{
					continue;
				}

				if (StageAndParseCustomFontScript(file, ReadFontScript(file), { path }))
				{
					++outParsedScripts;
				}
			}

			Logging::LogMessage(
				"[EXU::Overlay] AddOverlayFontDirectory path=%s parsedScripts=%u runtimeFontReady=%d",
				pathString.c_str(),
				outParsedScripts,
				overlayRuntimeFontReady ? 1 : 0);
			return true;
		}

		bool TryLoadCustomOverlayFont(const std::string& fontName)
		{
			if (fontName.empty() || customFontMissCache.find(fontName) != customFontMissCache.end())
			{
				return false;
			}

			EnsureOverlayRuntimeResources();
			const std::string moduleDirectory = GetCurrentModuleDirectory();
			const std::string gameRootDirectory = ModulePath::GetGameRootDirectory();
			const std::vector<std::filesystem::path> candidateDirs =
				CollectOverlayFontCandidateDirectories(moduleDirectory, gameRootDirectory);

			for (const std::filesystem::path& dir : candidateDirs)
			{
				if (!IsDirectory(dir))
				{
					continue;
				}

				std::error_code error;
				for (std::filesystem::directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, error), end;
					!error && it != end;
					it.increment(error))
				{
					if (!it->is_regular_file(error))
					{
						error.clear();
						continue;
					}

					const std::filesystem::path& file = it->path();
					const std::string extension = AsciiString::ToLowerAscii(file.extension().string());
					const std::string fileName = file.filename().string();
					if (extension != ".fontdef" || _stricmp(fileName.c_str(), kOverlayRuntimeFontScript) == 0)
					{
						continue;
					}

					const std::string scriptText = ReadFontScript(file);
					if (!OverlayFontScript::DefinesFont(scriptText, fontName))
					{
						continue;
					}

					if (StageAndParseCustomFontScript(file, scriptText, { dir })
						&& Native::TryHasFontResource(fontName.c_str(), nullptr))
					{
						Logging::LogMessage(
							"[EXU::Overlay] discovered custom overlay font name=%s script=%s",
							fontName.c_str(),
							file.string().c_str());
						return true;
					}
				}
			}

			customFontMissCache.insert(fontName);
			return false;
		}

		void ClearRegisteredOverlayFontDirectories() noexcept
		{
			registeredFontDirectories.clear();
			customFontMissCache.clear();
		}

		bool overlayRuntimeResourcesReady = false;
		bool overlayRuntimeResourcesAttempted = false;
		bool overlayRuntimeFontReady = false;
		bool overlayRuntimeFontAttempted = false;
		std::string overlayRuntimeFontScriptPath;

		// Stage directories are named by process id; delete those whose process
		// has exited. A process that exists but cannot be opened counts as alive.
		void RemoveDeadOverlayFontStages(const std::filesystem::path& stageRoot)
		{
			std::error_code error;
			std::vector<std::filesystem::path> dead;
			for (std::filesystem::directory_iterator it(stageRoot, error), end; !error && it != end; it.increment(error))
			{
				const std::string name = it->path().filename().string();
				if (name.empty() || name.size() > 9 || name.find_first_not_of("0123456789") != std::string::npos)
				{
					continue;
				}
				const DWORD processId = static_cast<DWORD>(std::stoul(name));
				if (processId == GetCurrentProcessId())
				{
					continue;
				}
				const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, processId);
				const bool alive = process
					? WaitForSingleObject(process, 0) == WAIT_TIMEOUT
					: GetLastError() != ERROR_INVALID_PARAMETER;
				if (process)
				{
					CloseHandle(process);
				}
				if (!alive)
				{
					dead.push_back(it->path());
				}
			}
			for (const std::filesystem::path& directory : dead)
			{
				std::error_code removeError;
				std::filesystem::remove_all(directory, removeError);
			}
		}

		// initialiseResourceGroup parses EVERY script in the group's locations.
		// The font script usually sits in an addon root that also holds mission
		// programs/materials Ogre already defined, so parsing the group fails with
		// "Resource ... already exists". Stage the fontdef and the file it names
		// into a private directory so the font group contains nothing else.
		std::string StageOverlayFontScript(
			const std::string& scriptText,
			const std::vector<std::filesystem::path>& assetDirectories)
		{
			std::error_code error;
			const std::filesystem::path stageRoot =
				std::filesystem::temp_directory_path(error) / "EXUOverlayFontRuntime";
			if (error)
			{
				return std::string();
			}
			// One directory per process: clearing a shared one deletes files
			// another running client is about to open.
			RemoveDeadOverlayFontStages(stageRoot);
			const std::filesystem::path stageDirectory =
				stageRoot / std::to_string(GetCurrentProcessId());
			std::filesystem::create_directories(stageDirectory, error);
			if (error)
			{
				return std::string();
			}

			// Drop leftovers from an older font so only the current one is staged.
			for (std::filesystem::directory_iterator it(stageDirectory, error), end; !error && it != end; it.increment(error))
			{
				std::error_code removeError;
				std::filesystem::remove(it->path(), removeError);
			}
			error.clear();

			std::ofstream staged(stageDirectory / kOverlayRuntimeFontScript, std::ios::binary | std::ios::trunc);
			staged << scriptText;
			staged.close();
			if (!staged)
			{
				return std::string();
			}

			// Every "source <file>" line names an asset the font loads.
			std::istringstream script(scriptText);
			std::string line;
			while (std::getline(script, line))
			{
				const size_t begin = line.find_first_not_of(" \t");
				if (begin == std::string::npos || line.compare(begin, 6, "source") != 0
					|| line.size() <= begin + 6 || (line[begin + 6] != ' ' && line[begin + 6] != '\t'))
				{
					continue;
				}
				const size_t nameBegin = line.find_first_not_of(" \t", begin + 6);
				const size_t nameEnd = line.find_last_not_of(" \t\r\n");
				if (nameBegin == std::string::npos || nameEnd < nameBegin)
				{
					continue;
				}
				const std::string sourceName = line.substr(nameBegin, nameEnd - nameBegin + 1);
				const std::filesystem::path sourceFile = std::filesystem::path(sourceName).filename();
				for (const std::filesystem::path& directory : assetDirectories)
				{
					std::error_code copyError;
					if (!directory.empty()
						&& std::filesystem::copy_file(directory / sourceFile, stageDirectory / sourceFile,
							std::filesystem::copy_options::overwrite_existing, copyError))
					{
						break;
					}
				}
			}
			return stageDirectory.string();
		}

		std::string ReadFontScript(const std::filesystem::path& path)
		{
			std::ifstream file(path, std::ios::binary);
			return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}

		std::string TrueTypeFontScript()
		{
			char text[256] = {};
			std::snprintf(text, sizeof(text),
				"%s\n{\n\ttype truetype\n\tsource %s\n\tsize %.0f\n\tresolution %u\n\tcode_points %u-%u\n}\n",
				kOverlayRuntimeFontName,
				kOverlayRuntimeTrueTypeSource,
				kOverlayRuntimeTrueTypeSize,
				kOverlayRuntimeTrueTypeResolution,
				kOverlayRuntimeFirstCodePoint,
				kOverlayRuntimeLastCodePoint);
			return text;
		}

		std::string StockSheetFontScript()
		{
			std::string text = std::string(kOverlayRuntimeFontName) + "\n{\n\ttype image\n\tsource " + kOverlayRuntimeFontSource + "\n";
			unsigned int codePoint = kOverlayRuntimeFirstCodePoint;
			for (const SheetGlyph& glyph : kSheetGlyphs)
			{
				char line[96] = {};
				std::snprintf(line, sizeof(line), "\tglyph u%u %.6f %.6f %.6f %.6f\n", codePoint++,
					glyph.u / 256.0, glyph.v / 128.0, (glyph.u + glyph.width) / 256.0, (glyph.v + kSheetGlyphHeight) / 128.0);
				text += line;
			}
			return text + "}\n";
		}

		// Ogre's own parser builds the font, so no Font is created or filled
		// through SDK classes whose layout differs from the released DLL.
		bool TryOverlayRuntimeFontScript(
			const char* mode,
			const std::string& scriptText,
			const std::vector<std::filesystem::path>& assetDirectories)
		{
			if (scriptText.empty())
			{
				return false;
			}
			if (!Native::TryResetFontResourceGroupIfStale(kOverlayRuntimeFontName, kOverlayRuntimeFontResourceGroup))
			{
				Logging::LogMessage(
					"[EXU::Overlay] overlay runtime font failed to prepare resource group name=%s group=%s",
					kOverlayRuntimeFontName,
					kOverlayRuntimeFontResourceGroup);
				return false;
			}
			const std::string stage = StageOverlayFontScript(scriptText, assetDirectories);
			if (stage.empty()
				|| !Native::TryAddResourceLocation(stage.c_str(), kOverlayRuntimeFontResourceGroup)
				|| !Native::TryParseFontScript(kOverlayRuntimeFontScript, kOverlayRuntimeFontResourceGroup)
				|| !Native::TryHasFontResource(kOverlayRuntimeFontName, kOverlayRuntimeFontResourceGroup))
			{
				return false;
			}

			overlayRuntimeFontReady = true;
			Logging::LogMessage(
				"[EXU::Overlay] overlay runtime font ready name=%s group=%s from=%s mode=%s",
				kOverlayRuntimeFontName,
				kOverlayRuntimeFontResourceGroup,
				assetDirectories.front().string().c_str(),
				mode);
			return true;
		}

		void EnsureOverlayRuntimeFont()
		{
			if (overlayRuntimeFontReady || overlayRuntimeFontAttempted)
			{
				return;
			}

			overlayRuntimeFontAttempted = true;
			EnsureOverlayRuntimeResources();
			if (!overlayRuntimeResourcesReady)
			{
				return;
			}

			const std::string gameRootDirectory = ModulePath::GetGameRootDirectory();
			if (gameRootDirectory.empty())
			{
				Logging::LogMessage("[EXU::Overlay] overlay runtime font failed to resolve game root directory");
				return;
			}

			if (Native::TryHasFontResource(kOverlayRuntimeFontName, kOverlayRuntimeResourceGroup))
			{
				overlayRuntimeFontReady = true;
				Logging::LogMessage(
					"[EXU::Overlay] overlay runtime font ready name=%s group=%s mode=existing",
					kOverlayRuntimeFontName,
					kOverlayRuntimeResourceGroup);
				return;
			}

			const std::filesystem::path sheetDirectory = ResolveFontTextureDirectory(GetCurrentModuleDirectory(), gameRootDirectory);
			if (!overlayRuntimeFontScriptPath.empty())
			{
				const std::filesystem::path scriptPath(overlayRuntimeFontScriptPath);
				if (TryOverlayRuntimeFontScript("script", ReadFontScript(scriptPath), { scriptPath.parent_path(), sheetDirectory }))
				{
					return;
				}
			}
			if (!overlayRuntimeTrueTypeDirectory.empty()
				&& TryOverlayRuntimeFontScript("truetype", TrueTypeFontScript(), { overlayRuntimeTrueTypeDirectory }))
			{
				return;
			}
			if (TryOverlayRuntimeFontScript("stock-sheet", StockSheetFontScript(), { sheetDirectory }))
			{
				return;
			}

			Logging::LogMessage(
				"[EXU::Overlay] overlay runtime font unavailable name=%s group=%s sheet=%s",
				kOverlayRuntimeFontName,
				kOverlayRuntimeFontResourceGroup,
				sheetDirectory.string().c_str());
		}
	}
}
