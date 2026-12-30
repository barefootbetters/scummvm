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

/** The study, where the case starts. */

void DetectiveBarbieEngine::enterStudy() {
	enum { kPicture = 381 };
	SpriteFile sprites;
	sprites.load("study.spr");
	_room.loadFlat("study");
	pastePhotos();

	spawnFlatBarbie();
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actLoop, sprites, 359, 342, 10, 14);
	spawn(&DetectiveBarbieEngine::actStill, sprites, 495, 388, 11, 0, kInRoom);
	addOpenable(sprites, kOpenStudyCloth, 0);
	spawn(&DetectiveBarbieEngine::actBadgeButton, _general);
	const int curtain = addOpenable(sprites, kOpenStudyCurtain);
	if (!_state.step) {
		spawn(&DetectiveBarbieEngine::actFirstTool, _general, 280, 248, 309, GameState::firstTool(_state.places[1]) * 2 + 367);
		spawn(&DetectiveBarbieEngine::actFirstPicture, _general, 344, 260, 308, kPicture, curtain);
	}
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus03.wav");
	roomLoop();
}

// The plaque below the badge's picture, behind the curtain, which is the actor after it. The click doesn't
// close the curtain.
void DetectiveBarbieEngine::actBadgeButton(Actor &me) {
	static const Common::Rect kPlaque(371, 225, 394, 234);
	ACTOR_BEGIN
	for (;;) {
		me.p[0] = _clicks;
		while (me.p[0] == _clicks || !kPlaque.contains(_clickSpot) || other(me, 1).p[1] || other(me, 1).p[2] == _clicks) {
			me.p[0] = _clicks;
			ACTOR_WAIT(1);
		}
		other(me, 1).p[2] = _clicks;
		_lines.clear();
		_sound.playEffect("lasfx001.wpk");
		_photoFrameWanted = kPhotoBadge;
	}
	ACTOR_END
}

// It's behind the curtain with the first tool, which is the actor before it. p0 is the curtain, p1 is how
// it looks closed, and p2 is its marker.
void DetectiveBarbieEngine::actFirstPicture(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.p[1] = _actors[me.p[0]].pos;
	me.p[2] = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, 280, 248, _actors[me.p[0]].z - 1);
	while (_actors[me.p[0]].pos == me.p[1])
		ACTOR_WAIT(50);
	kill(_actors[me.p[2]]);
	_sound.playEffect("gensel2.wav");
	_state.startCase();
	_lines.say(kSayToolFound);
	_lines.say(kSayLook);
	_photoX = 320;
	_photoZ = 10000;
	_photoWanted = true;
	ACTOR_WAIT(2000);
	me.z = 10;
	while (me.x != 580 || me.y != 440) {
		ACTOR_WAIT(50);
		flyTo(me, 580, 440, 10, 10);
	}
	other(me, -1).p[0] = 0;
	ACTOR_END
}

void DetectiveBarbieEngine::actFirstTool(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.scale = 160;
	me.p[0] = 1;
	while (me.p[0])
		ACTOR_WAIT(50);
	me.z = 10;
	while (me.x != 580 || me.y != 440) {
		ACTOR_WAIT(50);
		flyTo(me, 580, 440, 10, 10);
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
