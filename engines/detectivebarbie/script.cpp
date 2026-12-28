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

#include "common/config-manager.h"
#include "common/file.h"
#include "common/system.h"
#include "common/tokenizer.h"
#include "image/bmp.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/script.h"

namespace DetectiveBarbie {

TestScript::TestScript(DetectiveBarbieEngine *vm) : _vm(vm) {
	if (!ConfMan.hasKey("test_script"))
		return;
	Common::File f;
	if (!f.open(Common::FSNode(ConfMan.getPath("test_script")))) {
		warning("Can't open the test script");
		return;
	}
	while (!f.eos()) {
		Common::String line = f.readLine();
		line.trim();
		if (!line.empty() && line[0] != '#')
			_lines.push_back(line);
	}
}

void TestScript::fail(const Common::String &line) {
	const Actor &b = _vm->_actors[_vm->_barbie];
	debug("TEST FAILED at '%s': place %d, Barbie at %d %d %d", line.c_str(), _vm->_place, b.x, b.y, b.z);
	_next = _lines.size();
	_vm->quitGame();
}

void TestScript::run() {
	Actor &b = _vm->_actors[_vm->_barbie];
	while (active() && _vm->_now >= _wait) {
		const Common::String line = _lines[_next];
		const Common::StringArray word = Common::StringTokenizer(line).split();
		auto number = [&](uint i) { return i < word.size() ? atoi(word[i].c_str()) : 0; };

		if (word[0] == "until" || word[0] == "arrive") {
			bool done;
			if (word[0] == "arrive") {
				done = _vm->_place == number(1) && !_vm->_leaving;
			} else if (word[1] == "free") {
				done = !_vm->_controlsOff && !_vm->_talkStart && _vm->_mouse.x == 320;
			} else {
				const int at = word[1] == "x" ? b.x : b.z;
				done = word[2] == "<" ? at < number(3) : at > number(3);
			}
			if (!done) {
				if (!_giveUp)
					_giveUp = _vm->_now + 100000;
				if (_vm->_now > _giveUp)
					fail(line);
				return;
			}
			_giveUp = 0;
		} else if (word[0] == "mouse" || word[0] == "click") {
			_vm->_mouse = Common::Point(number(1), number(2));
			_vm->_clicked = word[0] == "click" && !_vm->_controlsOff;
		} else if (word[0] == "wait") {
			_wait = _vm->_now + number(1);
		} else if (word[0] == "place") {
			_vm->leaveTo(number(1), number(2));
			_next++;
			return;
		} else if (word[0] == "clue") {
			const int spot = CLIP<int>(number(1), 0, GameState::kClueSpots - 1);
			_vm->_state.clueAt[spot] = number(2);
			_vm->_state.clueFound[spot] = false;
		} else if (word[0] == "at") {
			b.x = number(1);
			b.y = number(2);
			b.z = number(3);
			b.fall = 0;
			b.fallSpeed = 1;
		} else if (word[0] == "shot") {
			Common::DumpFile out;
			if (out.open(Common::Path(word[1] + ".bmp")))
				Image::writeBMP(out, _vm->_screen);
		} else if (word[0] == "say") {
			debug("TEST %s: place %d, Barbie at %d %d %d, facing %d", line.c_str() + 4, _vm->_place, b.x, b.y, b.z, b.p[8]);
		} else if (word[0] == "original") {
			// Only for the original game
		} else if (word[0] == "quit") {
			debug("TEST DONE");
			_vm->quitGame();
		} else {
			fail(line);
		}
		_next++;
	}
}

} // End of namespace DetectiveBarbie
