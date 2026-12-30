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

#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

/** The front desk, with the sliding puzzle in its drawer. */

void DetectiveBarbieEngine::enterFrontDesk() {
	enum { kHint = 105 };
	SpriteFile sprites;
	sprites.load("fdesk.s16");
	_room.loadFlat("fdesk");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	const int drawer = spawn(&DetectiveBarbieEngine::actDeskDrawer, sprites, 286, 345, 30, 126);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 447, 189, 100, _state.pictureNumber * 2 + kHint, kGlassOnly);
	for (int i = 0; i < ARRAYSIZE(_state.pictureTiles); i++)
		spawn(&DetectiveBarbieEngine::actDeskTile, sprites);
	addHiddenTool(48, drawer);
	spawn(&DetectiveBarbieEngine::actPostcardRack, _general);
	spawn(&DetectiveBarbieEngine::actBell, _general, 384, 230);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);
	if (_state.storyPlace() == kStoryFrontDesk)
		spawn(&DetectiveBarbieEngine::actDeskLines, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// It opens when the puzzle is solved, and shuts again after a while
void DetectiveBarbieEngine::actDeskDrawer(Actor &me) {
	enum { kOpening = 126, kClosing = 137 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	while (_state.isPictureSolved())
		ACTOR_WAIT(100);
	for (;;) {
		me.show(kOpening);
		while (!_state.isPictureSolved())
			ACTOR_WAIT(100);
		_lines.stopRepeating(kSayDesk);
		_lines.stopRepeating(kSayDeskPicture);
		_lines.stopRepeating(kSayDeskPuzzle);
		_sound.playEffect("fdsfx004.wpk");
		ACTOR_WAIT(2500);
		_sound.playEffect("fdsfx005.wpk");
		while (me.step())
			ACTOR_WAIT(50);
		ACTOR_WAIT(7000);
		me.show(kClosing);
		while (me.step())
			ACTOR_WAIT(50);
		while (_state.isPictureSolved())
			ACTOR_WAIT(100);
	}
	ACTOR_END
}

// Which of five rows or columns, or -1 if it's in none
static int findBand(int at, const int (&edges)[6]) {
	for (int i = 0; i < 5; i++) {
		if (at >= edges[i] && at < edges[i + 1])
			return i;
	}
	return -1;
}

// Its number is its place in the puzzle. The last one is locked until she uses her key. p0 is
// the marker on the lock, and p1 is 1 when the click is with the key.
void DetectiveBarbieEngine::actDeskTile(Actor &me) {
	enum { kLit = 51, kLock = 102, kLast = 24 };
	static const int kColumns[5] = { 219, 257, 296, 336, 378 };
	static const Common::Rect kLockSpot(310, 145, 447, 214);
	// The desk is seen from the side, so each column has its own rows
	static const int kColumnEdges[6] = { 206, 241, 280, 320, 361, 405 };
	static const int kRowEdges[5][6] = {
		{ 33, 66, 101, 135, 169, 203 }, { 30, 64, 99, 134, 169, 204 }, { 26, 62, 98, 134, 169, 205 },
		{ 23, 60, 97, 134, 169, 205 }, { 19, 58, 96, 133, 170, 206 }
	};
	ACTOR_BEGIN
	me.z = 100;
	for (;;) {
		me.x = kColumns[me.number % 5];
		me.y = 103 - me.number % 5;
		if (_state.pictureTiles[me.number] < 2) {
			me.draw = kInRoom;
			me.show(me.number * 2 + (_state.pictureTiles[me.number] ? kLit : 0));
		} else if (_state.pictureTiles[me.number] == 2) {
			me.draw = kHidden;
		} else {
			me.x = 377;
			me.y = 175;
			me.draw = kInRoom;
			me.show(kLock);
			if (!me.p[0] && _state.storyPlace() == kStoryFrontDesk)
				me.p[0] = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, me.x, me.y, me.z - 1);
		}
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		me.p[1] = me.message == kClickedWithTool && _toolInHand == kToolDeskKey;
		if (me.message != kClicked && !me.p[1])
			continue;

		// One click can reach several tiles, and only counts once
		for (int i = 0; i < ARRAYSIZE(_state.pictureTiles); i++)
			(&me - me.number)[i].message = kNoMessage;
		if (me.p[1] && _state.pictureTiles[kLast] == 3) {
			if (kLockSpot.contains(_mouse)) {
				Actor &last = (&me - me.number)[kLast];
				if (last.p[0])
					kill(_actors[last.p[0]]);
				last.p[0] = 0;
				_state.pictureTiles[kLast] = 2;
				_toolInHand = -1;
				_sound.playEffect("fdsfx002.wpk");
				_state.setToolUsed(kToolDeskKey);
			}
		} else {
			const int column = findBand(_mouse.x, kColumnEdges);
			const int row = column < 0 ? -1 : findBand(_mouse.y, kRowEdges[column]);
			if (row >= 0 && _state.slideTile(column, row))
				_sound.playEffect("fdsfx001.wpk");
		}
	}
	ACTOR_END
}

// p0 is the list she's saying
void DetectiveBarbieEngine::actDeskLines(Actor &me) {
	enum { kPictureOfDesk = 1 };
	ACTOR_BEGIN
	for (;;) {
		{
			const bool puzzle = _state.isToolUsed(kToolDeskKey);
			const LineList list = puzzle ? kSayDeskPuzzle : _state.pictureHeard[kPictureOfDesk] ? kSayDeskPicture : kSayDesk;
			if (me.p[0] != list) {
				if (me.p[0])
					_lines.stopRepeating((LineList)me.p[0]);
				me.p[0] = list;
				_lines.repeat(list, puzzle ? 10000 : 3000, 20000);
			}
		}
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
