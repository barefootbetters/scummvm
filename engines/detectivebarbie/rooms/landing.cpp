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

#include "common/file.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

static const SolidBox kLiftBox = { 2500, 2705, 230, 600, 0, 293 };

void DetectiveBarbieEngine::enterLanding(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 1325, 415, 404, 35 },   // The library
		{ 529, 413, 418, 35 },    // The game room
		{ 135, 416, 393, 26 },    // The ballroom
		{ 2303, 416, 393, 38 },   // The stairs
		{ 2574, 448, 169, 38 }    // The lift
	};
	SpriteFile sprites;
	sprites.load("landing.spr");
	_room.load("landing", 63, 245, 500, 175);
	_room.setCamera(2.5, 600, 450);
	pastePicture("picture2.spr", 668, 244, 782, 327);
	pastePicture("picture3.spr", 1073, 245, 1180, 326);
	pastePicture("picture4.spr", 1641, 246, 1751, 327);
	_room.addBox({ 0, 2600, 250, 550, 480, 600 });
	_room.addBox({ 2705, 2800, 230, 600, 0, 300 });
	_room.addBox({ 555, 745, 150, 650, 423, 600 });

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	int door = spawn(&DetectiveBarbieEngine::actRoomDoor, sprites, 1324, 380, 487, 30, kIdStudyDoor, kPlaceLibrary, 0, 3);
	_actors[door].scale = 355;
	door = spawn(&DetectiveBarbieEngine::actRoomDoor, sprites, 524, 379, 494, 12, kIdGamesDoor, kPlaceGameRoom, 0, 2);
	_actors[door].scale = 361;
	spawn(&DetectiveBarbieEngine::actLandingLiftDoor, sprites, 2631, 428, 140);
	spawn(&DetectiveBarbieEngine::actLandingLiftCar, sprites, 2631, 430, 139);
	spawn(&DetectiveBarbieEngine::actLandingLiftDial, sprites, 2624, 184, 188);
	spawn(&DetectiveBarbieEngine::actLandingLiftButton, sprites);
	spawn(&DetectiveBarbieEngine::actLandingLiftFront, sprites);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
	_sound.stopAll();
}

// The player's own pictures hang here. Without any, the game brings its own.
void DetectiveBarbieEngine::pastePicture(const char *name, int x1, int y1, int x2, int y2) {
	Common::File f;
	if (!f.open(name))
		return;
	const int w = f.readUint32LE(), h = f.readUint32LE();
	if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || f.size() < 8 + (int64)w * h * 3)
		return;
	Bytes rgb;
	rgb.resize(w * h * 3);
	f.read(&rgb[0], rgb.size());
	Graphics::Surface &picture = _room.picture();
	for (int y = y1; y < y2; y++) {
		for (int x = x1; x < x2; x++) {
			const byte *c = &rgb[((y - y1) * h / (y2 - y1) * w + (x - x1) * w / (x2 - x1)) * 3];
			picture.setPixel(x, y, picture.format.RGBToColor(c[0], c[1], c[2]));
		}
	}
}

// p1 and p2 are where it goes, and p3 is the number of its creak
void DetectiveBarbieEngine::actRoomDoor(Actor &me) {
	ACTOR_BEGIN
	me.id = me.p[0];
	me.p[0] = 1;
	me.draw = kInRoom;
	me.order = kFirst;
	while (me.p[0])
		ACTOR_WAIT(10);
	_sound.playEffect(me.p[3] == 3 ? "creak3.wpk" : "creak2.wpk");
	ACTOR_WAIT(100);
	while (me.step())
		ACTOR_WAIT(50);
	leaveTo(me.p[1], me.p[2]);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actLandingLiftDoor(Actor &me) {
	enum { kClosed = 43, kOpen = 56 };
	const Actor &barbie = _actors[_barbie];
	const bool inLift = barbie.x > 2556 && barbie.z > 189;
	const bool inDoorway = barbie.x > 2480 && !inLift;

	ACTOR_BEGIN
	me.id = kIdLiftDoor;
	me.scale = 170;
	me.draw = kInRoom;
	_room.addBox(kLiftBox);
	if (barbie.x > 2540) {
		// She came up in it
		_room.removeBox(kLiftBox);
		me.p[0] = 0;
		me.show(kOpen);
		ACTOR_WAIT(1000);
		while (barbie.x > 2480)
			ACTOR_WAIT(50);
		_sound.playEffect("losfx003.wpk");
		_room.addBox(kLiftBox);
		while (me.step())
			ACTOR_WAIT(50);
	}

	do {
		me.p[0] = 1;
		me.order = kFirst;
		me.show(kClosed);
		while (me.p[0])
			ACTOR_WAIT(50);
		if (!_state.liftUpstairs) {
			_state.liftUpstairs = true;
			for (me.p[9] = 0; me.p[9] < 78; me.p[9]++) {
				other(me, 1).y -= 3;
				ACTOR_WAIT(50);
			}
			_sound.playEffect("losfx001.wpk");
		}
		_sound.playEffect("losfx002.wpk");
		while (me.step())
			ACTOR_WAIT(50);
		_room.removeBox(kLiftBox);
		me.p[7] = _now + 6000;
		while (!me.p[0] && _now < (uint32)me.p[7])
			ACTOR_WAIT(50);
		while (inDoorway)
			ACTOR_WAIT(50);
		me.show(kOpen);
		_room.addBox(kLiftBox);
		_sound.playEffect("losfx003.wpk");
		if (inLift) {
			me.order = kByDepth;
			other(me, 4).draw = kHidden;
		}
		while (me.step())
			ACTOR_WAIT(50);
	} while (!inLift);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actLandingLiftCar(Actor &me) {
	enum { kTravel = 234 };
	ACTOR_BEGIN
	me.show(40);
	me.order = kFirst;
	me.scale = 170;
	me.id = kIdLiftCar;
	me.p[1] = me.y;
	me.p[0] = me.y + kTravel;
	if (!_state.liftUpstairs)
		me.y += kTravel;
	for (;;) {
		me.draw = me.y == me.p[0] ? kHidden : kInRoom;
		if (me.y != me.p[0])
			other(me, 3).draw = me.y == me.p[1] ? kHidden : kInRoom;
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLandingLiftDial(Actor &me) {
	ACTOR_BEGIN
	me.scale = 256;
	me.draw = kInRoom;
	me.noDepth = true;
	for (;;) {
		me.show(0);
		for (int n = 9 - (other(me, -1).y - 430) / 24; n > 0; n--)
			me.step();
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLandingLiftButton(Actor &me) {
	ACTOR_BEGIN
	me.x = 2772;
	me.y = 365;
	me.width = 20;
	me.height = 50;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(30);
		if (me.message)
			other(me, -3).p[0] ^= 1;
	}
	ACTOR_END
}

// The floor below, that hides the car on its way
void DetectiveBarbieEngine::actLandingLiftFront(Actor &me) {
	ACTOR_BEGIN
	me.show(69);
	me.x = 2635;
	me.y = 576;
	me.z = 160;
	me.scale = 176;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
