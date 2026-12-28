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

/** Things in more than one room: doors, tools to pick up, and what clues hide behind. */

enum {
	kToolSprites = 367,
	kToolMarkers = 490,
	kStudySpot = 0,
	kLaptopX = 580,
	kLaptopY = 440
};

Actor &DetectiveBarbieEngine::add(Routine routine, const SpriteFile &sprites, const Spot &at, int p0, int p1, int p2, int p3) {
	Actor &a = _actors[spawn(routine, sprites, at.x, at.y, at.z, at.frame, p0, p1, p2, p3)];
	a.scale = at.scale;
	a.noDepth = at.noDepth;
	return a;
}

// Part of the way there, and one more
void DetectiveBarbieEngine::flyTo(Actor &me, int x, int y, int z, int percent) {
	const int parts = 100 / percent;
	const int far = _random.getRandomNumber(parts);
	auto closer = [&](int &from, int to) {
		const int distance = ABS(to - from);
		if (from != to)
			from += from < to ? 1 : -1;
		if (far <= distance)
			from += (to - from) / parts;
	};
	closer(me.x, x);
	closer(me.y, y);
	closer(me.z, z);
}

// p1 is the time between frames, and p2 is a wait before the first
void DetectiveBarbieEngine::actLoop(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (!me.p[0])
		me.order = kFirst;
	if (!me.p[1])
		me.p[1] = 66;
	if (me.p[2])
		ACTOR_WAIT(me.p[2]);
	for (;;) {
		ACTOR_WAIT(me.p[1]);
		me.step();
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actStill(Actor &me) {
	ACTOR_BEGIN
	me.draw = (DrawMode)me.p[0];
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Something only the glass shows, when hint p0 is about it
void DetectiveBarbieEngine::actGlassMarker(Actor &me) {
	ACTOR_BEGIN
	me.order = kFirst;
	if (!_state.hints[me.p[0]]) {
		kill(me);
		return;
	}
	me.draw = kGlassOnly;
	ACTOR_WAIT_FOREVER;
	ACTOR_END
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

// p0 is its number, p1 and p2 are where it goes, and p3 is its sound
void DetectiveBarbieEngine::actRoomDoor(Actor &me) {
	static const char *const kSounds[] = { nullptr, "basfx008.wpk", "creak2.wpk", "creak3.wpk", "creak.wpk" };
	ACTOR_BEGIN
	me.id = me.p[0];
	me.p[0] = 1;
	me.draw = kInRoom;
	me.order = kFirst;
	while (me.p[0])
		ACTOR_WAIT(10);
	if (kSounds[me.p[3]])
		_sound.playEffect(kSounds[me.p[3]]);
	ACTOR_WAIT(100);
	while (me.step())
		ACTOR_WAIT(50);
	leaveTo(me.p[1], me.p[2]);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// ---- Things that open ----

static const struct Openable {
	DetectiveBarbieEngine::Spot at; ///< Its frame is the first of it opening
	int closing;                    ///< The first frame of it closing, or -1 if it stays open
	const char *sound;
	Common::Rect click;
	bool closesQuietly;
} kOpenables[] = {
	{ { 644, 557, 520, 88, 329, true }, 97, "basfx007.wpk", Common::Rect(592, 529, 727, 622), false },
	{ { 304, 720, 141, 136, 208, true }, 147, "bhsfx006.wpk", Common::Rect(231, 651, 359, 767), false },
	{ { 1066, 604, 160, 51, 195, true }, 61, "bhsfx005.wpk", Common::Rect(1005, 579, 1352, 669), false },
	{ { 358, 417, 9, 3, 256, true }, -1, "sssfx002.wpk", Common::Rect(258, 411, 466, 475), false },
	{ { 319, 228, 300, 21, 256, true }, 39, "sssfx001.wpk", Common::Rect(210, 151, 437, 339), false },
	{ { 103, 398, 5, 20, 256, true }, 30, "hssfx004.wpk", Common::Rect(45, 423, 181, 480), true },
	{ { 260, 228, 15, 0, 256, true }, 10, "hssfx001.wpk", Common::Rect(229, 171, 298, 323), true },
	{ { 544, 308, 15, 40, 256, true }, 50, "hssfx003.wpk", Common::Rect(496, 269, 613, 373), false },
	{ { 262, 361, 15, 60, 256, true }, 70, "hssfx002.wpk", Common::Rect(301, 351, 448, 431), false },
	{ { 389, 403, 5, 155, 256, true }, 165, "atsfx001.wpk", Common::Rect(285, 404, 477, 465), false },
	{ { 353, 252, 200, 115, 256, true }, 125, "atsfx002.wpk", Common::Rect(307, 198, 407, 329), false },
	{ { 111, 247, 100, 20, 256, true }, 30, "hssfx001.wpk", Common::Rect(88, 188, 125, 323), true },
	{ { 335, 427, 5, 17, 256, true }, 26, "ghsfx004.wpk", Common::Rect(243, 377, 422, 480), false },
	{ { 575, 245, 5, 10, 256, true }, 18, "kisfx003.wpk", Common::Rect(537, 244, 626, 292), false },
	{ { 90, 345, 5, 26, 256, true }, 36, "kisfx001.wpk", Common::Rect(0, 283, 182, 431), false },
	{ { 540, 329, 5, 46, 256, true }, 56, "kisfx002.wpk", Common::Rect(511, 310, 599, 372), false },
	{ { 535, 354, 100, 15, 256, true }, 25, "lisfx001.wpk", Common::Rect(492, 323, 641, 413), false },
	{ { 534, 168, 101, 35, 256, true }, 44, "lisfx002.wpk", Common::Rect(522, 61, 641, 313), false },
	{ { 62, 370, 15, 9, 256, true }, 20, nullptr, Common::Rect(0, 340, 124, 408), false },
	{ { 62, 370, 15, 20, 256, true }, 9, nullptr, Common::Rect(0, 340, 124, 408), false }
};

int DetectiveBarbieEngine::addOpenable(const SpriteFile &sprites, OpenableNumber which) {
	return &add(&DetectiveBarbieEngine::actOpenable, sprites, kOpenables[which].at, which) - _actors;
}

// With a clue in it
void DetectiveBarbieEngine::addOpenable(const SpriteFile &sprites, OpenableNumber which, int clueSpot) {
	const int thing = addOpenable(sprites, which);
	spawn(&DetectiveBarbieEngine::actHiddenClue, _general, 0, 0, 0, -1, clueSpot, thing);
}

// p1 is 1 when the next click opens it, and p2 is the last click it has seen
void DetectiveBarbieEngine::actOpenable(Actor &me) {
	const Openable &thing = kOpenables[me.p[0]];
	ACTOR_BEGIN
	me.draw = kInRoom;
	for (;;) {
		me.p[1] ^= 1;
		me.show(me.p[1] ? thing.at.frame : thing.closing);
		me.p[2] = _clicks;
		while (me.p[2] == _clicks || !thing.click.contains(_clickSpot)) {
			me.p[2] = _clicks;
			ACTOR_WAIT(1);
		}
		if (thing.sound && (me.p[1] || !thing.closesQuietly))
			_sound.playEffect(thing.sound);
		while (me.step())
			ACTOR_WAIT(70);
		if (thing.closing < 0)
			ACTOR_WAIT_FOREVER;
	}
	ACTOR_END
}

// p0 is the spot, p1 is what it's in, p2 is how that looks closed, and p3 is the marker
void DetectiveBarbieEngine::actHiddenClue(Actor &me) {
	ACTOR_BEGIN
	if (_state.clueAt[me.p[0]] < 0) {
		kill(me);
		return;
	}
	if (me.p[0] == kStudySpot && !_state.step) {
		// Shut until the case has started
		while (!_state.step) {
			_actors[me.p[1]].wake = _now + 10000;
			ACTOR_WAIT(50);
		}
		_actors[me.p[1]].p[2] = _clicks;
		_actors[me.p[1]].wake = 0;
	}
	putClue(me);
	if (_state.clueFound[me.p[0]]) {
		while (_actors[me.p[1]].step()) {
		}
		ACTOR_CALL(actClueFound);
	}
	me.p[2] = _actors[me.p[1]].pos;
	me.p[3] = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, me.x, me.y, _actors[me.p[1]].z - 1);
	while (_actors[me.p[1]].pos == me.p[2])
		ACTOR_WAIT(50);
	kill(_actors[me.p[3]]);
	takeClue(me);
	ACTOR_CALL(actClueFound);
	ACTOR_END
}

// How much of an order is right after one more. After a wrong one, as much counts as the last ones still fit.
int DetectiveBarbieEngine::nextInOrder(const byte *order, int count, int at, int value) {
	if (at >= count)
		return at;
	if (order[at] == value)
		return at + 1;
	int fits = at;
	for (; fits > 0; fits--) {
		if (order[fits - 1] == value && !memcmp(order, order + at - fits + 1, fits - 1))
			break;
	}
	return fits;
}

// It moves when it's clicked. p0 is its sound, p1 is 1 when it's gone after that, and p2 is
// the last click it has seen. It has no place of its own to click but where it is.
void DetectiveBarbieEngine::actSwitch(Actor &me) {
	static const struct {
		const char *sound;
		Common::Rect click;
	} kSwitches[] = {
		{ "gasfx001.wpk", Common::Rect(364, 442, 422, 501) },
		{ "rocker.wpk", Common::Rect(160, 293, 266, 415) },
		{ "kisfx004.wpk", Common::Rect(0, 0, 641, 86) }
	};
	const auto &thing = kSwitches[me.p[0]];
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.p[3] = me.pos;
	for (;;) {
		do {
			me.p[2] = _clicks;
			ACTOR_WAIT(1);
		} while (me.p[2] == _clicks || !thing.click.contains(_clickSpot));
		_sound.playEffect(thing.sound);
		while (me.step())
			ACTOR_WAIT(30);
		if (me.p[1]) {
			kill(me);
			return;
		}
		me.show(me.p[3]);
	}
	ACTOR_END
}

// ---- Tools ----

void DetectiveBarbieEngine::addHiddenTool(int spot, int thing) {
	const int tool = spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, spot);
	_actors[tool].p[5] = thing;
}

// p0 is the spot, p1 is 1 when it's in place already, p2 is the tool, p3 is its marker or
// the tool behind it, p4 is 1 after the click, p5 is what it's in, if anything, and p6 is
// how that looks closed
void DetectiveBarbieEngine::actTool(Actor &me) {
	ACTOR_BEGIN
	if (_state.clueAt[me.p[0]] < 0) {
		kill(me);
		return;
	}
	if (!me.p[1])
		putClue(me);
	if (me.p[5]) {
		me.p[6] = _actors[me.p[5]].pos;
		me.p[3] = spawn(&DetectiveBarbieEngine::actGlassLoop, _general, me.x, me.y, _actors[me.p[5]].z - 1);
		if (_state.clueAt[me.p[0]] == kToolPicture4)
			me.draw = kHidden;     // There's only Barbie's word for it
		else
			me.show(_state.clueAt[me.p[0]] * 2 + kToolSprites);
		while (_actors[me.p[5]].pos == me.p[6])
			ACTOR_WAIT(50);
		kill(_actors[me.p[3]]);
		if (_state.clueAt[me.p[0]] == kToolPicture4) {
			ACTOR_CALL(actLastPicture);
			kill(me);
			return;
		}
		me.p[4] = 2;
	}
	me.show(_state.clueAt[me.p[0]] * 2 + kToolSprites);
	me.draw = kInRoom;
	if (me.p[4] == 2) {
		// She has seen it
	} else if (!me.p[4]) {
		me.p[3] = spawn(&DetectiveBarbieEngine::actClueMarker, _general, me.x, me.y, me.z - 1, _state.clueAt[me.p[0]] * 2 + kToolMarkers);
		_actors[me.p[3]].scale = me.scale + 2;
		do {
			me.message = kNoMessage;
			ACTOR_WAIT(50);
		} while (me.message != kClicked);
		kill(_actors[me.p[3]]);
	} else {
		// It was behind another, that's at the laptop now
		me.message = kNoMessage;
		while (me.message != kClicked)
			ACTOR_WAIT(50);
	}

	me.p[2] = _state.clueAt[me.p[0]];
	_sound.playEffect("gensel2.wav");
	_state.addTool(me.p[2]);
	debugC(1, 0, "Tool %d found at spot %d", me.p[2], me.p[0]);
	if (!isPictureSpot(me.p[0]))
		_lines.say(kSayToolFound);
	_state.clueAt[me.p[0]] = -1;
	me.p[3] = -1;
	if (me.p[2] == kToolPicture3) {
		_state.clueAt[me.p[0]] = GameState::firstTool(_state.places[4]);
		me.p[3] = spawn(&DetectiveBarbieEngine::actTool, _general, me.x, me.y, me.z, -1, me.p[0], 1);
		_actors[me.p[3]].p[4] = 1;
		_actors[me.p[3]].scale = me.scale;
		_actors[me.p[3]].noDepth = me.noDepth;
	}
	if (me.p[2] == kToolPicture2 || me.p[2] == kToolPicture3) {
		_controlsOff = true;
		_lines.pause();
		spawn(&DetectiveBarbieEngine::actStill, _general, kLaptopX, kLaptopY, 1, 255, kOnScreen);
	}
	if (me.p[0] == kChandelierSpot)
		_state.pianoSolved = false;
	if (me.p[5])
		ACTOR_WAIT(2000);

	me.z -= 10;
	_room.project(me.x, me.y, me.z, me.scale);
	me.draw = kOnScreen;
	while (me.x != kLaptopX || me.y != kLaptopY) {
		ACTOR_WAIT(50);
		flyTo(me, kLaptopX, kLaptopY, me.z, 10);
	}
	if (me.p[3] >= 0)
		_actors[me.p[3]].message = kClicked;
	if (me.p[2] == kToolPicture2 || me.p[2] == kToolPicture3) {
		me.draw = kHidden;
		me.p[1] = me.p[2] == kToolPicture2 ? 351 : 359;
		_state.setToolUsed(me.p[2]);
		ACTOR_CALL(actBarbieAlone);
		leaveTo(kPlaceLibrary, 3);
		ACTOR_WAIT_FOREVER;
	}
	ACTOR_END
}

// Barbie thinks aloud. p1 is the recording's number.
void DetectiveBarbieEngine::actBarbieAlone(Actor &me) {
	ACTOR_BEGIN
	_lips[kLipsBarbie].load(Common::Path(Common::String::format("d2x%d.lip", me.p[1])));
	_talkStart = 0;
	spawn(&DetectiveBarbieEngine::actBarbieMouth, _general);
	me.p[7] = _sound.playSpeech(Common::String::format("d2x%d.wpk", me.p[1]).c_str());
	_talkStart = _now;
	ACTOR_WAIT(me.p[7] + 1000);
	_talkStart = 0;
	ACTOR_END
}

// The fourth torn picture. p0 is the spot.
void DetectiveBarbieEngine::actLastPicture(Actor &me) {
	ACTOR_BEGIN
	_state.clueAt[me.p[0]] = -1;
	_controlsOff = true;
	_lines.pause();
	_state.step++;
	if (me.p[0] == kChandelierSpot && _actors[_barbie].x > 1205) {
		while (_actors[_barbie].x > 1205)
			ACTOR_WAIT(50);
		ACTOR_WAIT(1000);
	}
	me.p[1] = 394;
	ACTOR_CALL(actBarbieAlone);
	_state.pianoSolved = false;
	_controlsOff = false;
	_lines.resume(_now);
	ACTOR_END
}

// What she won in the chase
void DetectiveBarbieEngine::actChasePrize(Actor &me) {
	const int chase = _state.places[2];
	ACTOR_BEGIN
	if (!_state.wonChase || _state.step != 3 || (_place == kPlaceBoathouse) != (chase == 13)) {
		kill(me);
		return;
	}
	if (chase == 13) {
		me.x = 655;
		me.y = 714;
		me.z = -50;
		me.scale = 118;
	} else {
		me.x = chase == 12 ? 1948 : 888;
		me.y = chase == 12 ? 661 : 501;
		me.z = 175;
		me.scale = 120;
	}
	_state.wonChase = false;
	_sound.playEffect("gensel2.wav");
	_state.addTool(GameState::firstTool(_state.places[3]));
	_lines.say(kSayToolFound);
	me.show(GameState::firstTool(_state.places[3]) * 2 + kToolSprites);
	_room.project(me.x, me.y, me.z, me.scale);
	me.draw = kOnScreen;
	while (me.x != kLaptopX || me.y != kLaptopY) {
		ACTOR_WAIT(50);
		flyTo(me, kLaptopX, kLaptopY, me.z, 10);
	}
	ACTOR_END
}

// Whoever took something runs off when Barbie comes near. p0 is 1 to the right, and p1 is what she says.
void DetectiveBarbieEngine::actRunaway(Actor &me) {
	const Actor &barbie = _actors[_barbie];
	ACTOR_BEGIN
	me.draw = kInRoom;
	while (me.p[0] ? barbie.x < 1810 : barbie.x > 647)
		ACTOR_WAIT(50);
	while (me.p[0] ? me.x < 3000 : me.x > -100) {
		ACTOR_WAIT(50);
		me.step();
		me.x += me.p[0] ? 9 : -9;
		if (!me.p[2] && (me.p[0] ? me.x > 2066 : me.x < 250)) {
			me.p[2] = 1;
			_lines.say(kSayRunaway, me.p[1]);
		}
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
