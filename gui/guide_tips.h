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

#ifndef GUI_GUIDE_TIPS_H
#define GUI_GUIDE_TIPS_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"

#include "gui/guide_sidecar.h"

namespace GUI {

/** What a guide needs to know about the running game. */
class GuideSource {
public:
	virtual ~GuideSource() {}

	/** The room the player is in, by the guide's id. Empty in a menu, say. */
	virtual Common::String getRoom() const = 0;

	/** Read one of the game's flags or variables. False if it isn't known. */
	virtual bool getValue(const Common::String &name, int &value) const = 0;

	/** Where the screen's top left corner is in a room that scrolls. */
	virtual Common::Point getViewOrigin() const { return Common::Point(); }
};

/**
 * Which of a guide's tips show now, and how much of each the player asked for.
 *
 * It asks the game each time rather than being told of changes. That way a
 * loaded save needs nothing special.
 */
class GuideTips {
public:
	/** The sidecar has to outlive this object. */
	explicit GuideTips(const GuideSidecar &sidecar);

	/**
	 * Look at the game again.
	 *
	 * @param source The game, or nullptr if it can't be asked. Every room's
	 *               tips show then, since there is no telling which are right.
	 * @return Whether there is anything new to show.
	 */
	bool update(const GuideSource *source);

	/** The tips to show, as positions in the sidecar's list. */
	const Common::Array<uint> &getVisible() const { return _visible; }

	/** Whether the tips are for one room, which getRoom() gives. */
	bool isRoomKnown() const { return _roomKnown; }
	const Common::String &getRoom() const { return _room; }

	/** How many steps of a tip the player asked for. None at first. */
	uint getShownSteps(uint tip) const { return _shownSteps[tip]; }
	bool hasMoreSteps(uint tip) const { return _shownSteps[tip] < _sidecar.tips[tip].steps.size(); }

	/** Show a tip's next step. False if it has no more. */
	bool showNextStep(uint tip);

private:
	const GuideSidecar &_sidecar;
	bool _roomKnown;
	Common::String _room;
	Common::Array<uint> _visible;
	Common::Array<uint> _shownSteps;
};

/** Whether all of the conditions hold. A flag that isn't known fails. */
bool matchesGuideConditions(const Common::Array<GuideCondition> &conditions, const GuideSource &source);

} // End of namespace GUI

#endif
