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

/** The attic, over the library. */

void DetectiveBarbieEngine::enterAttic(int entrance) {
	SpriteFile sprites;
	sprites.load("attic.s16");
	_room.loadFlat("attic");

	spawnFlatBarbie(entrance);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLoop, sprites, 585, 235, 100, 40);
	spawn(&DetectiveBarbieEngine::actSwitch, sprites, 228, 379, 6, 73, 1);
	const int closet = addOpenable(sprites, kOpenAtticCloset);
	_actors[closet].ghost = true;
	spawn(&DetectiveBarbieEngine::actAtticDoor, sprites, 126, 250, 150, 0);
	add(&DetectiveBarbieEngine::actGlassLoop, _general, { 101, 212, 99, -1, 143, false }); // The next actor
	addOpenable(sprites, kOpenAtticTrunk, 38);
	addOpenable(sprites, kOpenAtticCupboard, 37);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 440, 380, 7, 175, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 82, 251, 101, 178, kInRoom);
	spawn(&DetectiveBarbieEngine::actAtticWindow, sprites, 243, 204, 500, 135);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 222, 381, 140, 181, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 420, 438, 42, 184, kInRoom);
	spawnClue(39);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// A way down to the front of the hotel, behind the closet door. The next actor is what the
// glass shows of it. p1 is 1 when it's open, and p2 is the last click it has seen.
void DetectiveBarbieEngine::actAtticDoor(Actor &me) {
	enum { kOpening = 0, kClosing = 10 };
	static const Common::Rect kDoor(88, 188, 125, 323);
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.ghost = true;
	for (;;) {
		me.show(me.p[1] ? kClosing : kOpening);
		me.p[2] = _clicks;
		while (me.p[2] == _clicks || !kDoor.contains(_clickSpot)) {
			me.p[2] = _clicks;
			ACTOR_WAIT(1);
		}
		me.p[1] ^= 1;
		me.ghost = !me.p[1];
		if (me.p[1]) {
			_lines.say(kSayOpened, 1);
			other(me, 1).draw = kHidden;
			while (me.step())
				ACTOR_WAIT(70);
			_wayOpen = true;
		} else {
			_wayOpen = false;
			while (_actors[_barbie].p[0])
				ACTOR_WAIT(1);
			while (me.step())
				ACTOR_WAIT(70);
			other(me, 1).draw = kGlassOnly;
		}
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actAtticWindow(Actor &me) {
	ACTOR_BEGIN
	me.id = kIdAtticWindow;
	me.draw = kInRoom;
	me.p[0] = 1;
	while (me.p[0])
		ACTOR_WAIT(50);
	_sound.playEffect("atsfx003.wpk");
	for (;;) {
		me.step();
		ACTOR_WAIT(60);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLookOutside(Actor &me) {
	ACTOR_BEGIN
	openDoor(kIdAtticWindow);
	me.show(standing(kAway));
	ACTOR_WAIT(1500);
	leaveTo(kPlaceAtticWindow, 0);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Down the stairs. p9 counts.
void DetectiveBarbieEngine::actLeaveForLibrary(Actor &me) {
	ACTOR_BEGIN
	me.show(walking(kRight));
	for (me.p[9] = 0; me.p[9] < 12; me.p[9]++) {
		ACTOR_WAIT(60);
		me.step();
		me.x += 8;
		me.y += 6;
	}
	leaveTo(kPlaceLibrary, 1);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
