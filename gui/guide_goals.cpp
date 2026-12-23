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

#include "gui/guide_goals.h"

#include "common/util.h"

namespace GUI {

/** A longer gap between two looks isn't play. The app was in the background. */
static const uint32 kLongestGap = 5000;

/** From entering a room to its first fact, and from one fact to the next. */
static const uint32 kFirstFactDelay = 4000;
static const uint32 kNextFactDelay = 30000;

void GuideStopwatch::start() {
	_running = true;
	_last = 0;
	_time = 0;
}

void GuideStopwatch::tick(uint32 now, bool playing) {
	if (!_running)
		return;
	if (_last && playing)
		_time += MIN(now - _last, kLongestGap);
	_last = now;
}

GuideFactFeed::GuideFactFeed(const GuideSidecar &sidecar) : _sidecar(sidecar), _due(0) {
	for (uint i = 0; i < sidecar.facts.size(); i++)
		_told.push_back(false);
}

int GuideFactFeed::getNext(uint32 now, const Common::String &room) {
	if (room != _room) {
		_room = room;
		_due = now + kFirstFactDelay;
	}
	if (room.empty() || (int32)(now - _due) < 0)
		return -1;

	for (uint i = 0; i < _sidecar.facts.size(); i++) {
		if (!_told[i] && _sidecar.facts[i].room == room) {
			_told[i] = true;
			_due = now + kNextFactDelay;
			return i;
		}
	}
	return -1;
}

Common::Array<uint> getGuideObjectsAt(const GuideSidecar &sidecar, const Common::String &room, const Common::Point &point) {
	Common::Array<uint> found;
	for (uint i = 0; i < sidecar.getObjectCount(); i++) {
		const GuideObject &object = sidecar.getObject(i);
		if (!object.room.empty() && object.room == room && object.area.contains(point))
			found.push_back(i);
	}
	return found;
}

uint countGuideRoomsVisited(const GuideSidecar &sidecar, const GuideProgress &progress) {
	uint count = 0;
	for (uint i = 0; i < sidecar.rooms.size(); i++)
		count += progress.hasVisited(sidecar.rooms[i].id) ? 1 : 0;
	return count;
}

uint countGuideObjectsFound(const GuideSidecar &sidecar, const GuideProgress &progress) {
	uint count = 0;
	for (uint i = 0; i < sidecar.getObjectCount(); i++)
		count += progress.hasFound(sidecar.getObject(i).id) ? 1 : 0;
	return count;
}

bool isGuideBadgeEarned(const GuideBadge &badge, const GuideSidecar &sidecar, const GuideProgress &progress, const GuideFinish *finish) {
	switch (badge.rule) {
	case GuideBadge::kNoHints:
		return finish && finish->unaided;
	case GuideBadge::kAllFound:
		return sidecar.getObjectCount() > 0 && countGuideObjectsFound(sidecar, progress) == sidecar.getObjectCount();
	case GuideBadge::kAllRooms:
		return !sidecar.rooms.empty() && countGuideRoomsVisited(sidecar, progress) == sidecar.rooms.size();
	case GuideBadge::kBeatTime:
		return finish && finish->timed && sidecar.targetTime && finish->time <= sidecar.targetTime;
	default:
		return false;
	}
}

Common::String formatGuideTime(uint32 milliseconds) {
	const uint seconds = milliseconds / 1000;
	if (seconds < 3600)
		return Common::String::format("%u:%02u", seconds / 60, seconds % 60);
	return Common::String::format("%u:%02u:%02u", seconds / 3600, seconds / 60 % 60, seconds % 60);
}

} // End of namespace GUI
