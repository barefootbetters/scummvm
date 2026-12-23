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

#ifndef GUI_GUIDE_PROGRESS_H
#define GUI_GUIDE_PROGRESS_H

#include "common/array.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/str.h"

namespace GUI {

/** What a player has done in one game, kept on the device. */
class GuideProgress {
public:
	/** The most best times that are kept */
	static const uint kMaxTimes = 5;

	GuideProgress() : _unaided(false) {}

	/** Note something down. False if it was already. */
	bool visit(const Common::String &room) { return add(kVisited, room); }
	bool open(const Common::String &room) { return add(kOpened, room); }
	bool find(const Common::String &object) { return add(kFound, object); }
	bool earn(const Common::String &badge) { return add(kEarned, badge); }

	bool hasVisited(const Common::String &room) const { return _sets[kVisited].contains(room); }

	/** Whether the player saw the lock come off a room on the map. */
	bool hasOpened(const Common::String &room) const { return _sets[kOpened].contains(room); }

	bool hasFound(const Common::String &object) const { return _sets[kFound].contains(object); }
	bool hasEarned(const Common::String &badge) const { return _sets[kEarned].contains(badge); }

	/** Whether the player began a new game, and hasn't asked for a hint since. */
	bool isUnaided() const { return _unaided; }

	/** False if it was so already. */
	bool setUnaided(bool unaided);

	/** Speed Play's best times in milliseconds, the shortest first. */
	const Common::Array<uint32> &getBestTimes() const { return _bestTimes; }

	/** Note a time down, if it is among the best. True if it beats them all. */
	bool addTime(uint32 time);

	/** As the contents of a file, and back. A bad one changes nothing. */
	Common::String write() const;
	bool parse(const Common::String &json);

private:
	typedef Common::HashMap<Common::String, bool> Set;

	enum {
		kVisited,
		kOpened,
		kFound,
		kEarned,
		kSetCount
	};

	/** What the sets are called in the file */
	static const char *const kSetNames[kSetCount];

	bool add(uint set, const Common::String &id);

	Set _sets[kSetCount];
	bool _unaided;
	Common::Array<uint32> _bestTimes;
};

} // End of namespace GUI

#endif
