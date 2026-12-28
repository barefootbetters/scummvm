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

/**
 * The launcher game: three players shoot table tennis balls at three rows of targets, and
 * the first with 30 points wins. The left launcher is Barbie's, the middle one is for a
 * second player, and the right one is Harry's until someone else has won.
 */

enum { kLaunchers = 3, kTargets = 13, kPointsToWin = 30, kBarbieHome = 172, kBarbieAside = 50 };

/** Where a ball goes for each position of the swinging tube. */
static const int kTubeHeights[18] = { 209, 205, 202, 198, 194, 188, 182, 176, 169, 163, 153, 140, 124, 105, 84, 61, 38, 16 };

static int ballHeight(int tube) {
	return kTubeHeights[tube] + 31;
}

/** The rows, by their depth. */
enum { kFrontRow = 62, kMiddleRow = 63, kBackRow = 64 };

/** The targets, by their pictures. */
enum { kSplittingDuck = 180, kSpringer = 219 };

static const struct {
	int picture, left, right, top, bottom, points;
} kTargetKinds[] = {
	{ 150, 55, 54, 18, 28, 1 },
	{ 162, 32, 10, 17, 16, 1 },
	{ 173, 32, 32, 18, 18, 2 },
	{ 180, 74, 74, 25, 25, 2 },
	{ 199, 22, 22, 37, 37, 3 },
	{ 209, 22, 22, 31, 31, 3 },
	{ 219, 28, 28, 26, 26, 4 }
};

/** What a ball at x, y gets for a target. */
static int pointsFor(const Actor &target, int x, int y) {
	for (const auto &kind : kTargetKinds) {
		if (kind.picture == target.p[0])
			return x >= target.x - kind.left && x <= target.x + kind.right && y >= target.y - kind.top && y <= target.y + kind.bottom ? kind.points : 0;
	}
	return 0;
}

void DetectiveBarbieEngine::enterLauncher() {
	SpriteFile sprites;
	sprites.load("pingpong.s16");
	_room.loadFlat("pingpong");
	_launcher = LauncherGame();
	_loadedSpot.set = false;

	// Each one acts on what those before it did in the same frame
	_barbie = spawn(&DetectiveBarbieEngine::actLauncherBarbie, _general, kBarbieHome, 330, 10, 26);
	_actors[_barbie].sprites = &_general;
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	for (int i = 0; i < kLaunchers; i++) {
		const int n = spawn(&DetectiveBarbieEngine::actLauncher, sprites);
		if (!i)
			_launcher.launchers = n;
	}
	_launcher.tubes = spawn(&DetectiveBarbieEngine::actLauncherTube, sprites, 201, 177, 50, 39);
	spawn(&DetectiveBarbieEngine::actLauncherTube, sprites, 320, 177, 50, 76);
	spawn(&DetectiveBarbieEngine::actLauncherTube, sprites, 441, 177, 50, 113);
	for (int i = 0; i < kLaunchers; i++) {
		const int n = spawn(&DetectiveBarbieEngine::actLauncherBall, sprites);
		if (!i)
			_launcher.balls = n;
	}
	spawn(&DetectiveBarbieEngine::actStill, sprites, 312, 183, 51, 0, kInRoom);
	spawn(&DetectiveBarbieEngine::actLauncherWave, sprites, 320, 269, 52, 248);
	spawn(&DetectiveBarbieEngine::actLauncherWave, sprites, 320, 259, 60, 259);
	spawn(&DetectiveBarbieEngine::actLauncherWave, sprites, 320, 250, 70, 270);

	static const struct {
		int x, y, row, picture;
	} kPlaces[kTargets] = {
		{ 89, 236, kFrontRow, 150 }, { 239, 239, kFrontRow, 162 }, { 389, 236, kFrontRow, 150 }, { 539, 239, kFrontRow, 162 },
		{ 546, 192, kMiddleRow, 173 }, { 396, 184, kMiddleRow, 180 }, { 246, 192, kMiddleRow, 173 }, { 96, 184, kMiddleRow, 180 },
		{ 90, 105, kBackRow, 199 }, { 180, 105, kBackRow, 209 }, { 270, 105, kBackRow, 219 }, { 360, 105, kBackRow, 199 },
		{ 450, 105, kBackRow, 209 }
	};
	for (int i = 0; i < kTargets; i++) {
		const int n = spawn(&DetectiveBarbieEngine::actLauncherTarget, sprites, kPlaces[i].x, kPlaces[i].y, kPlaces[i].row, kPlaces[i].picture, kPlaces[i].picture);
		if (!i)
			_launcher.targets = n;
	}
	for (int i = 0; i < kLaunchers; i++)
		spawn(&DetectiveBarbieEngine::actLauncherScore, sprites);
	spawn(&DetectiveBarbieEngine::actLauncherWinner, sprites, 320, 26, 2, 299);
	spawn(&DetectiveBarbieEngine::actLauncherBelts, sprites);
	spawn(&DetectiveBarbieEngine::actLauncherHelp, sprites);
	spawn(&DetectiveBarbieEngine::actLauncherHarry, sprites, 474, 342, 40, 290);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus01.wav");
	roomLoop();
}

// She steps aside for the player's first shot, and goes back to the game room on the left.
// p0 is 1 while she faces left, p2 is where she stands, p6 makes her press the button, and
// p7 is 1 once she's back at the launcher. p9 counts frames.
void DetectiveBarbieEngine::actLauncherBarbie(Actor &me) {
	enum { kStand = 26, kStanding = 27, kTurned = 29, kPress = 281, kGone = -40 };
	ACTOR_BEGIN
	me.scale = 294;
	me.draw = kInRoom;
	me.p[2] = kBarbieHome;
	me.p[8] = kFront;
	for (;;) {
		if (me.p[6] && me.x == kBarbieHome && me.pos == kStanding) {
			me.sprites = _actors[_launcher.launchers].sprites;
			me.show(kPress);
			for (me.p[9] = 0; me.p[9] < 6; me.p[9]++) {
				ACTOR_WAIT(50);
				me.step();
			}
			me.sprites = &_general;
			me.show(kStand);
		}
		me.p[6] = 0;
		if (me.x > me.p[2])
			_walkDir = kLeft;
		if (_walkDir == kLeft && !me.p[0]) {
			me.show(23);
			ACTOR_WAIT(50);
			me.show(46);
			ACTOR_WAIT(50);
			me.show(180);
			ACTOR_WAIT(50);
			me.p[0] = 1;
			me.p[7] = 0;
			me.p[8] = kLeft;
			continue;
		}
		if (_walkDir == kLeft) {
			me.step();
			me.x -= 10;
			if (me.x < kGone)
				break;
			me.p[7] = 0;
			ACTOR_WAIT(50);
		} else if (me.pos == kTurned) {
			ACTOR_WAIT(50);
		} else if (!me.p[0]) {
			me.step();
			me.x += 10;
			if (me.x >= me.p[2]) {
				me.x = me.p[2];
				if (me.p[7]) {
					me.step();
				} else {
					me.show(kStand);
					me.p[7] = me.x == kBarbieHome;
				}
			}
			ACTOR_WAIT(50);
		} else {
			me.show(38);
			ACTOR_WAIT(50);
			me.show(35);
			ACTOR_WAIT(50);
			me.show(32);
			ACTOR_WAIT(50);
			me.show(88);
			ACTOR_WAIT(50);
			me.p[0] = 0;
			me.p[8] = kFront;
		}
	}
	leaveTo(kPlaceGameRoom, 0);
	for (;;) {
		ACTOR_WAIT(50);
		me.step();
		me.x -= 10;
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLauncher(Actor &me) {
	enum { kHarrys = 2 };
	static const struct {
		int x, y, picture;
	} kPlaces[kLaunchers] = { { 195, 311, 3 }, { 323, 310, 7 }, { 446, 310, 11 } };
	ACTOR_BEGIN
	me.x = kPlaces[me.number].x;
	me.y = kPlaces[me.number].y;
	me.z = 50;
	me.draw = kInRoom;
	me.show(kPlaces[me.number].picture);
	if (!_state.gameRoomStage)
		ACTOR_WAIT_FOREVER;
	for (;;) {
		me.message = kNoMessage;
		ACTOR_WAIT(50);
		{
			bool shoot = me.message == kClicked;
			if (!me.number && (shoot || _shiftHeld)) {
				_actors[_barbie].p[2] = kBarbieAside;
				shoot = true;
			}
			if (_launcher.keys[me.number] && (me.number != kHarrys || _state.gameRoomStage > 1)) {
				_launcher.keys[me.number] = false;
				shoot = true;
			}
			if (me.number == kHarrys && _state.gameRoomStage == 1)
				shoot = false;
			// Who plays by themselves always can
			if (me.message == kShoot)
				shoot = true;
			if (!shoot || _launcher.winner)
				continue;
		}
		me.step();
		_sound.playEffect("shoot.wpk");
		_actors[_launcher.balls + me.number].p[1] = 1;
		ACTOR_WAIT(700);
		me.show(kPlaces[me.number].picture);
	}
	ACTOR_END
}

// It swings up and down. p0 is how far down it is, and p7 is its way.
void DetectiveBarbieEngine::actLauncherTube(Actor &me) {
	enum { kEnd = ARRAYSIZE(kTubeHeights) - 1 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.p[7] = 1;
	if (!_state.gameRoomStage)
		ACTOR_WAIT_FOREVER;
	do {
		ACTOR_WAIT_STEADY(81);
		me.step();
		me.p[0] += me.p[7];
		if (me.p[0] == kEnd)
			me.p[7] = -1;
		else if (!me.p[0])
			me.p[7] = 1;
	} while (me.p[0] || !_launcher.winner);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// It's in the air from the launcher's shot until it gets to the targets. p1 is 1 while it is.
void DetectiveBarbieEngine::actLauncherBall(Actor &me) {
	static const struct {
		int x, picture, drift;
	} kPlaces[kLaunchers] = { { 214, 15, 5 }, { 320, 23, -1 }, { 428, 31, -6 } };
	ACTOR_BEGIN
	me.x = kPlaces[me.number].x;
	me.z = 51;
	for (;;) {
		while (!me.p[1])
			ACTOR_WAIT(1);
		_launcher.started = true;
		me.draw = kInRoom;
		me.show(kPlaces[me.number].picture);
		me.y = ballHeight(_actors[_launcher.tubes + me.number].p[0]);
		_actors[_launcher.tubes + me.number].wake = _now + 500;
		for (me.p[9] = 0; me.p[9] < 6; me.p[9]++) {
			ACTOR_WAIT_STEADY(76);
			me.step();
		}
		// For one frame, whatever is here is hit
		_launcher.shots[me.number] = Common::Point(me.x + kPlaces[me.number].drift, me.y);
		me.wake = _now;
		ACTOR_WAIT(0);
		_launcher.shots[me.number].y = 0;
		me.draw = kHidden;
		me.p[1] = 0;
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLauncherWave(Actor &me) {
	ACTOR_BEGIN
	me.draw = kInRoom;
	if (me.number == 1) {
		for (int i = 0; i < 4; i++)
			me.step();
	}
	if (!_state.gameRoomStage)
		ACTOR_WAIT_FOREVER;
	for (;;) {
		ACTOR_WAIT_STEADY(86);
		me.step();
	}
	ACTOR_END
}

void DetectiveBarbieEngine::hitLauncherTarget(Actor &target) {
	static const char *const kSounds[] = { "hit1.wpk", "hit2.wpk", "hit3.wpk", "hit4.wpk", "hit5.wpk" };
	if (target.p[1] || _launcher.winner)
		return;
	for (int i = 0; i < kLaunchers; i++) {
		const int points = _launcher.shots[i].y ? pointsFor(target, _launcher.shots[i].x, _launcher.shots[i].y) : 0;
		if (!points)
			continue;
		target.p[1] = 1;
		_launcher.points[i] += points;
		_sound.playEffect(kSounds[_random.getRandomNumber(ARRAYSIZE(kSounds) - 1)]);
		if (i == 2 && _state.gameRoomStage == 1)
			_lines.say(kSayHarryScores);
	}
}

// p0 is its picture, p1 is 1 when it's hit, p3 its height, and p7 the time of its last frame
void DetectiveBarbieEngine::actLauncherTarget(Actor &me) {
	enum { kFrame = 31, kSwimming = 150, kSplitting = 189, kSunk = 289 };
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.p[3] = me.y;
	me.p[7] = _now;
	if (!_state.gameRoomStage)
		ACTOR_WAIT_FOREVER;
	for (;;) {
		{
			const bool frame = (int)_now - me.p[7] >= kFrame;
			if (frame)
				me.p[7] = MAX<int>(me.p[7] + kFrame, _now - kFrame);
			int back = 0;
			if (me.z == kFrontRow) {
				if (frame && me.p[1] && me.y <= kSunk)
					me.y += 3;
				else if (frame && me.p[0] == kSwimming)
					me.step();
				if (me.x > 540)
					back = -600;
				else if (me.x > 88)
					me.draw = kInRoom;
			} else if (me.z == kMiddleRow) {
				if (frame && me.p[0] == kSplittingDuck) {
					me.step();
					if (me.p[1] && me.pos < kSplitting)
						me.show(kSplitting);
				} else if (frame && me.p[1]) {
					me.step();
				}
				if (me.x < 79)
					back = 600;
				else if (me.x < 547)
					me.draw = kInRoom;
			} else {
				if (frame && me.p[1] && !me.step() && me.p[0] == kSpringer) {
					// This one comes up again right away
					me.p[1] = 0;
					me.show(me.p[0]);
				}
				if (me.x > 549)
					back = -450;
			}
			if (back) {
				me.x += back;
				me.show(me.p[0]);
				me.p[1] = 0;
				me.y = me.p[3];
				if (me.z != kBackRow)
					me.draw = kHidden;
			}
			if (me.z == kFrontRow ? me.x > 88 : me.z == kBackRow || (!back && me.x < 547))
				hitLauncherTarget(me);
		}
		ACTOR_WAIT(0);
	}
	ACTOR_END
}

// The rows move by themselves, each with its own speed. A step takes 36.5 ms. p0 counts them.
void DetectiveBarbieEngine::actLauncherBelts(Actor &me) {
	ACTOR_BEGIN
	while (_state.gameRoomStage) {
		me.p[0]++;
		ACTOR_WAIT_STEADY(36 + (me.p[0] & 1));
		for (int i = 0; i < kTargets; i++) {
			Actor &target = _actors[_launcher.targets + i];
			target.x += target.z == kFrontRow ? 1 : target.z == kMiddleRow ? -2 : 3;
		}
	}
	ACTOR_END
}

void DetectiveBarbieEngine::actLauncherScore(Actor &me) {
	static const Common::Point kPlaces[kLaunchers] = { Common::Point(197, 13), Common::Point(319, 15), Common::Point(444, 18) };
	ACTOR_BEGIN
	me.z = 1;
	me.draw = kOnScreen;
	for (;;) {
		if (_launcher.points[me.number] >= kPointsToWin) {
			_launcher.points[me.number] = kPointsToWin;
			_launcher.winner = me.number + 1;
		}
		me.text = Common::String::format("%d", _launcher.points[me.number]);
		me.x = kPlaces[me.number].x - _text.width(kFontClue, me.text) / 2;
		me.y = kPlaces[me.number].y;
		ACTOR_WAIT(30);
	}
	ACTOR_END
}

// If anyone but Harry wins, the door in the game room opens
void DetectiveBarbieEngine::actLauncherWinner(Actor &me) {
	enum { kHarryWins = 3 };
	ACTOR_BEGIN
	while (!_launcher.winner)
		ACTOR_WAIT(40);
	_sound.playEffect("points.wpk");
	for (int i = 1; i < _launcher.winner; i++)
		me.step();
	if (_state.gameRoomStage == 1 && _launcher.winner != kHarryWins) {
		_state.gameRoomStage = 2;
		_lines.say(kSayToolWorks);
	}
	for (;;) {
		me.draw = kInRoom;
		ACTOR_WAIT(700);
		me.draw = kHidden;
		ACTOR_WAIT(700);
	}
	ACTOR_END
}

// Whether a launcher would hit something now. The ball takes a while, so it aims ahead,
// from x.
bool DetectiveBarbieEngine::isLauncherAimed(int launcher, int x, int &y) const {
	y = ballHeight(_actors[_launcher.tubes + launcher].p[0]);
	x += y < 145 ? -18 : y < 214 ? 12 : -6;
	for (int i = 0; i < kTargets; i++) {
		if (pointsFor(_actors[_launcher.targets + i], x, y))
			return true;
	}
	return false;
}

// Barbie plays until the player does
void DetectiveBarbieEngine::actLauncherHelp(Actor &me) {
	ACTOR_BEGIN
	while (!_launcher.started)
		ACTOR_WAIT(60);
	ACTOR_WAIT(1500);
	while (_state.gameRoomStage && _actors[_barbie].p[2] != kBarbieAside) {
		if (_actors[_barbie].x == kBarbieHome) {
			int y;
			if (isLauncherAimed(0, 219, y)) {
				// She lets many go by, and gets better once she has won
				bool shoot = true;
				if (y > 213)
					shoot = chance(_state.gameRoomStage < 3 ? 10 : 5);
				else if (y < 145 && _state.gameRoomStage < 3)
					shoot = chance(2);
				if (shoot) {
					_actors[_launcher.launchers].message = kShoot;
					_actors[_barbie].p[6] = 1;
				}
			}
		}
		ACTOR_WAIT(500);
	}
	ACTOR_END
}

// He explains the game, and then plays it. p0 is when he's done talking, and p9 counts frames.
void DetectiveBarbieEngine::actLauncherHarry(Actor &me) {
	ACTOR_BEGIN
	if (_state.gameRoomStage == 1) {
		me.draw = kInRoom;
		me.scale = 239;
		me.p[0] = _now + 1000 + _sound.playSpeech("bd2x779.wpk");
		while (!_launcher.started && (int)_now < me.p[0])
			ACTOR_WAIT(60);
		if ((int)_now < me.p[0] - 1000)
			_sound.stopSpeech();
		ACTOR_WAIT(1500);
		while (!_launcher.winner) {
			int y;
			if (isLauncherAimed(2, 208, y)) {
				_actors[_launcher.launchers + 2].message = kShoot;
				for (me.p[9] = 0; me.p[9] < 6; me.p[9]++) {
					me.step();
					ACTOR_WAIT(30);
				}
			}
			ACTOR_WAIT(500);
		}
		ACTOR_WAIT_FOREVER;
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
