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

#include "base/plugins.h"
#include "detectivebarbie/detection.h"

static const PlainGameDescriptor detectiveBarbieGames[] = {
	{ "detectivebarbie2", "Detective Barbie 2: The Vacation Mystery" },
	{ nullptr, nullptr }
};

static const ADGameDescription gameDescriptions[] = {
	// The program is at the top of the disc, and the data in DATA and AUDIO
	{
		"detectivebarbie2", "",
		AD_ENTRY2s("d2.exe", "8d4514213f5804e41f9b2ff8bb7c538e", 614400,
		           "lobby.c16", "20f036b50b86a48102fe62bbc5a0f676", 2384100),
		Common::EN_USA,
		Common::kPlatformWindows,
		ADGF_UNSTABLE,
		GUIO1(GUIO_NOMIDI)
	},
	AD_TABLE_END_MARKER
};

static const char *const directoryGlobs[] = { "data", nullptr };

DetectiveBarbieMetaEngineDetection::DetectiveBarbieMetaEngineDetection()
	: AdvancedMetaEngineDetection(gameDescriptions, detectiveBarbieGames) {
	_maxScanDepth = 2;
	_directoryGlobs = directoryGlobs;
}

REGISTER_PLUGIN_STATIC(DETECTIVEBARBIE_DETECTION, PLUGIN_TYPE_ENGINE_DETECTION, DetectiveBarbieMetaEngineDetection);
