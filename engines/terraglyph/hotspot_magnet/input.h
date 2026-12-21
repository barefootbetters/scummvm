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

#ifndef TERRAGLYPH_HOTSPOT_MAGNET_INPUT_H
#define TERRAGLYPH_HOTSPOT_MAGNET_INPUT_H

#include "common/scummsys.h"

#include "terraglyph/hotspot_magnet/navigation.h"

namespace HotspotMagnet {

/** Where the D-pad goes: to the next target, or to ScummVM's Virtual Mouse. */
enum Mode {
	kModeMagnet,
	kModeCursor
};

/** Magnet's buttons, as the keymaps' custom engine actions name them. */
enum Action {
	kActUp,
	kActDown,
	kActLeft,
	kActRight,
	kActOk,
	kActCount
};

/** What an input asks of the engine. */
struct Result {
	enum Kind {
		kNone,
		kNavigate,    // a press in dir
		kActivate,    // a short OK: a click
		kEnterCursor, // a long OK switched to cursor mode
		kEnterMagnet  // a long OK switched to Magnet mode
	};
	Kind kind = kNone;
	Direction dir = kDirUp; // for kNavigate
	bool repeat = false;    // for kNavigate

	Result() {}
	explicit Result(Kind k) : kind(k) {}
	Result(Direction d, bool r) : kind(kNavigate), dir(d), repeat(r) {}
};

/**
 * Hotspot Magnet's input adapter (its plan's 4.2 C, 6.2, 6.3): the mode, OK's
 * hold and the directions' held state, turned into what the engine does. It
 * knows no engine and keeps no clock: every time is the engine's, in
 * milliseconds, passed in.
 *
 * - OK's first start records the time; later starts while it's held are
 *   ignored. On a tick at or past the threshold the mode flips and the hold
 *   is used. At OK's end a used hold gives nothing, any other a click. An
 *   end that comes at or past the threshold with no tick between flips the
 *   mode then, so a long press never clicks.
 * - A direction's start gives a press; starts while it's held are ignored.
 *   A start within the debounce of that direction's last end is ignored.
 * - An OK that starts within the ring window of a direction's start is
 *   ignored, its whole press (0 turns the window off).
 * - An end with no start is ignored.
 */
class InputAdapter {
public:
	/** OK's long-press threshold (H10). */
	static const uint32 kHoldMillis = 600;
	/** A direction's start this soon after its end is the remote's double report (H21). */
	static const uint32 kDebounceMillis = 80;
	/** An OK this soon after a direction's start is the ring's edge (6.3); 0 is off. */
	static const uint32 kRingOkMillis = 0;

	/**
	 * @param repeatDelay  How long a direction is held before the adapter's
	 *                     own repeats start; 0 means no repeats (H21).
	 * @param repeatInterval  The time between them.
	 */
	InputAdapter(uint32 holdMillis = kHoldMillis, uint32 repeatDelay = 0, uint32 repeatInterval = 0,
	             uint32 debounceMillis = kDebounceMillis, uint32 ringOkMillis = kRingOkMillis);

	Result actionStart(Action action, uint32 now);
	Result actionEnd(Action action, uint32 now);
	/** Once a game tick: the hold's threshold, and the repeats. */
	Result tick(uint32 now);
	/** A room change, a movie or a pause: OK's hold ends with no click; the rest of that press does nothing. */
	void reset();
	/** Forget every button held, as if each came up unseen (its end was lost in a dialog). */
	void releaseAll();
	void setMode(Mode mode) { _mode = mode; }
	Mode getMode() const { return _mode; }
	bool isOkHeld() const { return _okHeld; }

private:
	uint32 _holdMillis, _repeatDelay, _repeatInterval, _debounceMillis, _ringOkMillis;
	Mode _mode = kModeMagnet;

	bool _okHeld = false;
	bool _okUsed = false;
	uint32 _okStart = 0;

	struct Held {
		bool held = false;
		uint32 start = 0;
		uint32 repeats = 0;   // repeats given in this hold
		bool ended = false;   // an end was seen
		uint32 lastEnd = 0;
	};
	Held _dirs[4];
	bool _anyDirStart = false;
	uint32 _lastDirStart = 0;

	Result flip();
};

} // End of namespace HotspotMagnet

#endif
