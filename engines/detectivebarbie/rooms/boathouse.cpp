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

static const SolidBox kBalloonBox = { 0, 1167, 200, 600, 280, 360 };

void DetectiveBarbieEngine::enterBoathouse(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 1880, 559, 70, 42 },    // The front of the hotel
		{ 458, 565, 70, 32 },     // Back from the boats
		{ 1174, 479, 306, 29 }    // Back from the balloon
	};
	static const SolidBox kBoxes[] = {
		{ 0, 2200, 200, 600, 0, 40 },
		{ 0, 2200, 200, 600, 360, 400 },
		{ 0, 1500, 200, 600, 100, 280 },
		{ 0, 1100, 200, 600, 280, 360 },
		{ 1500, 1745, 200, 700, 100, 120 },
		{ 1500, 1725, 200, 700, 120, 140 },
		{ 1500, 1719, 200, 700, 140, 160 },
		{ 1500, 1693, 200, 700, 160, 180 },
		{ 1500, 1676, 200, 700, 180, 200 },
		{ 1500, 1650, 200, 700, 200, 220 },
		{ 1500, 1624, 200, 700, 220, 240 },
		{ 1500, 1597, 200, 700, 240, 260 },
		{ 1500, 1565, 200, 700, 260, 280 },
		{ 1890, 2200, 200, 600, 80, 200 },
		{ 0, 388, 200, 600, 0, 400 },
		{ 1295, 2000, 200, 700, 315, 400 },
		kBalloonBox
	};
	enum { kZachPlace = 8 };
	SpriteFile sprites, zach;
	sprites.load("boaths.s16");
	_room.load("boaths", 138, 255, 400, 240);
	_room.setCamera(0.8, 600, 450);
	for (const SolidBox &box : kBoxes)
		_room.addBox(box);

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	addOpenable(sprites, kOpenBarrel, 33);
	addOpenable(sprites, kOpenBench, 32);
	spawnClue(34);
	add(&DetectiveBarbieEngine::actBalloonWheel, sprites, { 1182, 490, 531, 158, 256, true });
	add(&DetectiveBarbieEngine::actBalloonDrop, sprites, { 1110, 223, 531, 0, 316, true });
	add(&DetectiveBarbieEngine::actBalloonBasket, sprites, { 1044, 446, 530, 34, 317, true });
	add(&DetectiveBarbieEngine::actLoop, sprites, { 318, 802, 154, 71, 256, true }, 0, 100);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 739, 807, 155, 84, 256, true }, 0, 100, 500);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 1131, 807, 155, 97, 256, true }, 0, 100, 1000);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 1527, 807, 155, 110, 256, true }, 0, 100, 1500);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 1888, 812, 155, 123, 256, true }, 0, 100, 2000);
	spawn(&DetectiveBarbieEngine::actChasePrize, _general);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 1286, 722, 290, 170, 16);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 1232, 729, 290, 172, 15);
	// Zach is out while it's his turn to be caught, and just after
	if (!(_state.storyPlace() == kZachPlace && _state.culprit == kZach) && !(_state.step && _state.places[_state.step - 1] == kZachPlace)) {
		zach.load("zach.s16");
		addPerson(zach, kPersonZach, 173, 564, 21);
	}
	add(&DetectiveBarbieEngine::actLoop, sprites, { 510, 393, 351, 175, 256, true }, 0, 80);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus06.wav");
	_sound.playAmbience("besfx001.wpk");
	roomLoop();
}

// The winch needs its spoke. p0 counts frames.
void DetectiveBarbieEngine::actBalloonWheel(Actor &me) {
	enum { kWithSpoke = 161 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.balloon) {
		_state.balloon = 2;
		me.show(kWithSpoke);
		me.y = 484;
		ACTOR_WAIT_FOREVER;
	}
	do {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
	} while (me.message != kClickedWithTool || _toolInHand != kToolSpoke);
	_state.setToolUsed(kToolSpoke);
	_toolInHand = -1;
	_lines.say(kSayToolWorks);
	_state.balloon = 1;
	_sound.playEffect("bhsfx002.wpk");
	me.show(kWithSpoke);
	me.y = 484;
	me.p[0] = 0;
	do {
		ACTOR_WAIT(50);
		me.step();
		if (++me.p[0] == 20)
			other(me, 1).p[0] = 0;
	} while (_state.balloon != 2);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// The balloon comes down with its basket, the next actor. p3 and p4 are 1 when each is there,
// and p5 is when the ropes have to be heard again.
void DetectiveBarbieEngine::actBalloonDrop(Actor &me) {
	enum { kBalloonDown = 32 };
	ACTOR_BEGIN
	if (!_state.balloon) {
		me.draw = kInRoom;
		me.p[0] = 1;
		while (me.p[0])
			ACTOR_WAIT(50);
		_lines.say(kSayOpened, 4);
		_sound.playEffect("bhsfx003.wpk");
		for (;;) {
			if (_now >= (uint32)me.p[5])
				me.p[5] = _now + _sound.playEffect("bhsfx004.wpk");
			if (!me.step())
				me.p[3] = 1;
			if (!other(me, 1).step()) {
				me.p[4] = 1;
				if (_state.balloon != 2) {
					_state.balloon = 2;
					_room.removeBox(kBalloonBox);
					_lines.say(kSayOpened, 0);
				}
			}
			if (me.p[3] && me.p[4])
				break;
			ACTOR_WAIT(50);
		}
	}
	_room.removeBox(kBalloonBox);
	_room.paste(me.sprites->block(kBalloonDown), 996, 172, 360, 344);
	ACTOR_END
}

void DetectiveBarbieEngine::actBalloonBasket(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.balloon) {
		while (me.step()) {
		}
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
