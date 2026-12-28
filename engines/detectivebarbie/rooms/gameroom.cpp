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

/** The game room, with Harry. */

void DetectiveBarbieEngine::enterGameRoom(int entrance) {
	SpriteFile sprites, harry;
	sprites.load("gameroom.s16");
	harry.load("harry.s16");
	_room.loadFlat("gameroom");

	spawnFlatBarbie(entrance);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 175, 334, 150, 0, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 554, 343, 150, 3, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 560, 303, 50, 6, kInRoom);
	spawn(&DetectiveBarbieEngine::actSwitch, sprites, 475, 442, 6, 53, 0, 1);
	spawn(&DetectiveBarbieEngine::actGearBox, sprites, 67, 360, 20, 34);
	addOpenable(sprites, _state.gameRoomStage ? kOpenGameRoomBoxAgain : kOpenGameRoomBox);
	spawn(&DetectiveBarbieEngine::actGameRoomDoor, sprites, 247, 259, 600, 70);
	spawn(&DetectiveBarbieEngine::actGearWheel, sprites, 90, 286, 30, 81);
	for (int spot = 26; spot <= 28; spot++)
		spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, spot);
	addPerson(harry, kPersonHarry, 409, 248, 115);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// The launcher needs its gear. The next actor is the lid over it.
void DetectiveBarbieEngine::actGearBox(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (!_state.gameRoomStage) {
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClickedWithTool || other(me, 1).p[1] || _toolInHand != kToolGear);
		_sound.playEffect("gasfx002.wpk");
		_toolInHand = -1;
		_lines.say(kSayToolWorks);
		_state.gameRoomStage = 1;
		_state.setToolUsed(kToolGear);
		other(me, 1).wake = _now + 1500;
	}
	for (;;) {
		me.step();
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

// It opens to the maze once she has played with the launcher
void DetectiveBarbieEngine::actGameRoomDoor(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.gameRoomStage < 2) {
		me.ghost = true;
		add(&DetectiveBarbieEngine::actGlassLoop, _general, { 344, 235, 115, -1, 172, false });
	} else if (_state.gameRoomStage == 2) {
		_sound.playEffect("gasfx003.wpk");
		ACTOR_WAIT(1000);
		_lines.say(kSayOpened, 6);
		_state.gameRoomStage = 3;
		_wayOpen = true;
		do {
			ACTOR_WAIT(50);
		} while (me.step());
	} else {
		_wayOpen = true;
		while (me.step()) {
		}
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actGearWheel(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	while (!_state.gameRoomStage)
		ACTOR_WAIT(50);
	for (;;) {
		ACTOR_WAIT(100);
		me.step();
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
