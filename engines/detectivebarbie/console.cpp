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

#include "detectivebarbie/console.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

Console::Console(DetectiveBarbieEngine *vm) : _vm(vm) {
	registerCmd("place", WRAP_METHOD(Console, cmdPlace));
	registerCmd("where", WRAP_METHOD(Console, cmdWhere));
	registerCmd("clues", WRAP_METHOD(Console, cmdClues));
	registerCmd("story", WRAP_METHOD(Console, cmdStory));
	registerCmd("give", WRAP_METHOD(Console, cmdGive));
}

bool Console::cmdPlace(int argc, const char **argv) {
	if (argc < 2) {
		debugPrintf("Usage: %s <place> [entrance]. 2 is the lobby, 12 the landing and 14 the library.\n", argv[0]);
		return true;
	}
	_vm->leaveTo(atoi(argv[1]), argc > 2 ? atoi(argv[2]) : 0);
	return false;
}

bool Console::cmdWhere(int argc, const char **argv) {
	Actor &b = _vm->_actors[_vm->_barbie];
	if (argc == 4) {
		b.x = atoi(argv[1]);
		b.y = atoi(argv[2]);
		b.z = atoi(argv[3]);
		b.fall = 0;
		b.fallSpeed = 1;
		return false;
	}
	debugPrintf("Place %d, Barbie at %d %d %d. To move her: %s <x> <y> <z>\n", _vm->_place, b.x, b.y, b.z, argv[0]);
	return true;
}

bool Console::cmdClues(int argc, const char **argv) {
	for (int i = 0; i < GameState::kSpots; i++) {
		if (_vm->_state.clueAt[i] >= 0)
			debugPrintf("Spot %d: clue %d%s\n", i, _vm->_state.clueAt[i], _vm->_state.clueFound[i] ? ", found" : "");
	}
	return true;
}

bool Console::cmdStory(int argc, const char **argv) {
	GameState &s = _vm->_state;
	if (argc == 2)
		s.step = CLIP<int>(atoi(argv[1]), 0, GameState::kLastStep);
	debugPrintf("Step %d of 0 to 8. The steps' places:", s.step);
	for (int place : s.places)
		debugPrintf(" %d", place);
	debugPrintf("\nClues:");
	for (byte clue : s.clues)
		debugPrintf(" %d", clue);
	debugPrintf("\nSuspects:");
	for (byte suspect : s.suspects)
		debugPrintf(" %d", suspect);
	debugPrintf("\nTools:");
	for (byte tool : s.tools)
		debugPrintf(" %d", tool);
	debugPrintf("\nTo change the step: %s <step>. To get something: give clue|suspect|tool <number>\n", argv[0]);
	return true;
}

bool Console::cmdGive(int argc, const char **argv) {
	if (argc != 3 || !_vm->_state.give(argv[1], atoi(argv[2])))
		debugPrintf("Usage: %s clue|suspect|tool <number>\n", argv[0]);
	return true;
}

} // End of namespace DetectiveBarbie
