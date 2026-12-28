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

/** The lighthouse, outside and inside. */

void DetectiveBarbieEngine::enterLighthouse(int entrance) {
	SpriteFile sprites, suspect;
	sprites.load("lighths.s16");
	_room.loadFlat("lighths");

	spawnFlatBarbie(entrance);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 173, 414, 2, 82, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 167, 215, 99, 119, kInRoom);
	spawn(&DetectiveBarbieEngine::actRoomDoor, sprites, 580, 219, 500, 72, kIdLighthouseDoor, kPlaceLighthouseInside, 0, 2);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 104, 189, 195, 18); // The next one's other half
	spawn(&DetectiveBarbieEngine::actLighthouseGondola, sprites, 108, 143, 200, 54, entrance != 1);
	spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, 47);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 358, 327, 0, 122, 17);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 351, 316, 0, 124, 19);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 351, 289, 0, 126, 19);
	if (_state.storyPlace() == kStoryHangGlider) {
		suspect.load("suspect.s16");
		add(&DetectiveBarbieEngine::actLighthouseRunaway, suspect, { 164, 331, 12, 19, 94, false });
	}
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus04.wav");
	_sound.playAmbience("lesfx001.wpk");
	roomLoop();
}

// It takes her down to the beach. The actor before it is its other half. p0 is 1 when it's here
// already, p1 is 1 while it waits for her, and p9 counts frames.
void DetectiveBarbieEngine::actLighthouseGondola(Actor &me) {
	enum { kArrive = 36, kArriveHalf = 0, kLeave = 54, kLeaveHalf = 18, kFrames = 16 };
	static const int kAlong[kFrames] = { 0, 0, 0, 0, 0, 0, 3, 9, 10, 28, 28, 35, 46, 46, 0, 0 };
	ACTOR_BEGIN
	me.id = kIdLighthouseGondola;
	if (!me.p[0]) {
		ACTOR_WAIT(2000);
		me.draw = other(me, -1).draw = kInRoom;
		me.show(kArrive);
		other(me, -1).show(kArriveHalf);
		for (me.p[9] = 0; me.p[9] < kFrames; me.p[9]++) {
			ACTOR_WAIT(100);
			me.step();
			other(me, -1).step();
			if (me.p[9] == 8)
				_sound.playEffect("besfx004.wpk");
		}
	}
	me.show(kLeave);
	other(me, -1).show(kLeaveHalf);
	me.draw = other(me, -1).draw = kInRoom;
	me.p[1] = 1;
	while (me.p[1])
		ACTOR_WAIT(50);
	_actors[_barbie].z = me.z - 1;
	_sound.playEffect("besfx003.wpk");
	for (me.p[9] = 0; me.p[9] < kFrames; me.p[9]++) {
		ACTOR_WAIT(100);
		me.step();
		other(me, -1).step();
		if (me.p[9] == 5)
			_sound.playEffect("besfx005.wpk");
		_actors[_barbie].x -= kAlong[me.p[9]];
	}
	leaveTo(kPlaceBeach, 1);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Up the last steps and into the gondola. p9 counts.
void DetectiveBarbieEngine::actRideDown(Actor &me) {
	ACTOR_BEGIN
	me.show(walking(kAwayLeft));
	me.z = 100;
	for (me.p[9] = 0; me.p[9] < 10; me.p[9]++) {
		ACTOR_WAIT(50);
		me.step();
		me.x -= 3;
		me.y -= 2;
		me.scale--;
	}
	for (me.p[8] = kLeft; me.p[8] >= kFront; me.p[8]--) {
		me.show(standing(me.p[8]));
		me.x--;
		me.scale--;
		if (me.p[8] > kFront)
			ACTOR_WAIT(50);
	}
	me.p[8] = kFront;
	while (!findActor(kIdLighthouseGondola)->p[1])
		ACTOR_WAIT(50);
	findActor(kIdLighthouseGondola)->p[1] = 0;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actEnterLighthouse(Actor &me) {
	ACTOR_BEGIN
	openDoor(kIdLighthouseDoor);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Whoever it is runs off to the hang gliders
void DetectiveBarbieEngine::actLighthouseRunaway(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	while (me.x > -100) {
		ACTOR_WAIT(50);
		me.step();
		me.x -= 9;
		if (!me.p[0] && me.x < 50) {
			me.p[0] = 1;
			_lines.say(kSayRunaway, 2);
		}
	}
	ACTOR_END
}

// ---- Inside ----

void DetectiveBarbieEngine::enterLighthouseInside() {
	SpriteFile sprites;
	sprites.load("lighthsi.s16");
	_room.loadFlat("lighthsi");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	addOpenable(sprites, kOpenLighthouseChest, 44);
	addOpenable(sprites, kOpenLighthouseLocker, 45);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 528, 415, 7, 12, kInRoom);
	spawn(&DetectiveBarbieEngine::actShip, sprites, 319, 141, 1000);
	spawn(&DetectiveBarbieEngine::actGlobeCase, sprites, 157, 346, 100, 73);
	const int globe = spawn(&DetectiveBarbieEngine::actGlobe, sprites, 108, 281, 110, 53);
	// North, east, south and west
	spawn(&DetectiveBarbieEngine::actGlobeButton, sprites, 115, 150, 105, 6);
	spawn(&DetectiveBarbieEngine::actGlobeButton, sprites, 195, 224, 105, 0);
	spawn(&DetectiveBarbieEngine::actGlobeButton, sprites, 118, 299, 105, 9);
	spawn(&DetectiveBarbieEngine::actGlobeButton, sprites, 35, 227, 105, 3);
	addHiddenTool(46, globe);
	spawn(&DetectiveBarbieEngine::actSpyglass, _general, 263, 247);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus04.wav");
	roomLoop();
}

// The case on the table has the globe's code in it. The next five actors are the code, p0 is
// the marker, and p9 counts frames.
void DetectiveBarbieEngine::actGlobeCase(Actor &me) {
	enum { kShut = 73, kOpen = 83 };
	static const int kWays[4] = { 115, 93, 126, 104 };
	static const Common::Rect kCase(107, 344, 220, 404);
	ACTOR_BEGIN
	me.draw = kInRoom;
	for (int i = 0; i < ARRAYSIZE(_state.globeCode); i++) {
		me.p[1 + i] = spawn(&DetectiveBarbieEngine::actStill, *me.sprites, 146, 336, 99, kWays[_state.globeCode[i]], kHidden);
		for (int k = 0; k < i * 2; k++)
			_actors[me.p[1 + i]].step();
	}
	if (_state.storyPlace() == kStoryLighthouse)
		me.p[0] = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, me.x, me.y + 10, me.z - 1);
	for (;;) {
		me.show(kShut);
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClickedWithTool || !kCase.contains(_mouse) || _toolInHand != kToolLighthouseKey);
		if (me.p[0])
			kill(_actors[me.p[0]]);
		me.p[0] = 0;
		_toolInHand = -1;
		_lines.say(kSayToolWorks);
		_sound.playEffect("lisfx003.wpk");
		for (me.p[9] = 0; me.p[9] < 6; me.p[9]++) {
			me.step();
			ACTOR_WAIT(50);
		}
		for (int i = 0; i < ARRAYSIZE(_state.globeCode); i++)
			_actors[me.p[1 + i]].draw = kInRoom;
		if (_state.storyPlace() == kStoryLighthouse)
			_lines.repeat(kSayGlobe, 15000, 30000);
		me.show(kOpen);
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClicked || !kCase.contains(_mouse));
		for (int i = 0; i < ARRAYSIZE(_state.globeCode); i++)
			_actors[me.p[1 + i]].draw = kHidden;
		for (me.p[9] = 0; me.p[9] < 8; me.p[9]++) {
			me.step();
			ACTOR_WAIT(50);
		}
		_lines.stopRepeating(kSayGlobe);
	}
	ACTOR_END
}

// It opens after five right turns
void DetectiveBarbieEngine::actGlobe(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	_globeAt = 0;
	while (_globeAt < ARRAYSIZE(_state.globeCode))
		ACTOR_WAIT(50);
	_sound.playEffect("lisfx006.wpk");
	if (_state.step != 4)
		_sound.playEffect("lisfx005.wpk");
	do {
		ACTOR_WAIT(50);
	} while (me.step());
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Its number is its way. It lights up when it's pressed.
void DetectiveBarbieEngine::actGlobeButton(Actor &me) {
	ACTOR_BEGIN
	for (;;) {
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClicked || _globeAt >= ARRAYSIZE(_state.globeCode));
		_sound.playEffect("lisfx004.wpk");
		me.draw = kInRoom;
		ACTOR_WAIT(500);
		me.draw = kHidden;
		_globeAt = nextInOrder(_state.globeCode, ARRAYSIZE(_state.globeCode), _globeAt, me.number);
		ACTOR_WAIT(200);
	}
	ACTOR_END
}

// One sails by now and then
void DetectiveBarbieEngine::actShip(Actor &me) {
	enum { kShip = 137 };
	ACTOR_BEGIN
	ACTOR_WAIT(7000);
	for (;;) {
		me.show(kShip);
		me.draw = kInRoom;
		do {
			ACTOR_WAIT(60);
		} while (me.step());
		me.draw = kHidden;
		ACTOR_WAIT(30000 + _random.getRandomNumber(9999));
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actSpyglass(Actor &me) {
	ACTOR_BEGIN
	me.width = 73;
	me.height = 56;
	do {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
	} while (me.message != kClicked);
	leaveTo(kPlaceSpyglass, 0);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Down the stairs. p9 counts.
void DetectiveBarbieEngine::actLeaveLighthouse(Actor &me) {
	ACTOR_BEGIN
	me.show(walking(kFrontRight));
	for (me.p[9] = 0; me.p[9] < 27; me.p[9]++) {
		ACTOR_WAIT(40);
		me.step();
		me.x += me.p[9] < 7 ? 3 : 2;
		me.y += me.p[9] < 7 ? 3 : 8;
		if (me.p[9] >= 7)
			me.scale += 2;
	}
	leaveTo(kPlaceLighthouse, 1);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
