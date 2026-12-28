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

/** The honeymoon suite. */

void DetectiveBarbieEngine::enterHoneymoonSuite() {
	SpriteFile sprites;
	sprites.load("honymoon.s16");
	_room.loadFlat("honymoon");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	addOpenable(sprites, kOpenHoneymoonFront);
	addOpenable(sprites, kOpenHoneymoonWardrobe, 10);
	addOpenable(sprites, kOpenHoneymoonTable, 12);
	addOpenable(sprites, kOpenHoneymoonBed, 11);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 172, 289, 7, 80, kInRoom);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

} // End of namespace DetectiveBarbie
