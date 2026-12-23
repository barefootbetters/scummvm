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

#include "gui/guide_drawing.h"
#include "gui/guide_map_view.h"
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

	/** What a game has to say by itself, since asking could miss it. */
	enum GameEvent {
		/** The player began a new game */
		kNewGame,
		/** The player went on with a saved game */
		kLoadedGame,
		/** The player reached the ending */
		kFinishedGame
	};

	/** For an engine to call. Does nothing in a game without a guide. */
	static void notifyGame(GameEvent event);
};

/** Draws the panel, and keeps track of what it shows. */
class GuidedPanel {
public:
	struct Entry {
		enum Mark {
			kNoMark,
			kUnticked,
			kTicked,
			kNoMedal,
			kMedal
		};

		/** What OK does on it */
		enum Action {
			kNoAction,
			kAskForStep,
			kToggleFacts,
			kToggleSpeedPlay
		};

		/** A sign beside its text */
		Mark mark;
		Action action;
		/** What the action is for, such as a tip's number */
		uint target;
		Common::U32String heading;
		/** Paragraphs */
		Common::Array<Common::U32String> texts;
		/** What there is to ask for, drawn as a button. Empty for nothing */
		Common::U32String prompt;

		Entry() : mark(kNoMark), action(kNoAction), target(0) {}
	};

	struct Section {
		Common::U32String title;
		Common::Array<Entry> entries;
		/** Whether the arrows go from entry to entry */
		bool selectable;
		/** Whether this is the map, which setMap() gives, and has no entries */
		bool map;

		Section() : selectable(false), map(false) {}
	};

	explicit GuidedPanel(const GuideTheme &theme);

	/** The sections, each with a tab. The chosen tab stays if it can. */
	void setSections(const Common::Array<Section> &sections);

	void setMap(const Common::Point &size, const Common::Array<GuideMapView::Area> &areas);

	/** Go back to the top of the section. */
	void resetPosition();

	/** The entry the arrows are on, or nullptr if they can't be on one. */
	const Entry *getSelectedEntry() const;

	/** Bring all of the selected entry into view, or as much as fits. */
	void showSelected() { _showSelected = true; _dirty = true; }

	/** A picture for the top of the panel. */
	void setHeader(const Graphics::Surface &picture) { _header.copyFrom(picture); _dirty = true; }

	/** Whether the arrows are the panel's, which it shows as a focus. */
	void setBrowsing(bool browsing);

	/** The line at the bottom. */
	void setFooter(const Common::U32String &text);

	/** The time on Speed Play's stopwatch. Empty for no stopwatch. */
	void setStopwatch(const Common::U32String &time);

	/** Pop up a bubble, in place of the one there is. */
	void showBubble(const Common::U32String &heading, const Common::U32String &text);
	void hideBubble();

	/** Go to the next section, or back. False at the end. */
	bool changeSection(int direction);

	/** Scroll the section, or go to its next entry. False at the end. */
	bool move(int direction);

	/** Draw the panel if it changed or the screen did, and hand it over. */
	void update();

	/**
	 * Draw the next moment of whatever moves: a bubble that pops up, and the
	 * map's locks coming off, if it is in view.
	 *
	 * @return Whether the locks have just gone
	 */
	bool animate();

	/** Take the locks off from the start, the next time they are in view. */
	void stopAnimation() { _map.stop(); }

	/** Draw the panel again, for a new backend. */
	void invalidate() { _dirty = true; }

	/** A line of text on a dark plate, for a note over the game. */
	static void showNote(const GuideTheme &theme, const Common::U32String &text, uint32 milliseconds);

private:
	struct Line {
		Common::U32String text;
		enum Kind {
			kText,
			kHeading,
			kPrompt
		} kind;
		uint entry;
		Entry::Mark mark;
		bool indented;
		/** The space above it, in design pixels */
		int gap;
	};

	void draw(int width, int height);
	void drawMap(Common::Rect area, float scale);
	void drawSection(const Common::Rect &area, float scale);
	bool isMap() const { return _section < _sections.size() && _sections[_section].map; }
	void wrapSection(int width);
	bool scroll(int direction);

	/** The height of some lines, without the gap above the first. */
	int getLinesHeight(uint first, uint end) const;

	/** The lines of the selected entry, as a first one and an end. */
	void getSelectedLines(uint &first, uint &end) const;

	GuideTheme _theme;
	Common::Array<Section> _sections;
	GuideMapView _map;
	Graphics::ManagedSurface _header;
	Common::U32String _footer;
	Common::U32String _stopwatch;
	Common::Rect _stopwatchRect;
	GuideBubble _bubble;
	uint _section;
	bool _browsing;

	Graphics::ManagedSurface _picture;
	bool _dirty;

	Common::Array<Line> _lines;
	uint _firstLine;
	/** The last line that scrolling may put at the top */
	uint _lastFirstLine;
	/** The line after the last one drawn */
	uint _endLine;
	int _lineHeight;

	uint _selected;
	bool _showSelected;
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
