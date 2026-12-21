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

#include "terraglyph/hotspot_magnet/input.h"

namespace HotspotMagnet {

InputAdapter::InputAdapter(uint32 holdMillis, uint32 repeatDelay, uint32 repeatInterval, uint32 debounceMillis,
                           uint32 ringOkMillis)
	: _holdMillis(holdMillis), _repeatDelay(repeatDelay), _repeatInterval(repeatInterval),
	  _debounceMillis(debounceMillis), _ringOkMillis(ringOkMillis) {
}

Result InputAdapter::flip() {
	_okUsed = true;
	_mode = _mode == kModeMagnet ? kModeCursor : kModeMagnet;
	return Result(_mode == kModeCursor ? Result::kEnterCursor : Result::kEnterMagnet);
}

Result InputAdapter::actionStart(Action action, uint32 now) {
	if (action == kActOk) {
		// A device's repeats, and a second report of a press held, are
		// starts while it's held.
		if (_okHeld)
			return Result();
		_okHeld = true;
		_okStart = now;
		// The ring's edge: the whole press, its repeats and its end, does
		// nothing.
		_okUsed = _ringOkMillis && _anyDirStart && now - _lastDirStart < _ringOkMillis;
		return Result();
	}
	if (action < kActUp || action > kActRight)
		return Result();
	Held &d = _dirs[action];
	if (d.held)
		return Result();
	if (d.ended && now - d.lastEnd < _debounceMillis)
		return Result();
	d.held = true;
	d.start = now;
	d.repeats = 0;
	_anyDirStart = true;
	_lastDirStart = now;
	return Result((Direction)action, false);
}

Result InputAdapter::actionEnd(Action action, uint32 now) {
	if (action == kActOk) {
		if (!_okHeld)
			return Result();
		_okHeld = false;
		if (_okUsed)
			return Result();
		// No tick saw the threshold pass (a stalled frame): the press was long
		// all the same, and a long press never clicks (H6).
		if (now - _okStart >= _holdMillis)
			return flip();
		return Result(Result::kActivate);
	}
	if (action < kActUp || action > kActRight)
		return Result();
	Held &d = _dirs[action];
	if (!d.held)
		return Result();
	d.held = false;
	d.ended = true;
	d.lastEnd = now;
	return Result();
}

Result InputAdapter::tick(uint32 now) {
	if (_okHeld && !_okUsed && now - _okStart >= _holdMillis)
		return flip();
	if (!_repeatDelay)
		return Result();
	for (int a = kActUp; a <= kActRight; a++) {
		Held &d = _dirs[a];
		if (!d.held)
			continue;
		// The n-th repeat is due at the delay plus n - 1 intervals.
		const uint32 held = now - d.start;
		if (held < _repeatDelay)
			continue;
		const uint32 due = _repeatInterval ? (held - _repeatDelay) / _repeatInterval + 1 : 1;
		if (d.repeats < due) {
			d.repeats++;
			return Result((Direction)a, true);
		}
	}
	return Result();
}

void InputAdapter::reset() {
	// OK, if held, ends here with nothing: its repeats and its end are still
	// to come and do nothing, so a press held over a room change can't click
	// after it.
	if (_okHeld)
		_okUsed = true;
}

void InputAdapter::releaseAll() {
	_okHeld = false;
	_okUsed = false;
	for (int a = kActUp; a <= kActRight; a++)
		_dirs[a].held = false;
}

} // End of namespace HotspotMagnet
