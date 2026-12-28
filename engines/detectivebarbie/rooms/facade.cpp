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

void DetectiveBarbieEngine::enterFacade(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 254, 671, 133, 29 },    // The boathouse
		{ 436, 588, 418, 42 },
		{ 330, 574, 527, 35 },    // The beach
		{ 1102, 552, 395, 32 },   // The lobby
		{ 1755, 601, 481, 35 },   // The greenhouse
		{ 1998, 629, 280, 38 },   // The maze
		{ 1799, 598, 511, 38 }
	};
	static const SolidBox kBoxes[] = {
		{ 361, 600, 300, 800, 555, 800 },
		{ 415, 1072, 300, 800, 210, 330 },
		{ 470, 600, 300, 800, 300, 670 },
		{ 1888, 1919, 300, 800, 100, 220 },
		{ 1482, 1695, 300, 800, 255, 800 },
		{ 1050, 1240, 300, 800, 143, 307 },
		{ 1145, 1350, 300, 800, 385, 800 },
		{ 2090, 2200, 300, 800, -20, 800 },
		{ 2002, 2200, 300, 800, 286, 800 },
		{ 0, 271, 500, 800, 264, 10000 },
		{ 1894, 2200, 300, 800, 390, 1000 },
		{ 1965, 2200, 300, 800, 309, 1000 },
		{ 1024, 1102, 300, 800, 116, 170 },
		{ 0, 100000, 0, 100000, 0, 40 }
	};
	static const struct {
		int x, y, z, frame, hint;
	} kMarkers[] = {
		{ 855, 683, -6, 75, 2 }, { 770, 683, -6, 77, 4 }, { 1645, 683, -6, 79, 20 }, { 181, 686, -6, 81, 7 },
		{ 695, 732, -6, 83, 3 }, { 1040, 719, -6, 85, 5 }, { 169, 673, -6, 87, 6 }
	};
	SpriteFile sprites, suspect;
	sprites.load("facade.s16");
	_room.load("facade", 52, 252, 700, 50);
	_room.setCamera(0.5, 480, 360);
	for (const SolidBox &box : kBoxes)
		_room.addBox(box);
	_stepUp = 20;

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 298, 178, 100, 26, 414, true }, 0, 80);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 1241, 295, 199, 10, 479, true }, 0, 50);
	add(&DetectiveBarbieEngine::actRoomDoor, sprites, { 1086, 526, 60, 0, 346, false }, kIdFrontDoor, kPlaceLobby, 4);
	add(&DetectiveBarbieEngine::actLoop, sprites, { 307, 768, -6, 23, 256, true }, 1, 10000).order = kLast;
	spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, 14);
	spawnClue(13);
	spawnClue(15);
	for (const auto &m : kMarkers)
		spawn(&DetectiveBarbieEngine::actGlassMarker, sprites, m.x, m.y, m.z, m.frame, m.hint);
	if (_state.storyPlace() == 13) {
		suspect.load("suspect.s16");
		add(&DetectiveBarbieEngine::actRunaway, suspect, { 397, 812, 0, 19, 109, false }, 0, 1);
	}
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	_sound.playAmbience("fasfx001.wpk");
	roomLoop();
}

// Down the path to the maze
void DetectiveBarbieEngine::actLeaveForMaze(Actor &me) {
	enum { kWalkRight = 88 };
	ACTOR_BEGIN
	if (me.p[8] == kFront) {
		me.show(32);
		ACTOR_WAIT(50);
	} else if (me.p[8] == kAwayLeft || me.p[8] == kAway) {
		if (me.p[8] == kAwayLeft) {
			me.show(23);
			ACTOR_WAIT(50);
		}
		me.show(26);
		ACTOR_WAIT(50);
	}
	me.show(kWalkRight);
	for (me.p[9] = 0; me.p[9] < 25; me.p[9]++) {
		me.step();
		me.x += 4;
		if (me.y > 618)
			me.y--;
		if (me.z < 285)
			me.z += 2;
		ACTOR_WAIT(50);
	}
	leaveTo(kPlaceMaze, 0);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
