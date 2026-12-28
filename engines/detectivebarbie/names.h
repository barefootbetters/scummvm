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
#ifndef DETECTIVEBARBIE_NAMES_H
#define DETECTIVEBARBIE_NAMES_H

#include "common/str.h"
#include "detectivebarbie/formats.h"

namespace DetectiveBarbie {

/** The names a player can pick, in order, and the recordings of them. */
class Names {
public:
	enum { kLongest = 15 };       ///< How much of a name can be typed

	void load();
	int count() const { return _count; }
	/** Lower case, as in the files. */
	Common::String name(int index) const;
	/** The first name that begins with some text, or -1. */
	int find(const Common::String &start) const;
	/** The .wpk of someone saying a name. False if there isn't one. */
	bool recording(const Common::String &name, Bytes &wpk) const;

	/** How the game writes a name: a capital at the start of each word. */
	static Common::String display(const Common::String &name);

private:
	enum { kEntrySize = 20 };
	Bytes _list;
	int _count = 0;
};

} // End of namespace DetectiveBarbie

#endif
