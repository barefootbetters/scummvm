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

#include "common/debug.h"
#include "common/events.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/screens/chase.h"

namespace DetectiveBarbie {

// A TV's remote (gui_dpad_focus) can't steer while OK is held, so a press starts her and the next one stops
// her. Letting go after a long press stops her too.
bool Chase::isDriving() {
	enum { kLongPress = 500 };
	if (_vm._clicked) {
		_driving = !_driving;
		_pressedAt = _time;
	} else if (_wasHeld && !_vm._buttonDown && _time - _pressedAt >= kLongPress) {
		_driving = false;
	}
	_wasHeld = _vm._buttonDown;
	return _driving;
}

void Chase::step() {
	_time += _step;
	_mouseX = CLIP<int>(_vm._mouse.x, 0, 639);
	_mouseY = CLIP<int>(_vm._mouse.y, 0, 479);
	_button = _vm._remote ? isDriving() : _vm._buttonDown;
	if (_follow)
		chase();
	_clicked = _vm._clicked;
	_vm._clicked = false;
	tick();
}

Chase::Result Chase::run() {
	enum { kMostBehind = 200, kFrameTime = 10 };
	OSystem &system = *_vm._system;
	_vm._chase = this;
	_vm._now = system.getMillis();
	_vm._lines.resume(_vm._now);
	_vm._lines.stopRepeating(kSayChatter);
	start();
	step();
	uint32 last = system.getMillis();
	while (_result == kRunning && !_vm._leaving && !_vm.shouldQuit()) {
		_vm._now = system.getMillis();
		_vm.handleEvents();
		if (_vm._leaving)
			break;                 // A saved game was loaded
		if (_vm._rightClicked && _practice)
			_result = kLeft;
		_vm._rightClicked = false;

		if (_vm._now - last > kMostBehind)
			last = _vm._now - kMostBehind;
		for (; _skip > 0 && _result == kRunning; _skip -= _step)
			step();
		for (; (int)(_vm._now - last) >= _step && _result == kRunning; last += _step)
			step();
		draw();
		_vm._lines.update(_vm._now);
		if (_vm._wipeIn) {
			_vm.wipe(true);
			_vm._wipeIn = false;
			last = system.getMillis();
			continue;
		}
		if (_vm._script->active())
			_vm._script->run();
		system.copyRectToScreen(_vm._screen.getPixels(), _vm._screen.pitch, 0, 0, kScreenWidth, kScreenHeight);
		system.updateScreen();
		const uint32 spent = system.getMillis() - _vm._now;
		if (spent < kFrameTime)
			system.delayMillis(kFrameTime - spent);
	}
	_vm._chase = nullptr;
	_vm._rightClicked = false;
	_vm.wipe(false);
	debug("Chase: %s after %d ms: %s", _result == kWon ? "won" : _result == kLost ? "lost" : "left", _time, describe().c_str());
	return _result;
}

// The farthest first
void Chase::drawSprites(Common::Array<Actor *> &sprites) {
	for (uint i = 1; i < sprites.size(); i++) {
		for (uint j = i; j > 0 && sprites[j - 1]->z < sprites[j]->z; j--)
			SWAP(sprites[j - 1], sprites[j]);
	}
	for (Actor *a : sprites) {
		Blit blit;
		const byte *frame = a->frame(blit.mirror);
		if (!frame || !a->palette)
			continue;
		blit.x = a->x;
		blit.y = a->y;
		blit.scale = a->scale;
		blit.palette = a->palette;
		blit.alpha = a->alpha;
		blit.mask = a->mask;
		_vm._room.drawSprite(_vm._screen, frame, blit);
	}
}

} // End of namespace DetectiveBarbie
