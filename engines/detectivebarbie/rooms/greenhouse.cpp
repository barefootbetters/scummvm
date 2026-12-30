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

/** The greenhouse, with Molly. */

void DetectiveBarbieEngine::enterGreenhouse() {
	SpriteFile sprites, molly;
	sprites.load("greenhs.s16");
	molly.load("molly.s16");
	_room.loadFlat("greenhs");

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLoop, sprites, 116, 302, 100, 0);
	addOpenable(sprites, kOpenGreenhousePot, 35);
	spawnClue(36);
	spawn(&DetectiveBarbieEngine::actCrystalSpot, sprites, 241, 173, 1000, 35);
	addPerson(molly, kPersonMolly, 464, 334, 115);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 330, 406, 49, 91, kInRoom);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus02.wav");
	_sound.playAmbience("ghsfx001.wpk");
	roomLoop();
}

// The crystal goes in the window, and its light points to the maze. p0 counts frames.
void DetectiveBarbieEngine::actCrystalSpot(Actor &me) {
	enum { kLightUp = 22, kSpot = 15 };
	static const Common::Rect kWindow(31, 132, 191, 265);
	ACTOR_BEGIN
	if (_state.isToolUsed(kToolCrystal)) {
		for (me.p[0] = 0; me.p[0] < kLightUp * 2; me.p[0]++)
			me.step();
	} else {
		// There's nothing here to click yet, so it looks at where the tool is let go
		me.width = me.height = 640;
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(1);
		} while (me.message != kClickedWithTool || _toolInHand != kToolCrystal || !kWindow.contains(_mouse));
		_toolInHand = -1;
		_lines.say(kSayToolWorks);
		_state.setToolUsed(kToolCrystal);
		_state.addPostcard(kPostcardRainbow);
		_state.moveClue(_random, kSpot);
		_sound.playEffect("ghsfx003.wpk");
		me.draw = kInRoom;
		for (me.p[0] = 0; me.p[0] < kLightUp; me.p[0]++) {
			me.step();
			ACTOR_WAIT(40);
		}
		_lines.say(kSayLook);
		while (_photoWanted)
			ACTOR_WAIT(1);
		_photoX = me.x;
		_photoZ = 10000;
		_photoWanted = true;
	}
	me.draw = kInRoom;
	for (;;) {
		ACTOR_WAIT(100);
		me.step();
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
