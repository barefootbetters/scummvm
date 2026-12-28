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

/** The kitchen, with LeBeau. */

void DetectiveBarbieEngine::enterKitchen(int entrance) {
	SpriteFile sprites, lebeau;
	sprites.load("kitchen.s16");
	_room.loadFlat("kitchen");

	spawnFlatBarbie(entrance);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	const int cupboard = addOpenable(sprites, kOpenKitchenCupboard);
	const int drawer = addOpenable(sprites, kOpenKitchenDrawer);
	spawn(&DetectiveBarbieEngine::actKitchenHatch, sprites, 292, 189, 55, 66);
	add(&DetectiveBarbieEngine::actGlassLoop, _general, { 395, 122, 55, -1, 218, false }); // The next actor
	spawn(&DetectiveBarbieEngine::actRoomDoor, sprites, 126, 188, 500, 0, kIdBeachDoor, kPlaceBeach, 2, 2);
	spawn(&DetectiveBarbieEngine::actSwitch, sprites, 320, 79, 4, 110, 2);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 410, 321, 7, 152, kInRoom);
	addHiddenTool(41, drawer);
	addHiddenTool(42, cupboard);
	addOpenable(sprites, kOpenKitchenOven, 40);
	spawnClue(43);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 109, 345, 49, 155, kInRoom);
	// He's out while the story is about the kitchen
	if (_state.storyPlace() != kStoryKitchen) {
		lebeau.load("lebeau.s16");
		addPerson(lebeau, kPersonLeBeau, 185, 236, 7);
	}
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// A way up to the lobby. The next actor is what the glass shows of it. p1 is 1 when it's open,
// p2 is the last click it has seen, p3 counts frames, and p4 is when it shuts by itself.
void DetectiveBarbieEngine::actKitchenHatch(Actor &me) {
	enum { kOpening = 66, kClosing = 88, kStaysOpen = 5000, kLoopX = 395 };
	static const Common::Rect kHatch(379, 99, 420, 181);
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.ghost = true;
	for (;;) {
		me.show(me.p[1] ? kClosing : kOpening);
		me.p[2] = _clicks;
		me.p[4] = _now + kStaysOpen;
		while ((me.p[2] == _clicks || !kHatch.contains(_clickSpot)) && (!me.p[1] || _now <= (uint32)me.p[4])) {
			me.p[2] = _clicks;
			ACTOR_WAIT(1);
		}
		_sound.playEffect("kisfx005.wpk");
		me.p[1] ^= 1;
		if (me.p[1]) {
			_lines.say(kSayOpened, 2);
			while (me.step()) {
				if (other(me, 1).x < 400)
					other(me, 1).x++;
				ACTOR_WAIT(70);
			}
			_wayOpen = true;
		} else {
			while (_actors[_barbie].p[0])
				ACTOR_WAIT(1);
			_wayOpen = false;
			me.p[3] = 0;
			while (me.step()) {
				if (++me.p[3] > 14)
					other(me, 1).x--;
				ACTOR_WAIT(70);
			}
			other(me, 1).x = kLoopX;
		}
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLeaveByBeachDoor(Actor &me) {
	ACTOR_BEGIN
	me.show(standing(kAwayLeft));
	ACTOR_WAIT(50);
	openDoor(kIdBeachDoor);
	me.show(walking(kAway));
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
