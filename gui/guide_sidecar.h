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

#ifndef GUI_GUIDE_SIDECAR_H
#define GUI_GUIDE_SIDECAR_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/ustr.h"

namespace GUI {

/** A test on one of the game's flags or variables. */
struct GuideCondition {
	Common::String flag;
	int equals;
};

struct GuideRoom {
	/** The room's id as the engine gives it */
	Common::String id;
	Common::U32String name;
};

struct GuideTip {
	Common::String id;
	Common::String room;
	Common::Array<GuideCondition> showWhen;
	/** From a nudge to the answer. A file may give only the first */
	Common::Array<Common::U32String> steps;
};

struct GuideMapArea {
	Common::String room;
	/** Corners, in the map's own coordinates */
	Common::Array<Common::Point> shape;
	Common::Array<GuideCondition> unlockedWhen;
};

struct GuideObject {
	Common::String id;
	/** Where a click finds it. Empty for one that a flag finds */
	Common::String room;
	Common::U32String label;
	/** The click area in the room, in the game's coordinates */
	Common::Rect area;
	/** The flags that find it, for one without a click area */
	Common::Array<GuideCondition> foundWhen;
};

struct GuideFact {
	Common::String id;
	Common::String room;
	Common::U32String text;
};

struct GuideBadge {
	enum Rule {
		/** Finish a game from its start without a hint */
		kNoHints,
		/** Find every object */
		kAllFound,
		/** Visit every room */
		kAllRooms,
		/** Finish within the target time, in Speed Play */
		kBeatTime
	};

	Common::String id;
	Rule rule;
	Common::U32String name;
};

/**
 * What the side panel shows for one game, read from a JSON file.
 *
 * The file is checked as a whole. One mistake, and none of it is used.
 */
struct GuideSidecar {
	/** The biggest file that is read */
	static const uint kMaxSize = 512 * 1024;

	/** The game's id in the app's catalog */
	Common::String game;

	// The game version this is for: the engine, its id for the game, and the
	// size and MD5 (of the first 5,000 bytes, as for detection) of a file
	Common::String engine;
	Common::String gameId;
	Common::String file;
	int64 fileSize;
	Common::String fileMD5;

	/** The panel's colors and artwork, by name */
	Common::String theme;

	Common::Array<GuideRoom> rooms;
	Common::Array<GuideTip> tips;
	Common::Point mapSize;
	Common::Array<GuideMapArea> mapAreas;
	/** The size of the screen that click areas are for. Zero for the game's */
	Common::Point screen;
	Common::Array<GuideObject> findIt;
	Common::Array<GuideObject> findItGameWide;
	Common::Array<GuideFact> facts;
	/** Whether the game can be timed, and the time to beat, if there is one */
	bool speedPlay;
	uint32 targetTime;
	Common::Array<GuideBadge> badges;

	GuideSidecar() : fileSize(0), speedPlay(false), targetTime(0) {}

	/** The objects of both lists, those of the rooms first. */
	uint getObjectCount() const { return findIt.size() + findItGameWide.size(); }
	const GuideObject &getObject(uint i) const { return i < findIt.size() ? findIt[i] : findItGameWide[i - findIt.size()]; }

	/** Whether there is nothing in it to show. */
	bool isEmpty() const { return tips.empty() && mapAreas.empty() && getObjectCount() == 0 && facts.empty() && badges.empty() && !speedPlay; }

	/** A room's name, or an empty string if it isn't listed. */
	Common::U32String getRoomName(const Common::String &id) const;

	/**
	 * Read a file's contents.
	 *
	 * @param json  The contents
	 * @param error What is wrong with them, if anything is
	 * @return Whether the contents are good. If not, the sidecar is empty.
	 */
	bool parse(const Common::String &json, Common::String &error);
};

/** The panel's colors, and a picture for its top. */
struct GuideTheme {
	struct Color {
		byte r, g, b;
	};

	Color panel, border, text, heading, tab, tabText, focus, focusText;

	/** A PNG file beside the theme's own, or empty for none */
	Common::String header;

	/** The launcher's colors */
	GuideTheme();

	/**
	 * Read a theme's file. Colors it leaves out keep their defaults.
	 * Text that would be hard to read makes the file bad.
	 *
	 * @return Whether the contents are good. If not, nothing changes.
	 */
	bool parse(const Common::String &json, Common::String &error);
};

/** Whether a name from a file is safe to use as part of a file name. */
bool isPlainGuideName(const Common::String &name);

} // End of namespace GUI

#endif
