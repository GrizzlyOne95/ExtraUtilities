/* Copyright (C) 2026 GrizzlyOne95
 *
 * This file is part of Extra Utilities.
 *
 * Extra Utilities is free software: you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 */

#pragma once

namespace ExtraUtilities::Patch::SunKeep
{
	// The stock game destroys the sun whenever any object or shot is removed
	// and builds a new one from the map file on the next frame, so a script's
	// SetSun* values lasted only until the next removal. The first SetSun*
	// call of a mission turns that off, also when it finds no sun yet. Does nothing when
	// openshim.dll is loaded: OpenShim owns the same fix there
	// ([Fixes] KeepSunOnObjectTeardown).
	void Ensure() noexcept;

	// Mission end, before the DLL can unload: puts the stock code back and
	// leaves the sun slot as stock would (empty; the next frame rebuilds it).
	void Shutdown() noexcept;
}
