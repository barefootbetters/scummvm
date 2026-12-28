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
	enum { kDoor = 0, kWeight = 53 };
	SpriteFile sprites;
	sprites.load("gazebo.spr");
	_room.loadFlat("gazebo");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLoop, sprites, 430, 114, 500, 42, 0, 100);
	const int door = spawn(&DetectiveBarbieEngine::actStill, sprites, 433, 370, 20, kDoor, kInRoom);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 438, 171, 200, kWeight, kInRoom);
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

} // End of namespace DetectiveBarbie
