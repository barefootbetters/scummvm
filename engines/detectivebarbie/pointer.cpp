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

/** Where clues can be. The numbers are the game's own. */
static const struct ClueSpot {
	int x, y, z, scale;
	bool noDepth;
} kClueSpots[GameState::kSpots] = {
	{ 346, 433, 10, 152, false }, { 282, 235, 365, 184, false }, { 501, 518, 415, 177, false }, { 1081, 698, 15, 103, false },
	{ 941, 277, 495, 160, true }, { 655, 574, 522, 220, true }, { 1552, 259, 886, 201, false }, { 980, 499, 878, 201, false },
	{ 1901, 633, -52, 142, false }, { 124, 567, 211, 182, false }, { 262, 280, 19, 96, false }, { 366, 372, 19, 104, false },
	{ 523, 329, 19, 113, false }, { 418, 635, 280, 174, false }, { 922, 632, 247, 251, false }, { 1322, 392, 247, 251, false },
	{ 641, 316, 665, 284, false }, { 1061, 379, 415, 284, false }, { 2091, 601, 115, 284, false }, { 1239, 542, 292, 183, false },
	{ 951, 342, 742, 256, false }, { 1841, 144, 547, 239, false }, { 1102, 373, 625, 246, false }, { 856, 418, 785, 255, false },
	{ 2123, 625, 457, 255, false }, { 278, 183, 318, 224, false }, { 538, 331, 270, 119, false }, { 177, 459, -130, 189, false },
	{ 195, 327, 680, 97, false }, { 430, 372, 23, 154, false }, { 60, 294, 23, 154, false }, { 541, 315, 23, 154, false },
	{ 1217, 627, 170, 166, false }, { 291, 712, 153, 142, false }, { 1878, 504, 180, 142, false }, { 331, 426, 10, 182, false },
	{ 116, 383, 10, 159, false }, { 366, 290, 272, 141, false }, { 398, 445, 6, 203, false }, { 25, 358, 6, 203, false },
	{ 100, 353, 10, 256, false }, { 561, 324, 6, 84, false }, { 577, 251, 6, 84, false }, { 30, 158, 6, 111, false },
	{ 570, 395, 112, 169, false }, { 573, 185, 112, 117, false }, { 119, 228, 111, 199, false }, { 455, 382, 10, 127, false },
	{ 294, 358, 162, 165, false }, { 1000, 506, 255, 208, false }
};

// The pointer is an arrow at the edges of the screen, and that's how she's steered
void DetectiveBarbieEngine::actPointer(Actor &me) {
	enum { kSide = 30, kFarRight = 610, kBottom = 450 };
	enum { kToolSprites = 367, kToolWait = 250 };
	static const int kArrows[8] = { 3, 5, 7, 9, 11, 13, 16, 19 };

	ACTOR_BEGIN
	me.order = kLast;
	me.id = kIdPointer;
	me.z = -100;
	me.width = me.height = 40;
	me.show(0);
	_clicked = false;

	for (;;) {
		if (_controlsOff) {
			me.draw = kHidden;
			_walkDir = kNowhere;
			while (_controlsOff)
				ACTOR_WAIT(50);
			_clicked = false;
		}
		me.draw = _glassHeld && _toolInHand < 0 ? kHidden : kOnScreen;
		if (_clicked) {
			_clicked = false;
			me.x = _mouse.x;
			me.y = _mouse.y;
			if (_toolInHand < 0) {
				_clickSpot = _room.toRoom(me.x, me.y);
				_clicks++;
				sendToActorsAt(me, kClicked);
			} else {
				// Whatever it works on takes it
				sendToActorsAt(me, kClickedWithTool);
				ACTOR_WAIT(kToolWait);
				if (_toolInHand >= 0)
					_lines.say(kSayWrongTool);
			}
		}

		me.x = _mouse.x;
		me.y = _mouse.y;
		_walkDir = kNowhere;
		if (_room.isFlat())
			pointAcross(me);
		else if (me.x <= kSide)
			_walkDir = me.y < 100 ? kAwayLeft : me.y > 380 ? kFrontLeft : kLeft;
		else if (me.x >= kFarRight)
			_walkDir = me.y < 100 ? kAwayRight : me.y > 380 ? kFrontRight : kRight;
		else if (me.y <= kSide)
			_walkDir = me.x < 100 ? kAwayLeft : me.x > 540 ? kAwayRight : kAway;
		else if (me.y >= kBottom)
			_walkDir = me.x < 100 ? kFrontLeft : me.x > 540 ? kFrontRight : kFront;

		if (_room.isFlat()) {
			// It has its arrow
		} else if (_walkDir == kNowhere) {
			me.show(0);
			me.alpha = 255;
		} else {
			me.show(kArrows[_walkDir]);
			me.alpha = 200;
			me.x = CLIP<int>(me.x, kSide, kFarRight);
			me.y = CLIP<int>(me.y, kSide, kBottom);
		}
		if (_toolInHand >= 0) {
			me.show(_toolInHand * 2 + kToolSprites);
			me.x = _mouse.x;
			me.y = _mouse.y;
		}

		if (_sideFrames) {
			if (_walkDir == _blockedDir)
				_walkDir = _sideDir;
			else
				_sideFrames = 0;
		}
		ACTOR_WAIT(1);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actGlassButton(Actor &me) {
	enum { kGlassAway = 264, kGlassOut = 0 };
	ACTOR_BEGIN
	me.id = kIdGlass;
	me.order = kLast;
	me.x = 50;
	me.y = 440;
	me.z = 1;
	me.show(_glassHeld ? kGlassOut : kGlassAway);
	for (;;) {
		me.draw = _controlsOff ? kHidden : kOnScreen;
		if (me.message == kClickedWithTool) {
			_toolInHand = -1;      // Put away
			me.message = kClicked;
		}
		if (me.message == kClicked && !_controlsOff) {
			_glassHeld = !_glassHeld;
			me.show(_glassHeld ? kGlassOut : kGlassAway);
			me.y = _glassHeld ? 420 : 440;
			if (_glassHeld)
				_sound.playEffect("magnify.wav");
		}
		me.message = kNoMessage;
		ACTOR_WAIT(100);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actComputerButton(Actor &me) {
	enum { kLaptop = 255 };
	ACTOR_BEGIN
	me.order = kLast;
	me.show(kLaptop);
	me.x = 580;
	me.y = 440;
	me.z = 1;
	for (;;) {
		me.draw = _controlsOff ? kHidden : kOnScreen;
		if (me.message != kNoMessage && !_controlsOff) {
			_sound.playEffect("crimec1.wav");
			if (me.message == kClickedWithTool)
				_toolInHand = -1;  // Put away
			else
				_computerWanted = true;
		}
		me.message = kNoMessage;
		ACTOR_WAIT(100);
		// Its screen flashes while it has something new to read
		if (_state.news)
			me.step();
		else
			me.show(kLaptop);
	}
	ACTOR_END
}

void DetectiveBarbieEngine::spawnClue(int spot) {
	spawn(&DetectiveBarbieEngine::actClue, _general, 0, 0, 0, -1, spot);
}

// Shows what's at spot p0
void DetectiveBarbieEngine::putClue(Actor &me) {
	const ClueSpot &spot = kClueSpots[me.p[0]];
	me.show(_state.clueAt[me.p[0]] * 2 + 267);
	me.x = spot.x;
	me.y = spot.y;
	me.z = spot.z;
	me.scale = spot.scale;
	me.noDepth = spot.noDepth;
	me.draw = kInRoom;
}

void DetectiveBarbieEngine::takeClue(Actor &me) {
	_sound.playEffect("gensel2.wav");
	_state.clueFound[me.p[0]] = true;
	_state.addClue(_state.clueAt[me.p[0]]);
	_lines.say(kSayClueFound);
	debugC(1, 0, "Clue %d found at spot %d", _state.clueAt[me.p[0]], me.p[0]);
	_photoX = me.x;
	_photoZ = me.z;
	_photoWanted = true;
}

// p0 is the spot, and p3 is the actor number of its marker
void DetectiveBarbieEngine::actClue(Actor &me) {
	ACTOR_BEGIN
	if (_state.clueAt[me.p[0]] < 0) {
		kill(me);
		return;
	}
	putClue(me);
	if (_state.clueFound[me.p[0]])
		ACTOR_CALL(actClueFound);

	me.p[3] = spawn(&DetectiveBarbieEngine::actClueMarker, _general, me.x, me.y, me.z - 1, _state.clueAt[me.p[0]] * 2 + 390);
	_actors[me.p[3]].scale = me.scale + 2;
	do {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
	} while (me.message != kClicked);

	kill(_actors[me.p[3]]);
	takeClue(me);
	ACTOR_CALL(actClueFound);
	ACTOR_END
}

// It stays where it was. Once the story has moved on, she says what it was about.
void DetectiveBarbieEngine::actClueFound(Actor &me) {
	ACTOR_BEGIN
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		if (me.message == kClicked && GameState::cluePlace(_state.clueAt[me.p[0]]) != _state.storyPlace())
			_lines.say(kSayAboutClue, _state.clueAt[me.p[0]]);
	}
	ACTOR_END
}

// Blinks, and only the magnifying glass shows it
void DetectiveBarbieEngine::actClueMarker(Actor &me) {
	ACTOR_BEGIN
	for (;;) {
		me.draw = kHidden;
		ACTOR_WAIT(500);
		me.draw = kGlassOnly;
		ACTOR_WAIT(500);
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
