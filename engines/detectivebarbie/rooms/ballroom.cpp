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

void DetectiveBarbieEngine::enterBallroom(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 1132, 627, 49, 35 },
		{ 2025, 532, 439, 38 },   // The lobby
		{ 299, 503, 722, 32 },    // The kitchen
		{ 411, 591, 145, 29 },    // The landing
		{ 1472, 498, 785, 35 }    // The game room
	};
	SpriteFile sprites;
	sprites.load("ballroom.spr");
	_room.load("ballroom", 43, 157, 1100, 75);
	_room.setCamera(0.5, 600, 450);
	_room.addBox({ 0, 187, 344, 669, 270, 984 });
	_room.addBox({ 760, 1144, 388, 560, 850, 1000 });
	_room.addBox({ 1680, 1720, 200, 700, 732, 1000 });
	_room.addBox({ 0, 100000, 0, 100000, 0, 43 });
	_tuneAt = -1;

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actRoomDoor, sprites, 297, 468, 295, 34, kIdKitchenDoor, kPlaceKitchen, 0, 1);
	add(&DetectiveBarbieEngine::actRoomDoor, sprites, { 1475, 429, 498, 24, 330, false }, kIdGameRoomDoor, kPlaceGameRoom, 1, 4);
	addOpenable(sprites, kOpenCloche, 5);
	for (int spot = 6; spot <= 9; spot++)
		spawnClue(spot);
	add(&DetectiveBarbieEngine::actPianoLid, sprites, { 1798, 756, 3, 106, 154, true });
	const int chandelier = spawn(&DetectiveBarbieEngine::actChandelier, sprites, 967, 299, 255, 0);
	for (int i = 0; i < GameState::kTune; i++)
		add(&DetectiveBarbieEngine::actPianoNote, sprites, { 1705, 707, 0, -1, 154, true });
	add(&DetectiveBarbieEngine::actPianoKey, sprites, { 1570, 710, 1, 54, 150, true });
	add(&DetectiveBarbieEngine::actPianoKey, sprites, { 1684, 751, 1, 49, 150, true });
	add(&DetectiveBarbieEngine::actPianoKey, sprites, { 1822, 800, 1, 44, 150, true });
	spawn(&DetectiveBarbieEngine::actChandelierPrize, _general, 0, 0, 0, -1, kChandelierSpot, chandelier);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// The piano's lid is locked. p3 is the marker over it.
void DetectiveBarbieEngine::actPianoLid(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (!_state.pianoSolved) {
		me.p[3] = -1;
		if (_state.storyPlace() == kStoryBallroom)
			me.p[3] = &add(&DetectiveBarbieEngine::actGlassLoop, _general, { 1710, 756, -120, -1, 180, false }) - _actors;
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClickedWithTool || _toolInHand != kToolKey);
		_toolInHand = -1;
		if (me.p[3] >= 0)
			kill(_actors[me.p[3]]);
		_sound.playEffect("basfx001.wpk");
		while (me.step())
			ACTOR_WAIT(50);
		if (_state.storyPlace() == kStoryBallroom)
			_lines.repeat(kSayPiano, 15000, 30000);
	}
	me.draw = kHidden;
	_tuneAt = 0;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// It slides down when the tune is right. p0 counts frames for what's behind it.
void DetectiveBarbieEngine::actChandelier(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (_state.pianoSolved) {
		for (int i = 0; i < 20; i++)
			me.step();
		_room.addBox({ 845, 1085, 400, 700, 223, 316 });
	} else {
		while (_tuneAt < GameState::kTune)
			ACTOR_WAIT(50);
		_room.addBox({ 845, 1085, 400, 700, 223, 316 });
		_lines.stopRepeating(kSayPiano);
		_sound.playEffect("basfx005.wpk");
		ACTOR_WAIT(1500);
		_sound.playEffect("basfx006.wpk");
	}
	if (_state.clueAt[kChandelierSpot] >= 0)
		_state.pianoSolved = true;
	for (me.p[0] = 0; me.p[0] < 10; me.p[0]++) {
		ACTOR_WAIT(66);
		me.step();
	}
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// p0 is the spot, and p1 is the chandelier
void DetectiveBarbieEngine::actChandelierPrize(Actor &me) {
	enum { kLastPicture = kToolPicture4, kBottom = 506, kFrameDrop = 41 };
	const Actor &chandelier = _actors[me.p[1]];
	ACTOR_BEGIN
	if (_state.clueAt[me.p[0]] < 0) {
		kill(me);
		return;
	}
	if (!_state.pianoSolved) {
		me.x = 1000;
		me.y = 96;
		me.z = 255;
		me.scale = 208;
		me.noDepth = true;
		me.p[2] = chandelier.pos;
		while (chandelier.pos == me.p[2])
			ACTOR_WAIT(50);
		if (_state.clueAt[me.p[0]] != kLastPicture) {
			me.show(_state.clueAt[me.p[0]] * 2 + 367);
			me.draw = kInRoom;
		} else {
			_controlsOff = true;
			_lines.pause();
		}
		while (me.y < kBottom) {
			me.y = kBottom - (9 - chandelier.p[0]) * kFrameDrop;
			ACTOR_WAIT(1);
		}
		if (_state.clueAt[me.p[0]] == kLastPicture) {
			ACTOR_CALL(actLastPicture);
			kill(me);
			return;
		}
		me.p[1] = 1;
	} else {
		me.p[1] = 0;
	}
	ACTOR_CALL(actTool);
	ACTOR_END
}

// The tune, for the glass
void DetectiveBarbieEngine::actPianoNote(Actor &me) {
	static const int kNotes[3] = { 80, 72, 64 };
	ACTOR_BEGIN
	me.draw = kGlassOnly;
	me.show(kNotes[_state.pianoTune[me.number] % 3]);
	for (int i = 0; i < me.number; i++)
		me.step();
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Barbie has to be next to the piano. p0 is the hand on the key.
void DetectiveBarbieEngine::actPianoKey(Actor &me) {
	static const char *const kSounds[3] = { "basfx002.wpk", "basfx003.wpk", "basfx004.wpk" };
	enum { kHand = 59, kNearPiano = 1148 };
	ACTOR_BEGIN
	me.p[0] = &add(&DetectiveBarbieEngine::actStill, *me.sprites, { 1695, 755, 2, kHand, 150, true }, kHidden) - _actors;
	while (_tuneAt < 0)
		ACTOR_WAIT(10);
	me.draw = kGlassOnly;
	for (;;) {
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClicked || _actors[_barbie].x < kNearPiano);
		playNote(me.number);
		_sound.playEffect(kSounds[me.number]);
		me.step();
		_actors[me.p[0]].show(kHand);
		for (int i = 0; i < me.number; i++)
			_actors[me.p[0]].step();
		_actors[me.p[0]].draw = kInRoom;
		ACTOR_WAIT(500);
		me.step();
		_actors[me.p[0]].draw = kHidden;
		ACTOR_WAIT(200);
	}
	ACTOR_END
}

// After a wrong note, as much of the tune counts as the last notes still fit
void DetectiveBarbieEngine::playNote(int note) {
	const byte *tune = _state.pianoTune;
	if (_tuneAt >= GameState::kTune)
		return;
	if (tune[_tuneAt] == note) {
		_tuneAt++;
		return;
	}
	int fits = _tuneAt;
	for (; fits > 0; fits--) {
		if (tune[fits - 1] == note && !memcmp(tune, tune + _tuneAt - fits + 1, fits - 1))
			break;
	}
	_tuneAt = fits;
}

// Barbie has to come down from the piano before she sees what the tune did
void DetectiveBarbieEngine::actBarbieLeavePiano(Actor &me) {
	enum { kStepDown = 1206 };
	ACTOR_BEGIN
	while (me.p[8] != kLeft) {
		me.p[8] = nextFacing(me.p[8], kLeft);
		me.show(me.p[8] == kLeft ? 180 : standing(me.p[8]));
		ACTOR_WAIT(40);
	}
	me.show(180);
	while (me.x >= kStepDown) {
		me.p[1] = me.x;
		walk(me, -MAX(1, _straightStep), 0);
		if (me.x == me.p[1] || me.z > 475) {
			// Too far off, so they cut to her beside it
			_wipeOut = true;
			ACTOR_WAIT(50);
			me.x = 1195;
			me.y = 591;
			me.z = 145;
			ACTOR_WAIT(50);
			_wipeIn = true;
			break;
		}
		me.step();
		ACTOR_WAIT(50);
	}
	me.show(38);
	ACTOR_WAIT(40);
	me.show(35);
	ACTOR_WAIT(40);
	me.show(32);
	me.p[8] = kFrontRight;
	while (_controlsOff)
		ACTOR_WAIT(100);
	me.p[7] = kNowhere;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
