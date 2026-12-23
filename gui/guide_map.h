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

#ifndef GUI_GUIDE_MAP_H
#define GUI_GUIDE_MAP_H

#include "common/array.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "common/str.h"

#include "gui/guide_sidecar.h"

namespace GUI {

class GuideSource;

/** What a player has done in one game, kept on the device. */
class GuideProgress {
public:
	/** Note something down. False if it was already. */
	bool visit(const Common::String &room) { return add(_visited, room); }
	bool open(const Common::String &room) { return add(_opened, room); }

	bool hasVisited(const Common::String &room) const { return _visited.contains(room); }

	/** Whether the player saw the lock come off a room on the map. */
	bool hasOpened(const Common::String &room) const { return _opened.contains(room); }

	/** As the contents of a file, and back. A bad one changes nothing. */
	Common::String write() const;
	bool parse(const Common::String &json);

private:
	typedef Common::HashMap<Common::String, bool> Set;

	static bool add(Set &set, const Common::String &id);

	Set _visited;
	Set _opened;
};

/** The state of each area of a guide's map. */
class GuideMap {
public:
	struct Area {
		bool locked;
		/** Whether the player has ever been there, and may know its name */
		bool visited;
		/** Whether the player is there now */
		bool here;
		/** Open, but the player hasn't seen the lock come off yet */
		bool opening;

		bool operator==(const Area &other) const {
			return locked == other.locked && visited == other.visited && here == other.here && opening == other.opening;
		}
		bool operator!=(const Area &other) const { return !(*this == other); }
	};

	/** The sidecar has to outlive this object. */
	explicit GuideMap(const GuideSidecar &sidecar);

	/**
	 * Look at the game again.
	 *
	 * @param source The game, or nullptr if it can't be asked. The map is as
	 *               at the start of the game then, with nobody on it.
	 * @return Whether there is anything new to show.
	 */
	bool update(const GuideSource *source, const GuideProgress &progress);

	/** One for each of the sidecar's map areas, in the same order. */
	const Common::Array<Area> &getAreas() const { return _areas; }

private:
	const GuideSidecar &_sidecar;
	Common::Array<Area> _areas;
};

/** Whether a point is inside a shape. */
bool isInGuideShape(const Common::Array<Common::Point> &shape, const Common::Point &point);

/**
 * The best place in a shape for a symbol: inside it, however it bends, and
 * far from its edges.
 *
 * @param distance How far the nearest edge is
 */
Common::Point getGuideShapeCenter(const Common::Array<Common::Point> &shape, int &distance);

} // End of namespace GUI

#endif
