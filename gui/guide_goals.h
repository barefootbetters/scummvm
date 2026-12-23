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

#ifndef GUI_GUIDE_GOALS_H
#define GUI_GUIDE_GOALS_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"

#include "gui/guide_progress.h"
#include "gui/guide_sidecar.h"

namespace GUI {

/** Speed Play's stopwatch. It only counts time that is spent playing. */
class GuideStopwatch {
public:
	GuideStopwatch() : _running(false), _last(0), _time(0) {}

	void start();
	void stop() { _running = false; }

	/**
	 * Let time go by. Call it often, also while the game is paused.
	 *
	 * @param now     A clock, in milliseconds
	 * @param playing Whether the time since the last call counts
	 */
	void tick(uint32 now, bool playing);

	bool isRunning() const { return _running; }
	uint32 getTime() const { return _time; }

private:
	bool _running;
	uint32 _last;
	uint32 _time;
};

/** Decides when a fun fact pops up. Each does so once while the game runs. */
class GuideFactFeed {
public:
	/** The sidecar has to outlive this object. */
	explicit GuideFactFeed(const GuideSidecar &sidecar);

	/**
	 * Whether it is time for a fact. Call it while one could be shown.
	 *
	 * @return The fact's position in the sidecar's list, or -1
	 */
	int getNext(uint32 now, const Common::String &room);

private:
	const GuideSidecar &_sidecar;
	Common::Array<bool> _told;
	Common::String _room;
	/** When the next fact may come */
	uint32 _due;
};

/** The objects that a click finds, by their number in the sidecar. */
Common::Array<uint> getGuideObjectsAt(const GuideSidecar &sidecar, const Common::String &room, const Common::Point &point);

/** How a game ended. */
struct GuideFinish {
	/** Whether it was a whole game without a hint */
	bool unaided;
	/** Whether Speed Play timed it */
	bool timed;
	uint32 time;
};

/**
 * Whether the player has done what a badge is for.
 *
 * @param finish The ending just reached, or nullptr
 */
bool isGuideBadgeEarned(const GuideBadge &badge, const GuideSidecar &sidecar, const GuideProgress &progress, const GuideFinish *finish);

uint countGuideRoomsVisited(const GuideSidecar &sidecar, const GuideProgress &progress);
uint countGuideObjectsFound(const GuideSidecar &sidecar, const GuideProgress &progress);

/** A time as 4:05, or 1:04:05. */
Common::String formatGuideTime(uint32 milliseconds);

} // End of namespace GUI

#endif
