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

/** The gazebo in the maze. */

void DetectiveBarbieEngine::enterGazebo() {
	SpriteFile sprites;
	sprites.load("gazebo.spr");
	_room.loadFlat("gazebo");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLoop, sprites, 430, 114, 500, 42, 0, 100);
	const int door = spawn(&DetectiveBarbieEngine::actGazeboDoor, sprites, 433, 370, 20, 0);
	spawn(&DetectiveBarbieEngine::actGazeboWeight, sprites, 438, 171, 200, 53);
	addHiddenTool(29, door);
	spawnClue(30);
	spawnClue(31);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus02.wav");
	if (_state.storyPlace() == kStoryGazebo)
		_lines.repeat(kSayGazebo, 15000, 30000);
	roomLoop();
}

// In the floor. p0 is 1 while it waits for the weight.
void DetectiveBarbieEngine::actGazeboDoor(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.gazeboOpen) {
		while (me.step()) {
		}
		ACTOR_WAIT_FOREVER;
	}
	me.id = kIdGazeboDoor;
	me.p[0] = 1;
	while (me.p[0])
		ACTOR_WAIT(50);
	_state.gazeboOpen = true;
	do {
		ACTOR_WAIT(80);
	} while (me.step());
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// The flower that hangs here needs the other one to pull it down
void DetectiveBarbieEngine::actGazeboWeight(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.gazeboOpen) {
		while (me.step()) {
		}
		ACTOR_WAIT_FOREVER;
	}
	do {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
	} while (me.message != kClickedWithTool || _toolInHand != kToolFlower);
	_toolInHand = -1;
	_state.setToolUsed(kToolFlower);
	openDoor(kIdGazeboDoor);
	do {
		ACTOR_WAIT(60);
	} while (me.step());
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
