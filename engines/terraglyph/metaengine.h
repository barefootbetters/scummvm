/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef TERRAGLYPH_METAENGINE_H
#define TERRAGLYPH_METAENGINE_H

#include "engines/advancedDetector.h"

#include "terraglyph/detection.h"

class TerraglyphMetaEngine : public AdvancedMetaEngine<Terraglyph::TerraglyphGameDescription> {
public:
	const char *getName() const override;

	Common::Error createInstance(OSystem *syst, Engine **engine, const Terraglyph::TerraglyphGameDescription *desc) const override;

	/**
	 * Determine whether the engine supports the specified MetaEngine feature.
	 *
	 * Used by e.g. the launcher to determine whether to enable the Load button.
	 */
	bool hasFeature(MetaEngineFeature f) const override;

	/**
	 * WP-113's terraglyph-default; with Hotspot Assist on for a Gen 1 game,
	 * Hotspot Magnet's three keymaps instead (its plan's 6.4).
	 */
	Common::KeymapArray initKeymaps(const char *target) const override;
};

namespace Terraglyph {

/** Hotspot Magnet's keymaps (its plan's 6.4). */
extern const char *const kMagnetOkKeymap;
extern const char *const kMagnetDirKeymap;

/** Hotspot Magnet's custom engine actions: HotspotMagnet::Action, from 1. */
enum MagnetEngineAction {
	kMagnetActionUp = 1,
	kMagnetActionDown,
	kMagnetActionLeft,
	kMagnetActionRight,
	kMagnetActionOk
};

/**
 * Whether @p target runs with Hotspot Assist: its hotspot_assist key true
 * (a value that isn't a bool is off) and its game Gen 1.
 */
bool isHotspotAssistOn(const char *target);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_METAENGINE_H
