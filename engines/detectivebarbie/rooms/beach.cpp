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

void DetectiveBarbieEngine::enterBeach(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 102, 441, 175, 29 },    // The front of the hotel
		{ 474, 391, 292, 29 },    // The lighthouse
		{ 543, 544, 146, 26 },    // The kitchen
		{ 941, 408, 819, 35 },    // Down with a hang glider
		{ 2057, 554, 522, 38 }    // The beach racers
	};
	static const SolidBox kBoxes[] = {
		{ 100, 344, 200, 600, 310, 900 },
		{ 310, 563, 200, 600, 344, 900 },
		{ 563, 692, 200, 600, 510, 900 },
		{ 756, 807, 200, 600, 240, 320 },
		{ 0, 378, 350, 800, -20, 120 },
		{ 661, 1530, 350, 800, -20, 160 },
		{ 1417, 1424, 200, 700, 377, 455 },
		{ 2105, 2500, 350, 900, 0, 560 },
		{ 1891, 2019, 350, 800, 530, 570 },
		{ 1545, 1718, 350, 800, 540, 626 },
		{ 799, 890, 350, 800, 750, 900 },
		{ 2025, 2110, 350, 800, 0, 353 },
		{ 1498, 1518, 350, 800, 294, 308 },
		{ 1010, 1015, 200, 600, 670, 694 },
		{ 1122, 1128, 200, 600, 714, 742 },
		{ 1185, 1200, 200, 600, 660, 705 },
		{ -10, 183, 200, 600, 232, 300 },
		{ 0, 100000, 0, 100000, 0, 90 }
	};
	static const struct {
		int x, y, z, frame, hint, scale;
	} kMarkers[] = {
		{ 1364, 649, 184, 59, 8, 256 }, { 1382, 599, 266, 61, 10, 512 }, { 351, 518, 184, 63, 11, 256 }, { 1125, 536, 184, 65, 13, 502 },
		{ 305, 503, 184, 67, 9, 256 }, { 499, 529, 184, 69, 12, 256 }, { 1043, 590, 184, 71, 14, 510 }
	};
	SpriteFile sprites, becky, suspect;
	sprites.load("beach.s16");
	becky.load("becky.s16");
	_room.load("beach", 16, 199, 1000, 50);
	_room.setCamera(1, 600, 450);
	for (const SolidBox &box : kBoxes)
		_room.addBox(box);
	_stepUp = 60;
	_bodyDown = 20;

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 2237, 380, 190, 20, 258, false });
	add(&DetectiveBarbieEngine::actLoop, sprites, { 833, 66, 234, 32, 303, true });
	add(&DetectiveBarbieEngine::actGondola, sprites, { 148, 346, 302, 10, 369, false });
	spawnClue(24);
	spawnClue(25);
	spawnClue(23);
	spawnClue(22);
	spawn(&DetectiveBarbieEngine::actChasePrize, _general);
	for (const auto &m : kMarkers)
		add(&DetectiveBarbieEngine::actGlassMarker, sprites, { m.x, m.y, m.z, m.frame, m.scale, false }, m.hint);
	add(&DetectiveBarbieEngine::actBecky, becky, { 1364, 589, 311, 20, 196, true });
	add(&DetectiveBarbieEngine::actStill, sprites, { 248, 418, 291, 77, 365, true }, kInRoom);
	if (entrance == 3)
		add(&DetectiveBarbieEngine::actStill, sprites, { 919, 406, 841, 74, 433, false }, kInRoom);
	if (_state.storyPlace() == 12) {
		suspect.load("suspect.s16");
		add(&DetectiveBarbieEngine::actRunaway, suspect, { 1966, 516, 581, 0, 114, false }, 1, 0);
	}
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus06.wav");
	_sound.playAmbience("besfx001.wpk");
	roomLoop();
}

void DetectiveBarbieEngine::actGondola(Actor &me) {
	ACTOR_BEGIN
	me.id = kIdGondola;
	me.order = kFirst;
	me.draw = kInRoom;
	me.p[0] = 1;
	while (me.p[0])
		ACTOR_WAIT(50);
	me.order = kByDepth;
	leaveTo(kPlaceGondola, 0);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Around to the gondola's door, and in
void DetectiveBarbieEngine::actBoardGondola(Actor &me) {
	static const int kWalking[8] = { 50, 69, 88, 107, 126, 145, 180, 215 };
	ACTOR_BEGIN
	if (me.z < 292) {
		if (me.x < 330) {
			while (me.p[8] != kRight) {
				me.p[8] = nextFacing(me.p[8], kRight);
				me.show(kWalking[me.p[8]]);
				ACTOR_WAIT(70);
			}
			me.show(kWalking[kRight]);
			while (me.x < 330) {
				me.step();
				me.x += 10;
				ACTOR_WAIT(50);
			}
		}
		while (me.p[8] != kAway) {
			me.p[8] = nextFacing(me.p[8], kAway);
			me.show(kWalking[me.p[8]]);
			ACTOR_WAIT(70);
		}
		while (me.z < 292) {
			me.step();
			me.z += 5;
			ACTOR_WAIT(70);
		}
	}
	while (me.p[8] != kLeft) {
		me.p[8] = nextFacing(me.p[8], kLeft);
		me.show(kWalking[me.p[8]]);
		ACTOR_WAIT(70);
	}
	while (me.x > 140) {
		me.step();
		me.x -= 7;
		ACTOR_WAIT(50);
		if (me.x > 220) {
			me.y -= 2;
			me.scale -= 2;
		}
	}
	me.z = 303;
	me.show(38);
	ACTOR_WAIT(50);
	me.show(35);
	if (Actor *gondola = findActor(kIdGondola))
		gondola->p[0] = 0;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actBecky(Actor &me) {
	enum { kMoving = 20, kTalkLines = 8 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		if (me.message == kClicked) {
			if (!_state.beckyTalked && !_state.clues.empty() && !_state.suspects.empty()) {
				_state.beckyTalked = true;
				for (int i = 0; i < kTalkLines; i++)
					_lines.say(kSayBeckyTalk);
			} else {
				_lines.say(kSayBeckyHello);
				_lines.say(kSayBeckyReply);
			}
			while (_lines.isWaiting(kSayBeckyTalk) || _lines.isWaiting(kSayBeckyReply))
				ACTOR_WAIT(50);
		} else if (chance(70)) {
			me.show(kMoving);
			while (me.step())
				ACTOR_WAIT(40);
		}
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
