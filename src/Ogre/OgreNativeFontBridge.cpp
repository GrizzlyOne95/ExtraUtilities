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

#include "OgreNativeFontBridge.h"
#include "Ogre/OgreProc.h"
#include "Ogre/OgreRuntimeReference.h"

#include "Util/Logging.h"
#include "Util/SehGuard.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>

#ifndef register
#define EXU_OGRE_RESTORE_REGISTER
#define register
#endif

#ifndef _STLP_MSVC
#define _STLP_MSVC 1
#endif

#include <Windows.h>

#include <OgreException.h>
#include <OgreFont.h>
#include <OgreFontManager.h>
#include <OgreOverlayElement.h>
#include <OgreResourceGroupManager.h>
#include <OgreTextAreaOverlayElement.h>

#ifdef EXU_OGRE_RESTORE_REGISTER
#undef register
#undef EXU_OGRE_RESTORE_REGISTER
#endif

#include <exception>

namespace
{
	const char* const kAutodetectResourceGroupName = "Autodetect";

	// exu.log, the same as every other EXU fault line.
	constexpr auto& LogNativeOverlayMessage = ExtraUtilities::Logging::LogMessage;

	constexpr const char* kOverlayResourceLocationType = "FileSystem";

	using ExtraUtilities::OgreDll::OgreModule;
	using ExtraUtilities::OgreDll::ResolveOgreProc;

	using InitialiseResourceGroupFn = void(__thiscall*)(Ogre::ResourceGroupManager*, const Ogre::String&);
	using ClearResourceGroupFn = void(__thiscall*)(Ogre::ResourceGroupManager*, const Ogre::String&);
	using ResourceLocationExistsFn = bool(__thiscall*)(Ogre::ResourceGroupManager*, const Ogre::String&, const Ogre::String&);
	using UtfStringCtorFromCharFn = void* (__thiscall*)(void*, const char*);
	using UtfStringDtorFn = void(__thiscall*)(void*);
	using ColourValueCtorFn = void* (__thiscall*)(void*, float, float, float, float);
	using TextAreaSetCaptionFn = void(__thiscall*)(void*, const Ogre::UTFString&);
	using TextAreaSetCharHeightFn = void(__thiscall*)(void*, float);
	using TextAreaSetColourFn = void(__thiscall*)(void*, const Ogre::ColourValue&);

	Ogre::ResourceGroupManager* GetResourceGroupManager()
	{
		return Ogre::ResourceGroupManager::getSingletonPtr();
	}

	Ogre::FontManager* GetFontManager()
	{
		return Ogre::FontManager::getSingletonPtr();
	}

	// SDK FontPtr/MaterialPtr must not own DLL returns: their release
	// decrements info+4, the released Ogre keeps the count at +14h. That
	// corrupted the control block and freed live fonts/materials, then
	// the next TextAreas (ISDFC status ring) were overwritten.
	using FontReference = ExtraUtilities::OgreDll::RuntimeReference<Ogre::Font>;
	using MaterialReference = ExtraUtilities::OgreDll::RuntimeReference<Ogre::Material>;
	using FontManagerGetByNameFn = void(__thiscall*)(Ogre::FontManager*, FontReference*, const Ogre::String&, const Ogre::String&);

	FontReference GetFontByName(Ogre::FontManager* manager, const Ogre::String& name, const Ogre::String& group)
	{
		static const FontManagerGetByNameFn fn = ResolveOgreProc<FontManagerGetByNameFn>(
			OgreModule::Overlay,
			"?getByName@FontManager@Ogre@@QAE?AV?$SharedPtr@VFont@Ogre@@@2@ABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@0@Z");
		FontReference result{};
		if (fn != nullptr && manager != nullptr)
		{
			fn(manager, &result, name, group);
		}
		return result;
	}

	InitialiseResourceGroupFn ResolveInitialiseResourceGroupProc()
	{
		static const InitialiseResourceGroupFn fn = ResolveOgreProc<InitialiseResourceGroupFn>(
			OgreModule::Main,
			"?initialiseResourceGroup@ResourceGroupManager@Ogre@@QAEXABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
		return fn;
	}

	ClearResourceGroupFn ResolveClearResourceGroupProc()
	{
		static const ClearResourceGroupFn fn = ResolveOgreProc<ClearResourceGroupFn>(
			OgreModule::Main,
			"?clearResourceGroup@ResourceGroupManager@Ogre@@QAEXABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
		return fn;
	}

	ResourceLocationExistsFn ResolveResourceLocationExistsProc()
	{
		static const ResourceLocationExistsFn fn = ResolveOgreProc<ResourceLocationExistsFn>(
			OgreModule::Main,
			"?resourceLocationExists@ResourceGroupManager@Ogre@@QAE_NABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@0@Z");
		return fn;
	}

	UtfStringCtorFromCharFn ResolveUtfStringCtorFromCharProc()
	{
		static const UtfStringCtorFromCharFn fn = ResolveOgreProc<UtfStringCtorFromCharFn>(
			OgreModule::Main,
			"??0UTFString@Ogre@@QAE@PBD@Z");
		return fn;
	}

	UtfStringDtorFn ResolveUtfStringDtorProc()
	{
		static const UtfStringDtorFn fn = ResolveOgreProc<UtfStringDtorFn>(
			OgreModule::Main,
			"??1UTFString@Ogre@@QAE@XZ");
		return fn;
	}

	ColourValueCtorFn ResolveColourValueCtorProc()
	{
		static const ColourValueCtorFn fn = ResolveOgreProc<ColourValueCtorFn>(
			OgreModule::Main,
			"??0ColourValue@Ogre@@QAE@MMMM@Z");
		return fn;
	}

	TextAreaSetCaptionFn ResolveTextAreaSetCaptionProc()
	{
		static const TextAreaSetCaptionFn fn = ResolveOgreProc<TextAreaSetCaptionFn>(
			OgreModule::Overlay,
			"?setCaption@TextAreaOverlayElement@Ogre@@UAEXABVUTFString@2@@Z");
		return fn;
	}

	TextAreaSetCharHeightFn ResolveTextAreaSetCharHeightProc()
	{
		static const TextAreaSetCharHeightFn fn = ResolveOgreProc<TextAreaSetCharHeightFn>(
			OgreModule::Overlay,
			"?setCharHeight@TextAreaOverlayElement@Ogre@@QAEXM@Z");
		return fn;
	}

	TextAreaSetColourFn ResolveTextAreaSetColourProc()
	{
		static const TextAreaSetColourFn fn = ResolveOgreProc<TextAreaSetColourFn>(
			OgreModule::Overlay,
			"?setColour@TextAreaOverlayElement@Ogre@@UAEXABVColourValue@2@@Z");
		return fn;
	}

	bool EnsureResourceGroupExists(Ogre::ResourceGroupManager& manager, const char* groupName)
	{
		if (!manager.resourceGroupExists(groupName))
		{
			manager.createResourceGroup(groupName);
			LogNativeOverlayMessage("[EXU::Overlay] native createResourceGroup group=%s", groupName);
		}

		return true;
	}

	bool ClearResourceGroupCpp(const char* groupName)
	{
		Ogre::ResourceGroupManager* manager = GetResourceGroupManager();
		const ClearResourceGroupFn clearResourceGroup = ResolveClearResourceGroupProc();
		if (manager == nullptr || clearResourceGroup == nullptr || groupName == nullptr || groupName[0] == '\0')
		{
			return false;
		}

		clearResourceGroup(manager, Ogre::String(groupName));
		return true;
	}

	bool TryClearResourceGroupSeh(const char* groupName, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			return ClearResourceGroupCpp(groupName);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	bool ParseFontScriptCpp(const char* scriptName, const char* groupName)
	{
		Ogre::ResourceGroupManager* resourceGroups = GetResourceGroupManager();
		const InitialiseResourceGroupFn initialiseResourceGroup = ResolveInitialiseResourceGroupProc();
		if (resourceGroups == nullptr || initialiseResourceGroup == nullptr || groupName == nullptr || groupName[0] == '\0')
		{
			return false;
		}

		initialiseResourceGroup(resourceGroups, Ogre::String(groupName));
		return true;
	}

	bool TryParseFontScriptSeh(const char* scriptName, const char* groupName, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			return ParseFontScriptCpp(scriptName, groupName);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	bool HasFontResourceCpp(const char* fontName, const char* groupName)
	{
		Ogre::FontManager* manager = GetFontManager();
		if (manager == nullptr || fontName == nullptr)
		{
			return false;
		}

		const Ogre::String lookupGroup = (groupName != nullptr && groupName[0] != '\0')
			? Ogre::String(groupName)
			: Ogre::String(kAutodetectResourceGroupName);
		return !GetFontByName(manager, fontName, lookupGroup).isNull();
	}

	bool TryHasFontResourceSeh(const char* fontName, const char* groupName, bool& outHasFont, unsigned int& outExceptionCode)
	{
		outHasFont = false;
		outExceptionCode = 0;

		__try
		{
			outHasFont = HasFontResourceCpp(fontName, groupName);
			return true;
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	void SetTextAreaFontNameCpp(void* overlayElement, const char* fontName)
	{
		auto* textArea = static_cast<Ogre::TextAreaOverlayElement*>(overlayElement);
		textArea->setFontName(fontName);
	}

	bool SetTextAreaCaptionDynamic(void* overlayElement, const char* text)
	{
		const UtfStringCtorFromCharFn utfCtor = ResolveUtfStringCtorFromCharProc();
		const UtfStringDtorFn utfDtor = ResolveUtfStringDtorProc();
		const TextAreaSetCaptionFn setCaption = ResolveTextAreaSetCaptionProc();
		if (overlayElement == nullptr || text == nullptr || utfCtor == nullptr || utfDtor == nullptr || setCaption == nullptr)
		{
			return false;
		}

		typename std::aligned_storage<sizeof(Ogre::UTFString), alignof(Ogre::UTFString)>::type utfStorage;
		auto* utfText = reinterpret_cast<Ogre::UTFString*>(&utfStorage);
		utfCtor(utfText, text);
		setCaption(overlayElement, *utfText);
		utfDtor(utfText);
		return true;
	}

	bool SetTextAreaCharHeightDynamic(void* overlayElement, float charHeight)
	{
		const TextAreaSetCharHeightFn setCharHeight = ResolveTextAreaSetCharHeightProc();
		if (overlayElement == nullptr || setCharHeight == nullptr)
		{
			return false;
		}

		setCharHeight(overlayElement, charHeight);
		return true;
	}

	bool SetTextAreaColorDynamic(void* overlayElement, float r, float g, float b, float a)
	{
		const ColourValueCtorFn colourCtor = ResolveColourValueCtorProc();
		const TextAreaSetColourFn setColour = ResolveTextAreaSetColourProc();
		if (overlayElement == nullptr || colourCtor == nullptr || setColour == nullptr)
		{
			return false;
		}

		typename std::aligned_storage<sizeof(Ogre::ColourValue), alignof(Ogre::ColourValue)>::type colourStorage;
		auto* color = reinterpret_cast<Ogre::ColourValue*>(&colourStorage);
		colourCtor(color, r, g, b, a);
		setColour(overlayElement, *color);
		return true;
	}

	bool TrySetTextAreaFontNameSeh(void* overlayElement, const char* fontName, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			SetTextAreaFontNameCpp(overlayElement, fontName);
			return true;
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	bool TrySetTextAreaCaptionSeh(void* overlayElement, const char* text, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			return SetTextAreaCaptionDynamic(overlayElement, text);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	bool TrySetTextAreaCharHeightSeh(void* overlayElement, float charHeight, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			return SetTextAreaCharHeightDynamic(overlayElement, charHeight);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}

	bool TrySetTextAreaColorSeh(void* overlayElement, float r, float g, float b, float a, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;

		__try
		{
			return SetTextAreaColorDynamic(overlayElement, r, g, b, a);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode))
		{
			return false;
		}
	}
	// ---- DX11 text shaders ---------------------------------------------------
	//
	// Ogre builds every font material as a fixed-function pass. D3D11 has no
	// fixed pipeline: drawing one throws in D3D11RenderSystem::_render, and the
	// exception abandons the rest of that frame's overlay queue, so one EXU
	// TextArea hides every overlay drawn after it. OpenShim's DX11 compatibility
	// layer deliberately leaves font materials alone.
	//
	// When the renderer compiles vs_4_0, EXU clones the scripted EXU_HUD/Text
	// material (Workshop exu_hud.material: SM4 programs, alpha blend, no depth)
	// once per font as "EXU_HUD/Text/<font>", points the clone at the font's
	// texture and gives the TextArea that material. The font's own material is
	// only read, never changed: rewriting it in place (Material::copyDetailsTo)
	// corrupted it for the next TextArea. OgreMain.lib names few imports and
	// EXU does not call Ogre virtuals through headers, so everything here is
	// resolved by exported symbol.
	const char* const kDx11TextMaterialName = "EXU_HUD/Text";

	// Last step EnableDx11TextShadersCpp started and where a fault hit, for the
	// SEH log line: the conversion runs on the Lua thread only.
	const char* g_dx11TextStage = "start";
	void* g_dx11TextFaultAddress = nullptr;

	using MaterialManagerSingletonFn = Ogre::MaterialManager* (__cdecl*)();
	using MaterialManagerGetByNameFn = void(__thiscall*)(Ogre::MaterialManager*, MaterialReference*, const Ogre::String&, const Ogre::String&);
	using MaterialCloneFn = void(__thiscall*)(const Ogre::Material*, MaterialReference*, const Ogre::String&, bool, const Ogre::String&);
	using MaterialNumTechniquesFn = unsigned short(__thiscall*)(const Ogre::Material*);
	using MaterialGetTechniqueFn = Ogre::Technique* (__thiscall*)(Ogre::Material*, unsigned short);
	using TechniqueGetPassFn = Ogre::Pass* (__thiscall*)(Ogre::Technique*, unsigned short);
	using PassIsProgrammableFn = bool(__thiscall*)(const Ogre::Pass*);
	using PassGetTextureUnitFn = Ogre::TextureUnitState* (__thiscall*)(Ogre::Pass*, unsigned short);
	using TextureUnitGetNameFn = const Ogre::String& (__thiscall*)(const Ogre::TextureUnitState*);
	using TextureUnitSetNameFn = void(__thiscall*)(Ogre::TextureUnitState*, const Ogre::String&, int);
	using GpuProgramManagerSingletonFn = Ogre::GpuProgramManager* (__cdecl*)();
	using GpuProgramSyntaxSupportedFn = bool(__thiscall*)(const Ogre::GpuProgramManager*, const Ogre::String&);
	using FontGetMaterialFn = const Ogre::MaterialPtr& (__thiscall*)(Ogre::Font*);
	using ResourceLoadFn = void(__thiscall*)(Ogre::Font*, bool);
	using TextAreaSetMaterialNameFn = void(__thiscall*)(void*, const Ogre::String&);

	struct Dx11TextProcs
	{
		MaterialManagerSingletonFn materialManager = nullptr;
		MaterialManagerGetByNameFn getByName = nullptr;
		MaterialCloneFn clone = nullptr;
		MaterialNumTechniquesFn numTechniques = nullptr;
		MaterialGetTechniqueFn getTechnique = nullptr;
		TechniqueGetPassFn getPass = nullptr;
		PassIsProgrammableFn isProgrammable = nullptr;
		PassGetTextureUnitFn getTextureUnit = nullptr;
		TextureUnitGetNameFn getTextureName = nullptr;
		TextureUnitSetNameFn setTextureName = nullptr;
		GpuProgramManagerSingletonFn gpuProgramManager = nullptr;
		GpuProgramSyntaxSupportedFn syntaxSupported = nullptr;
		FontGetMaterialFn fontGetMaterial = nullptr;
		ResourceLoadFn resourceLoad = nullptr;
		TextAreaSetMaterialNameFn textAreaSetMaterialName = nullptr;

		bool Complete() const
		{
			return materialManager && getByName && clone && numTechniques && getTechnique && getPass
				&& isProgrammable && getTextureUnit && getTextureName && setTextureName
				&& gpuProgramManager && syntaxSupported && fontGetMaterial && resourceLoad && textAreaSetMaterialName;
		}
	};

	const Dx11TextProcs& ResolveDx11TextProcs()
	{
		static const Dx11TextProcs procs = [] {
			Dx11TextProcs p;
			p.materialManager = ResolveOgreProc<MaterialManagerSingletonFn>("?getSingletonPtr@MaterialManager@Ogre@@SAPAV12@XZ");
			p.getByName = ResolveOgreProc<MaterialManagerGetByNameFn>("?getByName@MaterialManager@Ogre@@QAE?AV?$SharedPtr@VMaterial@Ogre@@@2@ABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@0@Z");
			p.clone = ResolveOgreProc<MaterialCloneFn>("?clone@Material@Ogre@@QBE?AV?$SharedPtr@VMaterial@Ogre@@@2@ABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@_N0@Z");
			p.numTechniques = ResolveOgreProc<MaterialNumTechniquesFn>("?getNumTechniques@Material@Ogre@@QBEGXZ");
			p.getTechnique = ResolveOgreProc<MaterialGetTechniqueFn>("?getTechnique@Material@Ogre@@QAEPAVTechnique@2@G@Z");
			p.getPass = ResolveOgreProc<TechniqueGetPassFn>("?getPass@Technique@Ogre@@QAEPAVPass@2@G@Z");
			p.isProgrammable = ResolveOgreProc<PassIsProgrammableFn>("?isProgrammable@Pass@Ogre@@QBE_NXZ");
			p.getTextureUnit = ResolveOgreProc<PassGetTextureUnitFn>("?getTextureUnitState@Pass@Ogre@@QAEPAVTextureUnitState@2@G@Z");
			p.getTextureName = ResolveOgreProc<TextureUnitGetNameFn>("?getTextureName@TextureUnitState@Ogre@@QBEABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@XZ");
			p.setTextureName = ResolveOgreProc<TextureUnitSetNameFn>("?setTextureName@TextureUnitState@Ogre@@QAEXABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@W4TextureType@2@@Z");
			p.gpuProgramManager = ResolveOgreProc<GpuProgramManagerSingletonFn>("?getSingletonPtr@GpuProgramManager@Ogre@@SAPAV12@XZ");
			p.syntaxSupported = ResolveOgreProc<GpuProgramSyntaxSupportedFn>("?isSyntaxSupported@GpuProgramManager@Ogre@@UBE_NABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
			p.fontGetMaterial = ResolveOgreProc<FontGetMaterialFn>(OgreModule::Overlay, "?getMaterial@Font@Ogre@@QAEABV?$SharedPtr@VMaterial@Ogre@@@2@XZ");
			p.resourceLoad = ResolveOgreProc<ResourceLoadFn>("?load@Resource@Ogre@@UAEX_N@Z");
			p.textAreaSetMaterialName = ResolveOgreProc<TextAreaSetMaterialNameFn>(OgreModule::Overlay, "?setMaterialName@TextAreaOverlayElement@Ogre@@UAEXABV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
			return p;
		}();
		return procs;
	}

	Ogre::Pass* FirstPass(const Dx11TextProcs& procs, Ogre::Material* material, unsigned short technique)
	{
		Ogre::Technique* t = procs.getTechnique(material, technique);
		return t == nullptr ? nullptr : procs.getPass(t, 0);
	}

	// Returns a static description of the outcome for the log.
	const char* EnableDx11TextShadersCpp(void* overlayElement, const char* fontName, std::string& outMaterial)
	{
		g_dx11TextStage = "resolve";
		const Dx11TextProcs& procs = ResolveDx11TextProcs();
		if (!procs.Complete())
		{
			return "unresolved-exports";
		}

		g_dx11TextStage = "gpu-program-manager";
		Ogre::GpuProgramManager* gpuPrograms = procs.gpuProgramManager();
		if (gpuPrograms == nullptr || !procs.syntaxSupported(gpuPrograms, Ogre::String("vs_4_0")))
		{
			return "not-needed";
		}

		// Read the font's texture from the font's own material. Not through
		// TextAreaOverlayElement::getMaterial: it overrides Renderable's, so MSVC
		// expects `this` at the Renderable subobject (+0x20 in BZR's build), and
		// an OverlayElement* reads garbage. setMaterialName is OverlayElement's
		// own virtual and takes the plain element pointer.
		g_dx11TextStage = "font-get-material";
		Ogre::FontManager* fonts = GetFontManager();
		if (fonts == nullptr)
		{
			return "no-font-manager";
		}
		const FontReference font = GetFontByName(fonts, fontName, Ogre::String(kAutodetectResourceGroupName));
		if (font.isNull())
		{
			return "no-font";
		}
		// setFontName is lazy in BZR's build: the font, and with it the font
		// material, loads on the TextArea's first getMaterial. Load it as that
		// would (Resource is Font's primary base, and Font does not override load).
		g_dx11TextStage = "font-load";
		procs.resourceLoad(font.get(), false);
		g_dx11TextStage = "font-get-material";
		Ogre::Material* current = procs.fontGetMaterial(font.get()).getPointer();
		if (current == nullptr)
		{
			return "no-material";
		}
		g_dx11TextStage = "font-first-pass";
		Ogre::Pass* pass = FirstPass(procs, current, 0);
		if (pass == nullptr)
		{
			return "no-pass";
		}
		g_dx11TextStage = "font-is-programmable";
		if (procs.isProgrammable(pass))
		{
			return "already-programmable";
		}
		g_dx11TextStage = "font-texture-unit";
		Ogre::TextureUnitState* unit = procs.getTextureUnit(pass, 0);
		if (unit == nullptr)
		{
			return "no-texture-unit";
		}
		g_dx11TextStage = "font-texture-name";
		const Ogre::String texture = procs.getTextureName(unit);

		g_dx11TextStage = "material-manager";
		Ogre::MaterialManager* materials = procs.materialManager();
		if (materials == nullptr)
		{
			return "no-material-manager";
		}
		outMaterial = Ogre::String(kDx11TextMaterialName) + "/" + fontName;
		const Ogre::String autodetect(kAutodetectResourceGroupName);

		MaterialReference textMaterial;
		g_dx11TextStage = "get-clone-by-name";
		procs.getByName(materials, &textMaterial, outMaterial, autodetect);
		if (textMaterial.isNull())
		{
			MaterialReference source;
			g_dx11TextStage = "get-source-by-name";
			procs.getByName(materials, &source, Ogre::String(kDx11TextMaterialName), autodetect);
			if (source.isNull())
			{
				return "missing-EXU_HUD/Text";
			}
			g_dx11TextStage = "clone";
			procs.clone(source.get(), &textMaterial, outMaterial, false, Ogre::String());
			if (textMaterial.isNull())
			{
				return "clone-failed";
			}
			g_dx11TextStage = "clone-set-texture";
			const unsigned short techniques = procs.numTechniques(textMaterial.get());
			for (unsigned short t = 0; t < techniques; ++t)
			{
				Ogre::Pass* clonedPass = FirstPass(procs, textMaterial.get(), t);
				Ogre::TextureUnitState* clonedUnit = clonedPass == nullptr ? nullptr : procs.getTextureUnit(clonedPass, 0);
				if (clonedUnit != nullptr)
				{
					procs.setTextureName(clonedUnit, texture, 2 /* TEX_TYPE_2D */);
				}
			}
		}

		g_dx11TextStage = "textarea-set-material";
		procs.textAreaSetMaterialName(overlayElement, outMaterial);
		return "converted";
	}

	bool EnableDx11TextShadersBody(void* overlayElement, const char* fontName, std::string* outMaterial, const char** outResult)
	{
		*outResult = EnableDx11TextShadersCpp(overlayElement, fontName, *outMaterial);
		return true;
	}

	bool TryEnableDx11TextShadersSeh(void* overlayElement, const char* fontName, std::string* outMaterial, const char** outResult, unsigned int& outExceptionCode)
	{
		outExceptionCode = 0;
		g_dx11TextFaultAddress = nullptr;
		__try
		{
			return EnableDx11TextShadersBody(overlayElement, fontName, outMaterial, outResult);
		}
		__except (ExtraUtilities::Seh::Filter(GetExceptionCode(), outExceptionCode, g_dx11TextFaultAddress, GetExceptionInformation()))
		{
			return false;
		}
	}
}

namespace ExtraUtilities
{
namespace Lua
{
namespace Overlay
{
namespace Native
{
	bool TryParseFontScript(const char* scriptName, const char* groupName) noexcept
	{
		if (scriptName == nullptr || scriptName[0] == '\0' || groupName == nullptr || groupName[0] == '\0')
		{
			LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript rejected script=%s group=%s",
				scriptName != nullptr ? scriptName : "<null>",
				groupName != nullptr ? groupName : "<null>");
			return false;
		}

		try
		{
			unsigned int exceptionCode = 0;
			if (!TryParseFontScriptSeh(scriptName, groupName, exceptionCode))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript seh script=%s group=%s code=0x%08X",
					scriptName,
					groupName,
					exceptionCode);
				return false;
			}

			LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript script=%s group=%s", scriptName, groupName);
			return true;
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript ogre exception script=%s group=%s what=%s",
				scriptName,
				groupName,
				ex.getFullDescription().c_str());
			return false;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript threw script=%s group=%s what=%s",
				scriptName,
				groupName,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native parseFontScript threw script=%s group=%s",
				scriptName,
				groupName);
			return false;
		}
	}

	bool TryHasFontResource(const char* fontName, const char* groupName) noexcept
	{
		if (fontName == nullptr || fontName[0] == '\0')
		{
			LogNativeOverlayMessage("[EXU::Overlay] native hasFont rejected font=%s group=%s",
				fontName != nullptr ? fontName : "<null>",
				groupName != nullptr ? groupName : "<null>");
			return false;
		}

		try
		{
			bool hasFont = false;
			unsigned int exceptionCode = 0;
			if (!TryHasFontResourceSeh(fontName, groupName, hasFont, exceptionCode))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native hasFont seh font=%s group=%s code=0x%08X",
					fontName,
					groupName != nullptr ? groupName : "<autodetect>",
					exceptionCode);
				return false;
			}

			LogNativeOverlayMessage("[EXU::Overlay] native hasFont font=%s group=%s value=%d",
				fontName,
				groupName != nullptr ? groupName : "<autodetect>",
				hasFont ? 1 : 0);
			return hasFont;
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native hasFont ogre exception font=%s group=%s what=%s",
				fontName,
				groupName != nullptr ? groupName : "<autodetect>",
				ex.getFullDescription().c_str());
			return false;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native hasFont threw font=%s group=%s what=%s",
				fontName,
				groupName != nullptr ? groupName : "<autodetect>",
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native hasFont threw font=%s group=%s",
				fontName,
				groupName != nullptr ? groupName : "<autodetect>");
			return false;
		}
	}

	bool TryResetFontResourceGroupIfStale(const char* fontName, const char* groupName) noexcept
	{
		if (fontName == nullptr || fontName[0] == '\0' || groupName == nullptr || groupName[0] == '\0')
		{
			LogNativeOverlayMessage("[EXU::Overlay] native font group reset rejected font=%s group=%s",
				fontName != nullptr ? fontName : "<null>",
				groupName != nullptr ? groupName : "<null>");
			return false;
		}

		try
		{
			Ogre::ResourceGroupManager* resourceGroups = GetResourceGroupManager();
			Ogre::FontManager* fontManager = GetFontManager();
			if (resourceGroups == nullptr || fontManager == nullptr)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native font group reset unavailable font=%s group=%s resourceGroups=%d fontManager=%d",
					fontName,
					groupName,
					resourceGroups != nullptr ? 1 : 0,
					fontManager != nullptr ? 1 : 0);
				return false;
			}

			if (!resourceGroups->resourceGroupExists(groupName))
			{
				// First use: the runtime font group does not exist yet, so
				// there is nothing to reset. A notice, not a fault: tagged
				// [INFO] (the level token OpenShim's log and the CR release
				// stress scan use) so log scanners skip it.
				LogNativeOverlayMessage("[INFO] [EXU::Overlay] native font group reset not needed font=%s group=%s reason=missing",
					fontName,
					groupName);
				return true;
			}

			bool hasFont = false;
			unsigned int exceptionCode = 0;
			if (!TryHasFontResourceSeh(fontName, groupName, hasFont, exceptionCode))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native font group reset probe seh font=%s group=%s code=0x%08X",
					fontName,
					groupName,
					exceptionCode);
				return false;
			}

			if (hasFont)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native font group reset not needed font=%s group=%s reason=current-manager-owns-font",
					fontName,
					groupName);
				return true;
			}

			if (!TryClearResourceGroupSeh(groupName, exceptionCode))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native font group reset seh font=%s group=%s code=0x%08X",
					fontName,
					groupName,
					exceptionCode);
				return false;
			}

			LogNativeOverlayMessage("[EXU::Overlay] native font group reset font=%s group=%s reason=current-manager-missing-font",
				fontName,
				groupName);
			return true;
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native font group reset ogre exception font=%s group=%s what=%s",
				fontName,
				groupName,
				ex.getFullDescription().c_str());
			return false;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native font group reset threw font=%s group=%s what=%s",
				fontName,
				groupName,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native font group reset threw font=%s group=%s",
				fontName,
				groupName);
			return false;
		}
	}

	bool TryAddResourceLocation(const char* location, const char* groupName) noexcept
	{
		if (location == nullptr || location[0] == '\0' || groupName == nullptr || groupName[0] == '\0')
		{
			LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation rejected location=%s group=%s",
				location != nullptr ? location : "<null>",
				groupName != nullptr ? groupName : "<null>");
			return false;
		}

		try
		{
			Ogre::ResourceGroupManager* manager = GetResourceGroupManager();
			if (manager == nullptr)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation unavailable location=%s group=%s manager=null",
					location,
					groupName);
				return false;
			}

			EnsureResourceGroupExists(*manager, groupName);
			const ResourceLocationExistsFn resourceLocationExists = ResolveResourceLocationExistsProc();
			if (resourceLocationExists != nullptr && resourceLocationExists(manager, Ogre::String(location), Ogre::String(groupName)))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation already present location=%s group=%s",
					location,
					groupName);
				return true;
			}
			manager->addResourceLocation(location, kOverlayResourceLocationType, groupName, false, true);
			LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation location=%s group=%s", location, groupName);
			return true;
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation ogre exception location=%s group=%s what=%s",
				location,
				groupName,
				ex.getFullDescription().c_str());
			return false;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation threw location=%s group=%s what=%s",
				location,
				groupName,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native addResourceLocation threw location=%s group=%s",
				location,
				groupName);
			return false;
		}
	}

	bool TrySetTextAreaFontName(void* overlayElement, const char* fontName) noexcept
	{
		if (overlayElement == nullptr || fontName == nullptr || fontName[0] == '\0')
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setFontName rejected element=%p font=%s",
				overlayElement,
				fontName != nullptr ? fontName : "<null>");
			return false;
		}

		try
		{
			unsigned int exceptionCode = 0;
			if (!TrySetTextAreaFontNameSeh(overlayElement, fontName, exceptionCode))
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setFontName seh element=%p font=%s code=0x%08X",
					overlayElement,
					fontName,
					exceptionCode);
				return false;
			}
			if (ExtraUtilities::Logging::IsDebugLoggingEnabled())
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setFontName element=%p font=%s", overlayElement, fontName);
			}
			return true;
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setFontName ogre exception element=%p font=%s what=%s",
				overlayElement,
				fontName,
				ex.getFullDescription().c_str());
			return false;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setFontName threw element=%p font=%s what=%s",
				overlayElement,
				fontName,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setFontName threw element=%p font=%s",
				overlayElement,
				fontName);
			return false;
		}
	}

	bool TrySetTextAreaCaption(void* overlayElement, const char* text) noexcept
	{
		if (overlayElement == nullptr || text == nullptr)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCaption rejected element=%p text=%s",
				overlayElement,
				text != nullptr ? text : "<null>");
			return false;
		}

		try
		{
			unsigned int exceptionCode = 0;
			const bool success = TrySetTextAreaCaptionSeh(overlayElement, text, exceptionCode);
			if (!success)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setCaption failed element=%p text=%s code=0x%08X",
					overlayElement,
					text,
					exceptionCode);
				return false;
			}
			// HUD scripts update captions every frame; keep the success line
			// behind the debug switch.
			if (ExtraUtilities::Logging::IsDebugLoggingEnabled())
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setCaption element=%p text=%s", overlayElement, text);
			}
			return true;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCaption threw element=%p text=%s what=%s",
				overlayElement,
				text,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCaption threw element=%p text=%s",
				overlayElement,
				text);
			return false;
		}
	}

	bool TrySetTextAreaCharHeight(void* overlayElement, float charHeight) noexcept
	{
		if (overlayElement == nullptr)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCharHeight rejected element=%p height=%.3f",
				overlayElement,
				charHeight);
			return false;
		}

		try
		{
			unsigned int exceptionCode = 0;
			const bool success = TrySetTextAreaCharHeightSeh(overlayElement, charHeight, exceptionCode);
			if (!success)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setCharHeight failed element=%p height=%.3f code=0x%08X",
					overlayElement,
					charHeight,
					exceptionCode);
				return false;
			}
			if (ExtraUtilities::Logging::IsDebugLoggingEnabled())
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setCharHeight element=%p height=%.3f", overlayElement, charHeight);
			}
			return true;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCharHeight threw element=%p height=%.3f what=%s",
				overlayElement,
				charHeight,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setCharHeight threw element=%p height=%.3f",
				overlayElement,
				charHeight);
			return false;
		}
	}

	bool TrySetTextAreaColor(void* overlayElement, float r, float g, float b, float a) noexcept
	{
		if (overlayElement == nullptr)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setTextColor rejected element=%p rgba=(%.3f,%.3f,%.3f,%.3f)",
				overlayElement,
				r, g, b, a);
			return false;
		}

		try
		{
			unsigned int exceptionCode = 0;
			const bool success = TrySetTextAreaColorSeh(overlayElement, r, g, b, a, exceptionCode);
			if (!success)
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setTextColor failed element=%p rgba=(%.3f,%.3f,%.3f,%.3f) code=0x%08X",
					overlayElement,
					r, g, b, a,
					exceptionCode);
				return false;
			}
			if (ExtraUtilities::Logging::IsDebugLoggingEnabled())
			{
				LogNativeOverlayMessage("[EXU::Overlay] native setTextColor element=%p rgba=(%.3f,%.3f,%.3f,%.3f)",
					overlayElement,
					r, g, b, a);
			}
			return true;
		}
		catch (const std::exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setTextColor threw element=%p rgba=(%.3f,%.3f,%.3f,%.3f) what=%s",
				overlayElement,
				r, g, b, a,
				ex.what());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] native setTextColor threw element=%p rgba=(%.3f,%.3f,%.3f,%.3f)",
				overlayElement,
				r, g, b, a);
			return false;
		}
	}
	bool TryEnableDx11TextShaders(void* overlayElement, const char* fontName) noexcept
	{
		if (overlayElement == nullptr || fontName == nullptr || fontName[0] == '\0')
		{
			return false;
		}

		std::string material;
		const char* result = "unknown";
		try
		{
			unsigned int exceptionCode = 0;
			if (!TryEnableDx11TextShadersSeh(overlayElement, fontName, &material, &result, exceptionCode))
			{
				HMODULE module = nullptr;
				char moduleName[MAX_PATH] = "?";
				if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
						static_cast<LPCSTR>(g_dx11TextFaultAddress), &module) && module != nullptr)
				{
					GetModuleFileNameA(module, moduleName, MAX_PATH);
				}
				const char* baseName = std::strrchr(moduleName, '\\');
				LogNativeOverlayMessage("[EXU::Overlay] dx11 text shaders seh element=%p code=0x%08X stage=%s address=%p module=%s+0x%X",
					overlayElement, exceptionCode, g_dx11TextStage, g_dx11TextFaultAddress,
					baseName != nullptr ? baseName + 1 : moduleName,
					static_cast<unsigned int>(static_cast<char*>(g_dx11TextFaultAddress) - reinterpret_cast<char*>(module)));
				return false;
			}
		}
		catch (const Ogre::Exception& ex)
		{
			LogNativeOverlayMessage("[EXU::Overlay] dx11 text shaders ogre exception element=%p what=%s",
				overlayElement, ex.getFullDescription().c_str());
			return false;
		}
		catch (...)
		{
			LogNativeOverlayMessage("[EXU::Overlay] dx11 text shaders threw element=%p", overlayElement);
			return false;
		}

		const bool converted = std::strcmp(result, "converted") == 0;
		const bool ok = converted || std::strcmp(result, "not-needed") == 0
			|| std::strcmp(result, "already-programmable") == 0;
		if (converted || !ok)
		{
			LogNativeOverlayMessage("[EXU::Overlay] dx11 text shaders material=%s result=%s",
				material.empty() ? "<none>" : material.c_str(), result);
		}
		return ok;
	}
}
}
}
}
