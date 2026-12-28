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


#include "common/file.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

/** The people Barbie talks to. */

/** Positions in the professor's and Zach's sprites. */
enum {
	kMouths = 0,
	kBlink = 11,
	kStill = 14,
	kMove = 17
};

static const struct Person {
	Suspect who;
	const char *talk;          ///< Its recordings start with this, then 1 or 2
	char lips;                 ///< And its lip sync ends with this
	int recording;             ///< The first of two in the Crime Computer
	int bigMove;
	int scale;
	Common::Rect spot;
	short smallTalk[15];       ///< For each place in the story
} kPeople[] = {
	{
		kProfessor, "pcs", 'p', 6, 40, 220, Common::Rect(945, 297, 1064, 509),
		{ 554, 554, 544, 539, 569, 586, 564, 582, 559, 577, 574, 549, 596, 606, 601 }
	}, {
		kZach, "zcs", 'z', 8, 65, 187, Common::Rect(109, 371, 218, 719),
		{ 556, 556, 546, 541, 571, 588, 566, 584, 561, 579, 575, 551, 1020, 608, 603 }
	}
};

void DetectiveBarbieEngine::addPerson(const SpriteFile &sprites, PersonNumber number, int x, int y, int z) {
	spawn(&DetectiveBarbieEngine::actPerson, sprites, x, y, z, -1, 0, number);
	spawn(&DetectiveBarbieEngine::actBlink, sprites, x, y, z, kBlink);
	spawn(&DetectiveBarbieEngine::actTalkerMouth, sprites, x, y, z, kMouths, kLipsTalker);
}

void DetectiveBarbieEngine::fidget(Actor &me) {
	const Person &person = kPeople[me.p[1]];
	const bool calm = _place == kPlaceLibrary && (_state.scene < 2 || _state.scene == kScenePortrait || _state.scene == kSceneThief);
	if (!me.p[0] && chance(70)) {
		me.p[0] = 1;
		me.show(!calm && chance(2) ? person.bigMove : kMove);
	} else if (me.p[0] && !me.step()) {
		me.p[0] = 0;
		me.show(kStill);
	}
}

// Someone who moves now and then until clicked. p0 is 1 while moving, and p1 is who.
void DetectiveBarbieEngine::actPerson(Actor &me) {
	const Person &person = kPeople[me.p[1]];
	ACTOR_BEGIN
	me.id = kIdTalker;
	me.show(kStill);
	me.draw = kInRoom;
	me.noDepth = true;
	me.scale = person.scale;
	if (person.who == kProfessor)
		_room.addBox({ me.x - 50, me.x + 50, 200, 700, 180, 236 });
	other(me, 1).p[1] = me.pos;
	if (!_sceneSpeech.empty())
		ACTOR_CALL(actSceneSpeech);
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		if (me.message == kClicked && !_controlsOff && !_walkingOut) {
			// On the person, not just near
			if (person.spot.contains(_room.toRoom(_mouse.x, _mouse.y))) {
				if (_state.lastSuspect == person.who || _state.talks[person.who] >= 2)
					ACTOR_CALL(actSmallTalk);
				else
					ACTOR_CALL(actConversation);
			}
		} else {
			fidget(me);
		}
	}
	ACTOR_END
}

// A scene's recording. The scenes' own actors turn the controls on again, except in two.
void DetectiveBarbieEngine::actSceneSpeech(Actor &me) {
	ACTOR_BEGIN
	ACTOR_WAIT(1000);
	_sceneLength = _sound.playSpeech(_sceneSpeech.c_str());
	_sceneSpeech.clear();
	_talkStart = _now;
	while (_now - _talkStart < (uint32)_sceneLength) {
		fidget(me);
		ACTOR_WAIT(50);
	}
	if (_state.scene == 0 || _state.scene == kScenePortrait)
		_controlsOff = false;
	while (_controlsOff)
		ACTOR_WAIT(50);
	_talkStart = 0;
	_lines.resume(_now);
	ACTOR_END
}

// A suspect has two of these, one after the other
void DetectiveBarbieEngine::actConversation(Actor &me) {
	const Person &person = kPeople[me.p[1]];
	int &talks = _state.talks[person.who];
	ACTOR_BEGIN
	_controlsOff = true;
	_conversation = true;
	_lines.pause();
	me.p[2] = talks + 1;
	_state.addSuspect(person.recording + talks);
	talks++;
	_state.lastSuspect = person.who;
	_lips[kLipsTalker].load(Common::Path(Common::String::format("%s%d%c.lip", person.talk, me.p[2], person.lips)));
	_lips[kLipsBarbie].load(Common::Path(Common::String::format("%s%db.lip", person.talk, me.p[2])));
	me.show(kStill);
	me.p[0] = 0;
	spawn(&DetectiveBarbieEngine::actBarbieMouth, _general);
	ACTOR_WAIT(500);

	me.p[7] = 300 + _sound.playSpeech(Common::String::format("%s%d.wpk", person.talk, me.p[2]).c_str());
	_talkStart = _now;
	while (_now - _talkStart < (uint32)me.p[7]) {
		fidget(me);
		ACTOR_WAIT(40);
	}
	_controlsOff = false;
	_talkStart = 0;
	ACTOR_WAIT(200);
	_conversation = false;
	_lines.resume(_now);
	ACTOR_END
}

// Where to look next. The culprit always gets it wrong.
void DetectiveBarbieEngine::actSmallTalk(Actor &me) {
	const Person &person = kPeople[me.p[1]];
	enum { kAnyHut = 15 };
	ACTOR_BEGIN
	{
		int place = _state.storyPlace();
		if (_state.culprit == person.who) {
			do {
				place = _random.getRandomNumber(kAnyHut);
			} while (place == _state.storyPlace());
		}
		if (place == kAnyHut)
			place = chance(2) ? 9 : 4;
		me.p[2] = person.smallTalk[place];
		const Common::Path lips(Common::String::format("bd2x%d.lip", me.p[2]));
		_lips[kLipsTalker].clear();
		if (Common::File::exists(lips))
			_lips[kLipsTalker].load(lips);
		_lips[kLipsBarbie].clear();
	}
	ACTOR_WAIT(500);
	_lines.pause();
	me.p[7] = 300 + _sound.playSpeech(Common::String::format("bd2x%d.wpk", me.p[2]).c_str());
	_talkStart = _now;
	while (_now - _talkStart < (uint32)me.p[7]) {
		fidget(me);
		ACTOR_WAIT(40);
	}
	_talkStart = 0;
	_lines.resume(_now);
	ACTOR_END
}

// Eyes shut for a moment. p1 is the frame where they fit.
void DetectiveBarbieEngine::actBlink(Actor &me) {
	ACTOR_BEGIN
	me.scale = other(me, -1).scale;
	me.noDepth = other(me, -1).noDepth;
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

// p0 is whose lips, and p1 is the first of its mouths
void DetectiveBarbieEngine::actTalkerMouth(Actor &me) {
	ACTOR_BEGIN
	me.scale = other(me, -2).scale;
	me.noDepth = other(me, -2).noDepth;
	me.p[1] = me.pos;
	for (;;) {
		{
			const int mouth = _lips[me.p[0]].mouth(_talkStart, _now);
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
		const Actor *talker = _conversation ? findActor(kIdTalker) : nullptr;
		const bool toTheRight = !talker || barbie.x < talker->x;
		me.p[1] = toTheRight ? 574 : 585;
		me.p[2] = toTheRight ? 2 : 3;
	}
	while (_talkStart) {
		{
			const int mouth = _lips[kLipsBarbie].mouth(_talkStart, _now);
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
