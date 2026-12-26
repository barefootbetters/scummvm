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

#include "gui/guided_play.h"

#include "scumm/guide_values.h"
#include "scumm/scumm.h"

namespace Scumm {

//
// Guided Play: what a guide's panel asks the game
//

Common::String ScummEngine::getGuideRoom() const {
	if (_currentRoom == 0 || isSmushActive())
		return Common::String();
	// The Curse of Monkey Island's save screen is a room like any other
	if (_game.version == 8 && _currentRoom == 92)
		return Common::String();
	return Common::String::format("%d", _currentRoom);
}

bool ScummEngine::getGuideValue(const Common::String &name, int &value) const {
	GuideValues values;
	values.vars = _scummVars;
	values.numVars = MAX(_numVariables, 0);
	values.bits = _bitVars;
	values.numBits = MAX(_numBitVariables, 0);
	values.owners = _objectOwnerTable;
	values.states = _objectStateTable;
	values.classes = _classData;
	values.numObjects = MAX(_numGlobalObjects, 0);
	if (_scummVars && VAR_EGO != 0xFF)
		values.player = _scummVars[VAR_EGO];
	return values.read(name, value);
}

Common::Point ScummEngine::getGuideViewOrigin() const {
	// The same sum as for the pointer's place in the room, in processInput()
	const VirtScreen &screen = _virtscr[kMainVirtScreen];
	return Common::Point(screen.xstart, (_game.version >= 7 ? _screenTop : 0) - screen.topline);
}

void ScummEngine::notifyGuideOfRoom(int room) {
	if (_game.id != GID_CMI)
		return;
	// A new game begins at the choice of Regular or Mega-Monkey, and the game's
	// own credits only come after its ending
	if (room == 87)
		GUI::GuidedPlay::notifyGame(GUI::GuidedPlay::kNewGame);
	else if (room == 93)
		GUI::GuidedPlay::notifyGame(GUI::GuidedPlay::kFinishedGame);
}

} // End of namespace Scumm
