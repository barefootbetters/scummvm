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

static const SolidBox kLiftDoorBox = { 1399, 1596, 300, 700, 725, 800 };

void DetectiveBarbieEngine::enterLobby(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 1121, 482, 486, 35 },   // The ballroom
		{ 426, 494, 432, 35 },
		{ 1906, 473, 539, 42 },
		{ 1601, 596, 136, 42 },   // The stairs
		{ 327, 506, 381, 29 },    // Outside
		{ 1496, 450, 680, 35 }    // The lift
	};
	static const SolidBox kBoxes[] = {
		{ 1255, 1380, 250, 545, 723, 1000 },
		{ 850, 1018, 250, 545, 723, 1000 },
		{ 1270, 1520, 360, 770, 170, 295 },
		{ 1954, 2100, 215, 760, 212, 1000 },
		{ 1624, 2000, 215, 760, 540, 1000 },
		{ 1690, 1900, 250, 750, 210, 250 },
		{ 675, 1365, 200, 800, 269, 395 },
		{ 435, 701, 200, 800, 152, 270 },
		{ 1610, 2000, 200, 800, 324, 500 }
	};
	SpriteFile sprites;
	sprites.load("lobby.s16");
	_room.load("lobby", 43, 157, 1100, 110);
	_room.setCamera(1.5, 600, 450);
	for (const SolidBox &box : kBoxes)
		_room.addBox(box);
	_room.addBox({ 0, 100000, 0, 100000, 0, 134 });

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLobbyLiftDoor, sprites, 1493, 408, 737);
	spawn(&DetectiveBarbieEngine::actLobbyLiftCar, sprites, 1494, 412, 744);
	spawn(&DetectiveBarbieEngine::actLobbyLiftDial, sprites, 1496, 253, 733);
	spawn(&DetectiveBarbieEngine::actLobbyLiftButton, sprites);
	const int loop = spawn(&DetectiveBarbieEngine::actLoop, sprites, 1124, 53, 732, 53);
	_actors[loop].scale = 276;
	_actors[loop].noDepth = true;
	spawn(&DetectiveBarbieEngine::actPictureHint, sprites);
	for (int i = 0; i < ARRAYSIZE(_state.pictureTiles); i++)
		spawn(&DetectiveBarbieEngine::actPictureTile, sprites);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);
	for (int spot = 19; spot <= 21; spot++)
		spawnClue(spot);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 413, 617, 645, 188);
	spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, 400, 595, 645, 190);
	spawn(&DetectiveBarbieEngine::actPictureClose, _general);
	spawn(&DetectiveBarbieEngine::actBell, _general, 650, 413);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
	_sound.stopAll();
}

// p0 is 0 when the door should be open. p7 is when it closes by itself.
void DetectiveBarbieEngine::actLobbyLiftDoor(Actor &me) {
	enum { kClosed = 0, kOpen = 13 };
	const Actor &barbie = _actors[_barbie];
	const bool inDoorway = barbie.x > 1399 && barbie.x < 1596 && barbie.z > 700 && barbie.z < 821;
	const bool inLift = barbie.x >= 1400 && barbie.x <= 1595 && barbie.z >= 821;

	ACTOR_BEGIN
	me.show(kClosed);
	me.id = kIdLiftDoor;
	me.scale = 295;
	me.draw = kInRoom;
	_room.addBox(kLiftDoorBox);
	if (barbie.x == 1496) {
		// She came down in it
		_room.removeBox(kLiftDoorBox);
		me.show(kOpen);
		me.p[0] = 0;
		ACTOR_WAIT(1000);
		while (inDoorway)
			ACTOR_WAIT(50);
		_sound.playEffect("losfx003.wpk");
		_room.addBox(kLiftDoorBox);
		while (me.step())
			ACTOR_WAIT(50);
	}

	do {
		me.p[0] = 1;
		me.show(kClosed);
		while (me.p[0])
			ACTOR_WAIT(50);
		if (_state.liftUpstairs) {
			_state.liftUpstairs = false;
			for (me.p[9] = 0; me.p[9] < 78; me.p[9]++) {
				other(me, 1).y += 3;
				ACTOR_WAIT(50);
			}
		}
		_sound.playEffect("losfx002.wpk");
		while (me.step())
			ACTOR_WAIT(50);
		_room.removeBox(kLiftDoorBox);
		me.p[7] = _now + 6000;
		while (!me.p[0] && _now < (uint32)me.p[7])
			ACTOR_WAIT(50);
		while (inDoorway)
			ACTOR_WAIT(50);
		me.show(kOpen);
		_sound.playEffect("losfx003.wpk");
		_room.addBox(kLiftDoorBox);
		while (me.step())
			ACTOR_WAIT(50);
	} while (!inLift);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actLobbyLiftCar(Actor &me) {
	enum { kTravel = 234 };
	ACTOR_BEGIN
	me.show(50);
	me.order = kFirst;
	me.scale = 288;
	me.id = kIdLiftCar;
	me.p[0] = me.y - kTravel;
	if (_state.liftUpstairs) {
		me.y -= kTravel;
		me.p[3] = 1;
	}
	for (;;) {
		me.draw = me.y == me.p[0] ? kHidden : kInRoom;
		if (me.p[3] && me.y == me.p[0] + kTravel) {
			me.p[3] = 0;
			_sound.playEffect("losfx001.wpk");
		}
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLobbyLiftDial(Actor &me) {
	ACTOR_BEGIN
	me.scale = 275;
	me.draw = kInRoom;
	me.noDepth = true;
	for (;;) {
		me.show(26);
		for (int n = (412 - other(me, -1).y) / 24; n > 0; n--)
			me.step();
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLobbyLiftButton(Actor &me) {
	ACTOR_BEGIN
	me.x = 1630;
	me.y = 380;
	me.width = 34;
	me.height = 48;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(30);
		if (me.message)
			other(me, -3).p[0] ^= 1;
	}
	ACTOR_END
}

// p1 is the time between frames, and p2 is a wait before the first
void DetectiveBarbieEngine::actLoop(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (!me.p[0])
		me.order = kFirst;
	if (!me.p[1])
		me.p[1] = 66;
	if (me.p[2])
		ACTOR_WAIT(me.p[2]);
	for (;;) {
		ACTOR_WAIT(me.p[1]);
		me.step();
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actPictureHint(Actor &me) {
	ACTOR_BEGIN
	me.x = 695;
	me.y = 391;
	me.z = 549;
	me.scale = 250;
	me.draw = kGlassOnly;
	me.noDepth = true;
	me.show(_state.pictureNumber * 2 + 167);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actPictureTile(Actor &me) {
	static const int kColumns[5] = { 549, 592, 635, 677, 720 };
	ACTOR_BEGIN
	me.order = kFirst;
	me.x = kColumns[me.number % 5];
	me.y = 301;
	me.z = 839;
	me.scale = 303;
	me.noDepth = !((me.number / 5 >= 3 && me.number % 5 == 0) || (me.number / 5 == 4 && me.number % 5 > 2));
	if (_state.pictureTiles[me.number] < 2) {
		me.draw = kInRoom;
		me.show(me.number * 2 + (_state.pictureTiles[me.number] ? 113 : 62));
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actPictureClose(Actor &me) {
	ACTOR_BEGIN
	me.x = 543;
	me.y = 351;
	me.width = 32;
	me.height = 46;
	me.z = 1000;
	do {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
	} while (me.message != kClicked);
	leaveTo(kPlaceClosePicture, 0);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actGlassMarker(Actor &me) {
	ACTOR_BEGIN
	me.order = kFirst;
	me.draw = kGlassOnly;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actBell(Actor &me) {
	ACTOR_BEGIN
	me.width = me.height = 2;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		if (me.message == kClicked)
			_sound.playEffect("fdsfx003.wpk");
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
