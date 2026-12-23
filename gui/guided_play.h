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

#ifndef GUI_GUIDED_PLAY_H
#define GUI_GUIDED_PLAY_H

#include "common/array.h"
#include "common/ustr.h"

#include "graphics/managed_surface.h"

#include "gui/guide_sidecar.h"

namespace GUI {

/**
 * Guided Play: a panel beside the game, for a game that has a guide.
 *
 * A guide is a file named guides/<engine>-<gameid>.json among the app's own
 * files. Without one, or with one that is bad or for another version of the
 * game, nothing here does anything and the game runs as it always did.
 *
 * Nothing about any one game belongs in this code.
 */
class GuidedPlay {
public:
	/** Look for a guide. Call it once the game's files can be found. */
	static void startGame();
	static void endGame();

	/** Do what was asked for. Called whenever the game checks for input. */
	static void poll();

	/** Whether the running game has a guide, and the screen can show it. */
	static bool isOffered();

	/** Whether the view is Guided Play now, rather than Immersive Play. */
	static bool isOpen();

	/** Switch views as soon as no menu is in the way. */
	static void requestToggle();

	/** Give the arrows to the panel as soon as no menu is in the way. */
	static void requestBrowse();
};

/** Draws the panel, and keeps track of what it shows. */
class GuidedPanel {
public:
	struct Entry {
		Common::U32String heading;
		Common::U32String text;
	};

	struct Section {
		Common::U32String title;
		Common::Array<Entry> entries;
	};

	explicit GuidedPanel(const GuideTheme &theme);

	/** The sections, each with a tab. */
	void setSections(const Common::Array<Section> &sections);

	/** A picture for the top of the panel. */
	void setHeader(const Graphics::Surface &picture) { _header.copyFrom(picture); _dirty = true; }

	/** Whether the arrows are the panel's, which it shows as a focus. */
	void setBrowsing(bool browsing);

	/** The line at the bottom. */
	void setFooter(const Common::U32String &text);

	/** Go to the next section, or back. False at the end. */
	bool changeSection(int direction);

	/** Scroll the section. False at the end. */
	bool scroll(int direction);

	/** Draw the panel if it changed or the screen did, and hand it over. */
	void update();

	/** Draw the panel again, for a new backend. */
	void invalidate() { _dirty = true; }

	/** A line of text on a dark plate, for a note over the game. */
	static void showNote(const GuideTheme &theme, const Common::U32String &text, uint32 milliseconds);

private:
	struct Line {
		Common::U32String text;
		bool heading;
		/** Whether an entry starts here, with a gap above it */
		bool gap;
	};

	void draw(int width, int height);
	void wrapSection(int width);

	GuideTheme _theme;
	Common::Array<Section> _sections;
	Graphics::ManagedSurface _header;
	Common::U32String _footer;
	uint _section;
	bool _browsing;

	Graphics::ManagedSurface _picture;
	bool _dirty;

	Common::Array<Line> _lines;
	uint _firstLine;
	/** The last line that scrolling may put at the top */
	uint _lastFirstLine;
};

#ifndef RELEASE_BUILD
/**
 * Step through the design's game sizes in both views, with a test pattern.
 * For checking a TV. Runs before the launcher if "guided_preview" is set.
 */
void runGuidedPreview();
#endif

} // End of namespace GUI

#endif
