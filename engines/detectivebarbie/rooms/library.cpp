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

/** Positions in prof.s16. */
enum {
	kProfessorMouths = 0,
	kProfessorBlink = 11,
	kProfessorStill = 14,
	kProfessorMove = 17,
	kProfessorBigMove = 40
};

static const Common::Rect kProfessorSpot(945, 297, 1064, 509);

void DetectiveBarbieEngine::enterLibrary(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 114, 482, 164, 29 },    // The landing
		{ 1143, 466, 290, 35 },
		{ 1242, 465, 293, 42 },   // The balcony
		{ 785, 472, 214, 32 }
	};
	SpriteFile sprites, professor;
	sprites.load("library.s16");
	professor.load("prof.s16");
	_room.load("library", 75, 250, 500, 182);
	_room.setCamera(0.55, 600, 450);
	_room.addBox({ 1294, 1400, 250, 700, -20, 240 });
	_room.addBox({ 530, 824, 300, 700, 364, 1000 });
	_room.addBox({ 872, 1244, 300, 700, -50, 75 });
	_room.addBox({ 0, 80, 300, 700, 172, 500 });
	_room.addBox({ 0, 330, 200, 700, 428, 500 });
	_room.addBox({ 1200, 2000, 200, 700, 360, 1000 });
	_room.addBox({ 0, 100000, 0, 100000, 0, 100 });

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	const int marker = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, 1367, 353, 356);
	_actors[marker].scale = 252;
	spawn(&DetectiveBarbieEngine::actSecretDoor, sprites, 1313, 389, 220);
	spawn(&DetectiveBarbieEngine::actProfessor, professor, 1013, 468, 236);
	spawn(&DetectiveBarbieEngine::actBlink, professor, 1013, 468, 236, kProfessorBlink);
	spawn(&DetectiveBarbieEngine::actTalkerMouth, professor, 1013, 468, 236, kProfessorMouths);
	for (int spot = 2; spot <= 4; spot++)
		spawnClue(spot);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
	_sound.stopAll();
}

void DetectiveBarbieEngine::actGlassLoop(Actor &me) {
	ACTOR_BEGIN
	me.show(563);
	me.draw = kGlassOnly;
	for (;;) {
		ACTOR_WAIT(70);
		me.step();
	}
	ACTOR_END
}

// It opens later in the story
void DetectiveBarbieEngine::actSecretDoor(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.noDepth = true;
	me.order = kFirst;
	me.scale = 215;
	me.show(12);
	_room.addBox({ 1234, 1300, 250, 700, -20, 420 });
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// The professor moves now and then until clicked. p0 is 1 while moving.
void DetectiveBarbieEngine::actProfessor(Actor &me) {
	ACTOR_BEGIN
	me.id = kIdTalker;
	me.show(kProfessorStill);
	me.draw = kInRoom;
	me.noDepth = true;
	me.scale = 220;
	_room.addBox({ me.x - 50, me.x + 50, 200, 700, 180, 236 });
	other(me, 1).p[1] = me.pos;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		if (me.message == kClicked) {
			// On the professor, not just near
			if (kProfessorSpot.contains(_room.toRoom(_mouse.x, _mouse.y)))
				ACTOR_CALL(actProfessorTalk);
		} else if (!me.p[0] && chance(70)) {
			me.p[0] = 1;
			me.show(chance(2) ? kProfessorBigMove : kProfessorMove);
		} else if (me.p[0] && !me.step()) {
			me.p[0] = 0;
			me.show(kProfessorStill);
		}
	}
	ACTOR_END
}

// Two conversations, one after the other. The original has small talk
// after those, and it depends on the story.
void DetectiveBarbieEngine::actProfessorTalk(Actor &me) {
	const bool first = _state.professorTalks == 0;
	ACTOR_BEGIN
	_controlsOff = true;
	_talkerLips.load(first ? "pcs1p.lip" : "pcs2p.lip");
	_barbieLips.load(first ? "pcs1b.lip" : "pcs2b.lip");
	me.show(kProfessorStill);
	me.p[0] = 0;
	spawn(&DetectiveBarbieEngine::actBarbieMouth, _general);
	ACTOR_WAIT(500);

	me.p[7] = _now + 300 + _sound.playSpeech(first ? "pcs1.wpk" : "pcs2.wpk");
	_talkStart = _now;
	while (_now < (uint32)me.p[7]) {
		if (!me.p[0] && chance(70)) {
			me.p[0] = 1;
			me.show(chance(2) ? kProfessorBigMove : kProfessorMove);
		} else if (me.p[0] && !me.step()) {
			me.p[0] = 0;
			me.show(kProfessorStill);
		}
		ACTOR_WAIT(40);
	}
	_state.professorTalks++;
	_controlsOff = false;
	_talkStart = 0;
	me.message = kNoMessage;
	ACTOR_WAIT(200);
	ACTOR_END
}

// Eyes shut for a moment. p1 is the frame where they fit.
void DetectiveBarbieEngine::actBlink(Actor &me) {
	ACTOR_BEGIN
	me.scale = other(me, -1).scale;
	me.noDepth = true;
	for (;;) {
		ACTOR_WAIT(2000 + _random.getRandomNumber(2499));
		if (other(me, -1).pos != me.p[1])
			continue;
		me.draw = kInRoom;
		ACTOR_WAIT(100);
		me.draw = kHidden;
	}
	ACTOR_END
}

// One of five mouths, or -1 when there's nothing to show
static int mouthNow(const LipSync &lips, uint32 start, uint32 now) {
	if (!start || lips.empty())
		return -1;
	const uint32 at = (now - start) / lips.msPerStep;
	if (at < 1 || at >= lips.open.size())
		return -1;
	const int mouth = lips.open[at] * 5 / 100;
	return mouth < 5 ? mouth : 4;
}

void DetectiveBarbieEngine::actTalkerMouth(Actor &me) {
	ACTOR_BEGIN
	me.scale = other(me, -2).scale;
	me.noDepth = true;
	me.p[1] = me.pos;
	for (;;) {
		{
			const int mouth = mouthNow(_talkerLips, _talkStart, _now);
			me.draw = mouth < 0 ? kHidden : kInRoom;
			if (mouth >= 0)
				me.show(me.p[1] + mouth * 2);
		}
		ACTOR_WAIT(30);
	}
	ACTOR_END
}

// p1 is the first of her mouths in gen.s16, and p2 is how far apart they are
void DetectiveBarbieEngine::actBarbieMouth(Actor &me) {
	const Actor &barbie = _actors[_barbie];
	ACTOR_BEGIN
	while (!_talkStart)
		ACTOR_WAIT(1);
	{
		const Actor *talker = findActor(kIdTalker);
		const bool onTheRight = talker && barbie.x < talker->x;
		me.p[1] = onTheRight ? 574 : 585;
		me.p[2] = onTheRight ? 2 : 3;
	}
	while (_talkStart) {
		{
			const int mouth = mouthNow(_barbieLips, _talkStart, _now);
			me.draw = mouth < 0 ? kHidden : kInRoom;
			if (mouth >= 0) {
				me.x = barbie.x;
				me.y = barbie.y;
				me.z = barbie.z;
				me.scale = MIN(256, barbie.scale);
				me.show(me.p[1] + mouth * me.p[2]);
			}
		}
		ACTOR_WAIT(30);
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
