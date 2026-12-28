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
	enum { kDrawer = 126, kHint = 105 };
	SpriteFile sprites;
	sprites.load("fdesk.s16");
	_room.loadFlat("fdesk");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	const int drawer = spawn(&DetectiveBarbieEngine::actStill, sprites, 286, 345, 30, kDrawer, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 447, 189, 100, _state.pictureNumber * 2 + kHint, kGlassOnly);
	for (int i = 0; i < ARRAYSIZE(_state.pictureTiles); i++)
		spawn(&DetectiveBarbieEngine::actDeskTile, sprites);
	addHiddenTool(48, drawer);
	spawn(&DetectiveBarbieEngine::actPictureClose, _general);
	spawn(&DetectiveBarbieEngine::actBell, _general, 384, 230);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);
	if (_state.storyPlace() == kStoryFrontDesk)
		spawn(&DetectiveBarbieEngine::actDeskLines, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// Its number is its place in the puzzle. The last one lies beside it until she puts in her own.
void DetectiveBarbieEngine::actDeskTile(Actor &me) {
	enum { kLit = 51, kMissing = 102, kLast = 24 };
	static const int kColumns[5] = { 219, 257, 296, 336, 378 };
	ACTOR_BEGIN
	me.x = kColumns[me.number % 5];
	me.y = 103 - me.number % 5;
	me.z = 100;
	if (_state.pictureTiles[me.number] < 2) {
		me.draw = kInRoom;
		me.show(me.number * 2 + (_state.pictureTiles[me.number] ? kLit : 0));
	} else if (me.number == kLast && !_state.isToolUsed(kToolSecondKey)) {
		me.x = 377;
		me.y = 175;
		me.draw = kInRoom;
		me.show(kMissing);
		if (_state.storyPlace() == kStoryFrontDesk)
			spawn(&DetectiveBarbieEngine::actGlassLoop, _general, me.x, me.y, me.z - 1);
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// p0 is the list she's saying
void DetectiveBarbieEngine::actDeskLines(Actor &me) {
	enum { kPictureOfDesk = 1 };
	ACTOR_BEGIN
	for (;;) {
		{
			const bool puzzle = _state.isToolUsed(kToolSecondKey);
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
