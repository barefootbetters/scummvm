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

#ifndef DETECTIVEBARBIE_SCREENS_CHASE_H
#define DETECTIVEBARBIE_SCREENS_CHASE_H

#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "detectivebarbie/actors.h"
#include "detectivebarbie/formats.h"

namespace DetectiveBarbie {

class DetectiveBarbieEngine;

/**
 * What the three chases share. They have their own pictures and rules, and no room.
 * The original moved everything once for each picture it drew. Here that's every
 * kTick milliseconds, or _step, however fast the computer is.
 */
class Chase {
public:
	enum Result { kRunning, kWon, kLost, kLeft };
	enum { kTick = 18 };           ///< Between two pictures in the original, on average

	/** Practice is for when nobody is running away. It goes on until she's had enough. */
	Chase(DetectiveBarbieEngine &vm, bool practice, int level, int step = kTick) : _vm(vm), _practice(practice), _level(level), _step(step) {}
	virtual ~Chase() {}

	Result run();

	// For tests
	void finish(Result result) { _result = result; }
	void skip(int ms) { _skip = ms; }
	void follow(bool on) { _follow = on; }
	virtual Common::String describe() const = 0;

protected:
	virtual void start() = 0;
	virtual void tick() = 0;
	virtual void draw() = 0;
	/** For tests: puts the mouse where it takes her after them. */
	virtual void chase() = 0;

	void drawSprites(Common::Array<Actor *> &sprites);
	/** Only as much of a sprite as it takes to draw it. */
	static void hide(Actor &a) { a.draw = kHidden; }

	DetectiveBarbieEngine &_vm;
	const bool _practice;
	const int _level;              ///< From 3, the hardest, down to 0
	const int _step;               ///< Milliseconds at a time
	Result _result = kRunning;
	int _time = 0;                 ///< Since the start
	int _mouseX = 0, _mouseY = 0;
	bool _button = false;          ///< Held
	bool _clicked = false;         ///< Since the last tick

private:
	void step();
	bool isDriving();

	bool _driving = false, _wasHeld = false;
	int _pressedAt = 0;

	int _skip = 0;
	bool _follow = false;
};

/** The beach racers and the boats. */
class Race : public Chase {
public:
	Race(DetectiveBarbieEngine &vm, bool boats, bool practice, int level);
	~Race() override;
	Common::String describe() const override;

protected:
	void start() override;
	void tick() override;
	void draw() override;
	void chase() override;

private:
	enum { kMapWidth = 640, kMapHeight = 480, kMaxSigns = 50, kVisited = 100, kGround = 4 };
	struct Kind;
	static const Kind kRacers, kBoats;

	/** Where she looks from, and which way. */
	struct Camera {
		double x = 0, y = 0, heading = 0, focal = 250;
		void project(double px, double py, double &sx, double &sy) const;
		void unproject(double sx, double sy, double &px, double &py) const;
	};

	/** From a ramp or a dune up into the air and down again. */
	struct Jump {
		bool on = false;
		double time = 0, height = 0;
		int tile = 0;
	};

	enum SignList { kBuoys, kFlagsRight, kFlagsLeft, kHazards, kSignLists };
	struct SignPlace {
		int x, y;
	};

	int tile(double x, double y) const;
	void updateJump(Jump &jump, double x, double y, double height, int length);
	void findSigns();
	void findEdge(double x1, double y1, double x2, double y2, int *left, int *right) const;
	void placeSigns();
	void movePlayer();
	void updateSounds();
	void showPlayer();
	void showSpray();
	void moveRival();
	void nextPathCell();
	void showRival();
	void loop(int slot, const char *name, bool on, int volume);

	const Kind &_kind;
	const bool _boats;
	Bytes _map, _ground, _sky;
	SpriteFile _riders, _signSprites[kSignLists];
	Actor _player, _shadow, _pointer, _rival, _rivalShadow;
	Actor _signs[kSignLists][kMaxSigns];
	Common::Array<SignPlace> _places[kSignLists];

	Camera _camera, _shown;
	double _throttle = 0, _speed = 0, _boost = 600;
	Jump _jump;
	bool _boosted = false;
	bool _tookOff = false, _landed = false; ///< Either of them, since the last tick
	int _lastTile = 0;
	int _oldMouseX = 320;
	int _look = 0;                 ///< What her sprite is doing: one of the animations that go on
	bool _startHeard = false;
	bool _loops[3] = {};
	int _sprayWake = 0, _wakeWake = 0;

	int _rivalX, _rivalY;
	double _rivalHeading, _oldRivalHeading;
	double _rivalBase = 0, _rivalSpeed = 0, _distance = 0;
	double _rivalSx = 0, _rivalSy = 0;
	int _turn = 0, _lean = 0, _oldLean = 0;
	bool _rivalStraight = false;
	Jump _rivalJump;
	Common::Array<SignPlace> _trail; ///< Where they've been, for tests
	uint _trailAt = 0;
	SignPlace _visited[kVisited];  ///< The cells of the track they've been to. The first is where they're going
};

/** The hang gliders. */
class Glider : public Chase {
public:
	Glider(DetectiveBarbieEngine &vm, bool practice, int level);
	Common::String describe() const override;

protected:
	void start() override;
	void tick() override;
	void draw() override;
	void chase() override;

private:
	enum { kWidth = 1920, kHeight = 960, kBirds = 3, kClouds = 4 };
	enum Who { kPlayer, kRival, kFirstBird, kFirstCloud = kFirstBird + kBirds, kGust = kFirstCloud + kClouds, kFlyers };

	/** An actor, and what it's up to. */
	struct Flyer : Actor {
		int due = 0;               ///< When it goes on
		int frameDue = 0;
		int way = 0;               ///< The one of nine ways it flies. 0 is straight ahead, then clockwise from up
		int wanted = 0;
		bool turned = false;       ///< Its animation has ended, so it can turn
		int along = 0;             ///< How far it has flown
	};

	bool isDue(const Flyer &a) const { return a.due < _time; }
	static void measure(Flyer &a);
	void turn(Flyer &a, int way);
	void fly(Flyer &a);
	bool animate(Flyer &a);
	void movePointer();
	void movePlayer();
	void movePlayerInView();
	void moveView(int dx, int dy);
	void shrinkView();
	void moveRival();
	int rivalWay(const Flyer &a);
	void moveFriend();
	void moveBird(Flyer &a);
	void moveCloud(Flyer &a);
	void newCloud(Flyer &a);
	void showCloud(Flyer &a);
	void moveGust();

	Bytes _picture;
	SpriteFile _sprites;
	Common::Rect _view;            ///< The part of the picture that's on the screen. It gets smaller
	Actor _pointer;
	Flyer _flyers[kFlyers];
	int _way = 0;                  ///< Where the pointer sends her
	bool _dive = false;            ///< Clicked
	int _diving = 0;               ///< Frames left
	int _push = 0;                 ///< By the gust
	bool _gusted = false;
	int _lift = 0;                 ///< From a cloud
	int _oldX = -1000;
	int _oldGap = 2500;            ///< The square of how far they were apart
	int _distance = 0;
	int _odds = 150;               ///< One in this many that the rival turns
};

} // End of namespace DetectiveBarbie

#endif
