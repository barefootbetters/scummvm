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

#ifndef SCUMM_GUIDE_VALUES_H
#define SCUMM_GUIDE_VALUES_H

#include "common/scummsys.h"
#include "common/str.h"

namespace Scumm {

/**
 * Where a Guided Play guide's values are in the game, and how many there are.
 *
 * Only reads, and checks every number first. A guide's mistake may cost it a
 * tip, but never the game.
 */
struct GuideValues {
	const int32 *vars;
	uint numVars;
	const byte *bits;
	uint numBits;
	const byte *owners;
	const byte *states;
	uint numObjects;
	/** Who has what the player carries */
	int player;

	GuideValues() : vars(nullptr), numVars(0), bits(nullptr), numBits(0), owners(nullptr), states(nullptr), numObjects(0), player(0) {}

	/**
	 * Read a value by the name that a guide has for it:
	 *
	 *   var:N    a variable
	 *   bit:N    a bit variable, 1 or 0
	 *   held:N   1 if the player carries object N, otherwise 0
	 *   state:N  the state of object N, which picks what it looks like
	 *
	 * @return False if there is no such value, which leaves the result alone
	 */
	bool read(const Common::String &name, int &value) const {
		const uint split = name.findFirstOf(':');
		// Five digits are plenty, and can't overflow
		if (split == Common::String::npos || name.size() - split < 2 || name.size() - split > 6)
			return false;
		uint number = 0;
		for (uint i = split + 1; i < name.size(); i++) {
			if (name[i] < '0' || name[i] > '9')
				return false;
			number = number * 10 + (name[i] - '0');
		}

		const Common::String kind(name.c_str(), split);
		if (kind == "var" && vars && number < numVars)
			value = vars[number];
		else if (kind == "bit" && bits && number < numBits)
			value = (bits[number >> 3] >> (number & 7)) & 1;
		else if (kind == "held" && owners && number < numObjects)
			value = owners[number] == player ? 1 : 0;
		else if (kind == "state" && states && number < numObjects)
			value = states[number];
		else
			return false;
		return true;
	}
};

} // End of namespace Scumm

#endif
