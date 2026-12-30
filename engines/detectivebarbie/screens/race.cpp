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

#include "common/system.h"
#include "common/textconsole.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/screens/chase.h"

namespace DetectiveBarbie {

/**
 * The beach racers and the boats. Both drive over a map of 640 by 480 cells, with 0, 0 in
 * its middle. A heading of 0 is along y, and it grows to the right. Whoever runs away
 * follows a trail of cells with the value 255. She wins if she's close behind after two
 * minutes, and loses at once if they get too far away.
 */

enum { kHorizon = 160, kCell = 32, kTrail = 255, kEndTime = 120000, kLostDistance = 6000, kWaitDistance = 4000, kNearDistance = 350 };
enum { kStraight = 320 };
enum Looks { kLookOther, kLookStraight, kLookLeft, kLookRight };
enum LoopSlots { kLoopGround, kLoopSlow, kLoopFast };

struct Race::Kind {
	const char *map, *ground, *sky, *music, *sprites, *signs[kSignLists];
	double x, y, heading, focal;
	int rivalX, rivalY;
	double rivalHeading;
	int startTime, practiceTime, rivalTime;
	double slack;                  ///< How much faster than time she can go
	double rivalBase;              ///< How fast they are at each level
	int nearEnough;
	int rampTiles[4], jumpLength, rivalJumpLength, rivalJumpHeight;
};

// The racers' focal length went up to 300 on a slow computer. On a fast one it's this
const Race::Kind Race::kRacers = {
	"track2.raw", "xbbmbak3.raw", "xatpbak1.raw", "bd2mus09.wav", "atv1.s16", { "bouy_no.spr", "flagr.spr", "flagl.spr", "hazard.spr" },
	-8545, -285, 2.569, 250, -8424, -426, 2.325, 10300, 6600, 9300, 18, 2.5, 1000, { 52, 129, 246, 159 }, 500, 500, 70
};

const Race::Kind Race::kBoats = {
	"track1.raw", "xbbmbak1.raw", "xbtpbak1.raw", "bd2mus10.wav", "boat.s16", { "bouy_no.spr", "mr.spr", "ml.spr", "ramp.s16" },
	-8396, 1758, -2.3, 250, -8761, 1219, -3.006, 3000, 3000, 2000, 30, 5, 1050, { 209, 201, 209, 209 }, 800, 600, 120
};

/** A racer's jump off a dune looks different from one off a ramp. */
enum { kDune = 52 };

static double turnedTo(double heading) {
	while (heading > M_PI)
		heading -= 2 * M_PI;
	while (heading < -M_PI)
		heading += 2 * M_PI;
	return heading;
}

void Race::Camera::project(double px, double py, double &sx, double &sy) const {
	const double ahead = sin(heading) * (px - x) + cos(heading) * (py - y);
	const double across = cos(heading) * (px - x) - sin(heading) * (py - y);
	double away = ahead / focal + 1;
	if (ABS(away) < 0.0001)
		away = 0.0001;
	sx = across / away + 320;
	sy = 380 - ahead / away;
}

void Race::Camera::unproject(double sx, double sy, double &px, double &py) const {
	const double up = 380 - sy;
	double left = focal - up;
	if (ABS(left) < 0.0001)
		left = 0.0001;
	const double ahead = up * focal / left, across = (sx - 320) * focal / left;
	px = x + sin(heading) * ahead + cos(heading) * across;
	py = y + cos(heading) * ahead - sin(heading) * across;
}

Race::Race(DetectiveBarbieEngine &vm, bool boats, bool practice, int level) : Chase(vm, practice, level), _kind(boats ? kBoats : kRacers), _boats(boats) {
	// The last row of the map comes first
	Bytes map;
	loadFile(_kind.map, map);
	if (map.size() < kMapWidth * kMapHeight)
		error("%s is too small", _kind.map);
	_map.resize(kMapWidth * kMapHeight);
	for (int y = 0; y < kMapHeight; y++)
		memcpy(&_map[y * kMapWidth], &map[(kMapHeight - 1 - y) * kMapWidth], kMapWidth);
	loadPicture(_kind.ground, 640, 480, _ground);
	loadPicture(_kind.sky, 1920, 160, _sky);
	_riders.load(_kind.sprites);
	for (int i = 0; i < kSignLists; i++) {
		_signSprites[i].load(_kind.signs[i]);
		for (Actor &sign : _signs[i]) {
			sign.sprites = &_signSprites[i];
			sign.show(i == kHazards && !_boats ? 2 : 0);
		}
	}
	for (Actor *a : { &_player, &_shadow, &_pointer, &_rival, &_rivalShadow })
		a->sprites = &_riders;

	_camera.x = _kind.x;
	_camera.y = _kind.y;
	_camera.heading = _kind.heading;
	_shown = _camera;
	_rivalX = _kind.rivalX;
	_rivalY = _kind.rivalY;
	_rivalHeading = _oldRivalHeading = _kind.rivalHeading;
	for (SignPlace &cell : _visited)
		cell = { 32768, 32768 };
	_visited[0].x = (int)(_rivalX / kCell + 3.6 * sin(_rivalHeading));
	_visited[0].y = (int)(_rivalY / kCell + 3.6 * cos(_rivalHeading));
}

Race::~Race() {
	for (int i = 0; i < 3; i++)
		loop(i, "", false, 0);
}

void Race::start() {
	_vm._sound.playMusic(_kind.music);
	if (_boats) {
		_vm._lines.say(kSayBoatsStart);
	} else {
		_vm._lines.say(kSayRacersStart, 0);
		if (!_practice)
			_vm._lines.say(kSayRacersStart, 1);
	}
	_pointer.y = 28;
	_pointer.z = 1;
	_player.x = _shadow.x = kStraight;
	_player.y = _shadow.y = 280;
	if (_boats) {
		_player.show(10);
		_player.z = 5;
		_shadow.show(85);          // The spray behind the boat
		_shadow.y = 290;
		_shadow.z = 100;
		_rival.show(_practice ? 262 : 173);
		_rivalShadow.show(350);    // And behind theirs
	} else {
		_player.show(0);
		_player.z = 50;
		_shadow.show(163);
		_shadow.z = 500;
		_shadow.alpha = 30;
		_rival.show(_practice ? 326 : 471);
		_rivalShadow.show(_practice ? 623 : 768);
		_rivalShadow.alpha = 30;
	}
	_player.draw = kOnScreen;
	_shadow.draw = _boats ? kHidden : kOnScreen;
}

int Race::tile(double x, double y) const {
	const int column = (int)x / kCell + kMapWidth / 2, row = (int)y / kCell + kMapHeight / 2;
	if (column < 0 || column >= kMapWidth || row < 0 || row >= kMapHeight)
		return kGround;
	return _map[row * kMapWidth + column];
}

// The way down goes below where it started, as in the original
void Race::updateJump(Jump &jump, double x, double y, double height, int length) {
	const int here = tile(x, y);
	jump.height = 0;
	if (!jump.on) {
		for (int ramp : _kind.rampTiles) {
			if (here == ramp) {
				jump.on = true;
				jump.time = 0;
				jump.tile = here;
				_lastTile = here;
				_tookOff = true;
				break;
			}
		}
	}
	if (!jump.on)
		return;
	jump.time += kTick;
	const double half = length / 2.0;
	if (jump.time > length) {
		jump.on = false;
		_landed = true;
	} else if (jump.time < half) {
		jump.height = jump.time * height / half;
	} else {
		jump.height = (half - jump.time) * height / half;
	}
}

void Race::tick() {
	_shown = _camera;
	placeSigns();
	movePlayer();

	_pointer.draw = kOnScreen;
	_pointer.x = CLIP(_mouseX, 25, 615);
	const int way = _pointer.x < 220 ? 0 : _pointer.x < 421 ? 1 : 2;
	static const int kPointers[2][3] = { { 620, 616, 618 }, { 345, 343, 348 } };
	_pointer.show(kPointers[_boats][way]);

	moveRival();
	showRival();
	if (_time > kEndTime && _result == kRunning)
		_result = _distance < _kind.nearEnough ? kWon : kLost;
}

// Which cells of the map are in view, and what stands on them
void Race::findSigns() {
	static const int kCorners[4][2] = { { 0, kHorizon }, { 639, kHorizon }, { 639, 479 }, { 0, 479 } };
	double x[4], y[4];
	for (int i = 0; i < 4; i++)
		_camera.unproject(kCorners[i][0], kCorners[i][1], x[i], y[i]);
	int left[kMapHeight], right[kMapHeight];
	for (int row = 0; row < kMapHeight; row++) {
		left[row] = 30000;
		right[row] = -30000;
	}
	for (int i = 0; i < 4; i++)
		findEdge(x[i], y[i], x[(i + 1) % 4], y[(i + 1) % 4], left, right);

	for (auto &list : _places)
		list.clear();
	for (int row = 0; row < kMapHeight; row++) {
		if (left[row] >= right[row])
			continue;
		for (int column = left[row]; column <= right[row]; column++) {
			SignList list;
			switch (_map[row * kMapWidth + column + kMapWidth / 2]) {
			case 3:
				list = kFlagsLeft;
				break;
			case 5:
				list = kBuoys;
				break;
			case 6:
				list = kFlagsRight;
				break;
			case 10:
			case 26:
			case 57:
			case 118:
			case 209:
			case 249:
				list = kHazards;
				break;
			default:
				continue;
			}
			if (_places[list].size() < kMaxSigns)
				_places[list].push_back({ column * kCell, (row - kMapHeight / 2) * kCell });
		}
	}
}

void Race::findEdge(double x1, double y1, double x2, double y2, int *left, int *right) const {
	x1 /= kCell;
	x2 /= kCell;
	y1 = y1 / kCell + kMapHeight / 2;
	y2 = y2 / kCell + kMapHeight / 2;
	if (y2 < y1) {
		SWAP(x1, x2);
		SWAP(y1, y2);
	}
	for (double along = 0; along < y2 - y1; along++) {
		const int row = (int)(y1 + along);
		if (y1 + along < 0 || row >= kMapHeight)
			continue;
		const int x = (int)CLIP(x1 + along * (x2 - x1) / (y2 - y1), -319.0, 319.0);
		left[row] = MIN(left[row], x);
		right[row] = MAX(right[row], x);
	}
}

void Race::placeSigns() {
	for (int list = 0; list < kSignLists; list++) {
		for (int i = 0; i < kMaxSigns; i++) {
			Actor &sign = _signs[list][i];
			hide(sign);
			if (i >= (int)_places[list].size())
				continue;
			const SignPlace &at = _places[list][i];
			double x, y;
			_shown.project(at.x, at.y, x, y);
			if (x <= -255 || x >= 895 || y <= -255 || y >= 735)
				continue;
			sign.draw = kOnScreen;
			sign.x = (int)x;
			sign.y = (int)y;
			sign.z = (int)(500 - y);
			if (list != kHazards) {
				sign.scale = (int)((y - kHorizon) * (list != kBuoys ? 1 : _boats ? 3 : 2) + (_boats ? 5 : 15));
				if (_vm.chance(100 / kTick))
					sign.step();
			} else if (_boats) {
				const int turn = _time / 100 % 10 * 2;
				switch (tile(at.x, at.y)) {
				case 118:
					sign.show(turn + 48);
					sign.scale = (int)((y - kHorizon) * 3);
					break;
				case 209:
					sign.show(0);
					sign.scale = (int)(y - kHorizon);
					break;
				case 249:
					sign.show(turn + 26);
					sign.scale = (int)((y - kHorizon) * 3);
					break;
				default:
					break;
				}
			} else {
				sign.scale = (int)(y - kHorizon + 15);
				switch (tile(at.x, at.y)) {
				case 10:
					sign.show(2);
					break;
				case 26:
					sign.show(14);
					break;
				case 57:
					sign.show(0);
					break;
				case 209:
					sign.show(4);
					break;
				default:
					break;
				}
			}
		}
	}
}

void Race::movePlayer() {
	// The faster she goes, the farther she sees
	if (_boats) {
		_camera.focal = _kind.focal;
		if (_throttle > 0.5 && _throttle < 0.8)
			_camera.focal += (_throttle - 0.5) * 83;
		else if (_throttle >= 0.8)
			_camera.focal += (0.2 - (_throttle - 0.8)) * 125;
		_camera.focal += sin(_time / 500.0) * 10;
	}

	const bool onGround = tile(_camera.x, _camera.y) == kGround;
	if (_boats) {
		_jump.height = 0;
		if (_jump.on || _throttle > 0.5)
			updateJump(_jump, _camera.x, _camera.y, 50, _kind.jumpLength);
		if (_jump.height > 0 && !_boosted) {
			_boosted = true;
			_boost *= 1.1;
		} else if (_jump.height == 0) {
			_boosted = false;
		}
	}
	if (_throttle > 0.05 && !_startHeard) {
		_startHeard = true;
		_vm._sound.playEffect(_boats ? "boatstart.wav" : "start.wav");
	} else if (_throttle == 0) {
		_startHeard = false;
	}
	loop(kLoopSlow, _boats ? "boatspeed1.wav" : "motorspeed1.wav", _throttle > 0.1 && _throttle < 0.8 && !onGround, _practice ? -750 : -250);
	const bool fast = _throttle > 0.8 && (!_boats || _throttle < 0.9) && !onGround;
	if (fast && !_loops[kLoopFast])
		_vm._sound.playEffect(_boats ? "boatstart.wav" : "start.wav", _practice ? -750 : 0);
	loop(kLoopFast, _boats ? "boatspeed2.wav" : "motorspeed2.wav", fast, _boats ? -750 : _practice ? -950 : -750);
	// The original asks for "offtrtack.wav", so it's silent there
	loop(kLoopGround, _boats ? "boatshallows.wav" : "offtrack.wav", onGround, 0);
	updateSounds();
	findSigns();

	_oldMouseX = _player.p[0];
	_player.p[0] = _boats && _throttle < 0.1 ? kStraight : _mouseX;
	showPlayer();

	if (!_button)
		_throttle = MAX(0.0, _throttle - kTick / 2000.0);
	else if (_time > (_practice ? _kind.practiceTime : _kind.startTime))
		_throttle = MIN(1.0, _throttle + kTick / 2000.0);
	auto slowDown = [&]() {
		if (onGround)
			_throttle = MAX(0.2, _throttle - kTick * 0.002);
	};
	if (!_boats)
		slowDown();
	_speed = kTick * _boost * _throttle / 1000;
	if (_speed >= kTick / 2.0 + _kind.slack)
		_speed = kTick / 2.0 + _kind.slack - 1;
	if (_boats)
		slowDown();

	auto turn = [&]() {
		_camera.heading = turnedTo(_camera.heading + (_mouseX - kStraight) / (1000.0 / kTick * 120) * _throttle);
	};
	auto move = [&]() {
		_camera.x += sin(_camera.heading) * _speed;
		_camera.y += cos(_camera.heading) * _speed;
	};
	if (_boats) {
		move();
		if (_throttle > 0.1)
			turn();
	} else {
		turn();
		_jump.height = 0;
		if (_jump.on || _throttle > 0.5)
			updateJump(_jump, _camera.x, _camera.y, 210, _kind.jumpLength);
		if (_jump.height > 0 && !_boosted) {
			_boosted = true;
			_boost = _jump.tile == kDune ? _boost * 1.15 : MAX(600.0, _boost * 0.65);
		} else if (_jump.height == 0) {
			_boosted = false;
		}
		move();
	}
	if (tile(_camera.x, _camera.y) == kGround)
		_boost = 600;
	if (_boats)
		showSpray();
}

void Race::loop(int slot, const char *name, bool on, int volume) {
	if (on == _loops[slot])
		return;
	_loops[slot] = on;
	if (on)
		_vm._sound.playLoop(slot, name, volume);
	else
		_vm._sound.stopLoop(slot);
}

// Theirs and hers sound the same
void Race::updateSounds() {
	if (_tookOff) {
		_vm._sound.playEffect(_boats ? "boatjump.wav" : "jumpdunes.wav");
		if (_practice)
			_vm._lines.say(_boats ? kSayBoatsJump : kSayRacersJump);
	}
	if (_landed) {
		if (_boats) {
			_vm._sound.playEffect("splash01.wav");
			_vm._sound.playEffect("boatstart.wav");
		} else if (_lastTile != kDune) {
			_vm._sound.playEffect("landing.wav", -500);
		}
	}
	_tookOff = _landed = false;
}

// She leans with the mouse
void Race::showPlayer() {
	const int m = _player.p[0];
	_player.y = (int)(280 - _jump.height);
	if (_boats) {
		if (m < 300) {
			_player.show((15 - m / 19) * 2 + 21);
			_look = kLookOther;
		} else if (m > 340) {
			_player.show((m - 340) / 20 * 2 + 53);
			_look = kLookOther;
		} else if (_look != kLookStraight) {
			_player.show(10);
			_look = kLookStraight;
		} else if (_time % 5 == 0) {
			_player.step();
		}
		return;
	}

	_shadow.y = _player.y;
	if (_jump.on) {
		const int n = CLIP((int)(_jump.time / kTick + 0.5), 0, 9) * 2;
		_player.show(n + (_jump.tile == kDune ? 35 : 13));
		_shadow.show(n + (_jump.tile == kDune ? 198 : 176));
		_player.y = _shadow.y = 280;
		_look = kLookOther;
		return;
	}
	int look = kLookOther, player = -1, shadow = -1;
	if (m < 100) {
		look = kLookLeft;
		player = 77;
		shadow = 240;
	} else if (m < 250) {
		const int n = (m - 100) / 20;
		if (m < _oldMouseX) {
			player = (9 - n) * 2 + 57;
			shadow = (9 - n) * 2 + 220;
		} else if (m > _oldMouseX) {
			player = n * 2 + 90;
			shadow = n * 2 + 253;
		}
	} else if (m <= 390) {
		look = kLookStraight;
		player = 0;
		shadow = 163;
	} else if (m < 540) {
		const int n = (m - 340) / 20;
		if (m > _oldMouseX) {
			player = n * 2 + 110;
			shadow = n * 2 + 273;
		} else if (m < _oldMouseX) {
			player = (9 - n) * 2 + 143;
			shadow = (9 - n) * 2 + 306;
		}
	} else {
		look = kLookRight;
		player = 130;
		shadow = 293;
	}
	if (player < 0)
		return;                    // She stays as she is
	if (look == kLookOther || look != _look) {
		_player.show(player);
		_shadow.show(shadow);
	} else if (look != kLookStraight || _time % 5 == 0) {
		_player.step();
		_shadow.step();
	}
	_look = look;
}

void Race::showSpray() {
	if (_time < _sprayWake)
		return;
	_sprayWake = _time + (int)((1.1 - _throttle) * 100);
	const int m = _player.p[0];
	_shadow.draw = _speed >= 0.4 && !_boosted ? kOnScreen : kHidden;
	_shadow.y = 490;
	_shadow.x = m < 300 ? 370 - m / 6 : m < 341 ? kStraight : kStraight - m / 20;
	_shadow.step();
}

void Race::moveRival() {
	const double dx = _camera.x - _rivalX, dy = _camera.y - _rivalY;
	_distance = sqrt(dx * dx + dy * dy);
	if (_time > (_practice ? _kind.rivalTime + _kind.practiceTime - _kind.startTime : _kind.rivalTime)) {
		if (_distance > kLostDistance)
			_result = kLost;
		if (_distance > kWaitDistance) {
			_rivalSpeed = 0;
		} else {
			if (_distance < kNearDistance)
				_rivalBase += _rivalBase < _speed ? 1 : _rivalBase > _speed ? -1 : 0;
			else if (_rivalBase > (_level + 1) * _kind.rivalBase)
				_rivalBase--;
			_rivalSpeed = kTick / 2.0 + _rivalBase;
		}
		enum { kFarEnough = 7 };
		const int x = _rivalX / kCell, y = _rivalY / kCell;
		auto far = [&]() {
			const int ax = _visited[0].x - x, ay = _visited[0].y - y;
			return (int)sqrt((double)(ax * ax + ay * ay)) >= kFarEnough;
		};
		while (!far())
			nextPathCell();
		_rivalHeading = atan2((double)(_visited[0].x - x), (double)(_visited[0].y - y));
	}
	_rivalX += (int)(sin(_rivalHeading) * _rivalSpeed);
	_rivalY += (int)(cos(_rivalHeading) * _rivalSpeed);
	_camera.project(_rivalX, _rivalY, _rivalSx, _rivalSy);

	// They lean into a turn, and take a while to sit up again
	_turn += (int)(kTick * 25.0 * (_rivalHeading - _oldRivalHeading));
	_oldRivalHeading = _rivalHeading;
	if (ABS(_turn) > kTick) {
		_lean += _turn > 0 ? kTick : -kTick;
		_turn += _turn > 0 ? -(kTick / 2) : kTick / 2;
	} else {
		_lean += _turn;
		_turn = 0;
	}
	_lean = CLIP(_lean, 0, 640);
	if (_lean > kStraight)
		_lean = MAX<int>(kStraight, _lean - kTick / 2);
	else if (_lean && _lean < kStraight)
		_lean = MIN<int>(kStraight, _lean + kTick / 2);

	_rivalJump.height = _boats && !_rivalJump.on && _rivalBase <= 0.3 ? 0 : _rivalJump.height;
	if (!_boats || _rivalJump.on || _rivalBase > 0.3)
		updateJump(_rivalJump, _rivalX, _rivalY, (kHorizon - _rivalSy) * _kind.rivalJumpHeight / 320 + 1, _kind.rivalJumpLength);
}

// Looks around where they were going, farther and farther, for the next cell of the trail
void Race::nextPathCell() {
	for (int size = 1; size < kMapWidth; size++) {
		for (int y = _visited[0].y - size; y <= _visited[0].y + size; y++) {
			for (int x = _visited[0].x - size; x <= _visited[0].x + size; x++) {
				if (x <= -kMapWidth / 2 || x >= kMapWidth / 2 || y <= -kMapHeight / 2 || y >= kMapHeight / 2)
					continue;
				if (_map[(y + kMapHeight / 2) * kMapWidth + x + kMapWidth / 2] != kTrail)
					continue;
				bool visited = false;
				for (const SignPlace &cell : _visited)
					visited |= cell.x == x && cell.y == y;
				if (visited)
					continue;
				memmove(&_visited[1], &_visited[0], sizeof(_visited) - sizeof(_visited[0]));
				_visited[0] = { x, y };
				return;
			}
		}
	}
	error("The trail ends");
}

void Race::showRival() {
	const double down = _rivalSy - kHorizon;
	const bool seen = _rivalSx > -255 && _rivalSx < 895 && down > 0 && _rivalSy < 735;
	_rival.draw = _rivalShadow.draw = seen ? kOnScreen : kHidden;

	const int straight = _boats ? (_practice ? 262 : 173) : _practice ? 326 : 471;
	const int left = _boats ? (_practice ? 339 : 250) : _practice ? 383 : 528;
	const int right = _boats ? (_practice ? 273 : 184) : _practice ? 418 : 563;
	enum { kToShadow = 297 };
	int look = straight;
	if (_lean < 300)
		look = left - _lean / (_boats ? 19 : 30) * 2;
	else if (_lean > 340)
		look = right + (_lean - 340) / (_boats ? 20 : 30) * 2;
	if (look != straight || !_rivalStraight) {
		_rival.show(look);
		if (!_boats)
			_rivalShadow.show(look + kToShadow);
	} else if (_time % 5 == 0) {
		_rival.step();
		if (!_boats)
			_rivalShadow.step();
	}
	_rivalStraight = look == straight;

	_rival.x = (int)_rivalSx;
	_rival.y = (int)(_rivalSy - _rivalJump.height - down * 140 / 320);
	if (!_boats) {
		_rival.scale = (int)(down * 1.4 + 15);
		_rival.z = MAX(51, 500 - (_rival.y + _rival.scale * 190 / 256));
		_rivalShadow.x = _rival.x;
		_rivalShadow.y = _rival.y;
		_rivalShadow.scale = (int)(down * 1.3 + 15);
		_rivalShadow.z = 70;
		return;
	}
	_rival.scale = (int)(down * 1.3);
	_rival.z = 8;
	if (_rivalJump.height > 0)
		hide(_rivalShadow);
	if (_time < _wakeWake)
		return;
	_wakeWake = _time + (int)((1.4 - _throttle) * 100);
	auto side = [](int lean) { return lean < 120 ? 0 : lean < 521 ? 1 : 2; };
	if (side(_lean) == side(_oldLean))
		_rivalShadow.step();
	else
		_rivalShadow.show(350);
	_oldLean = _lean;
	_rivalShadow.x = _rival.x;
	_rivalShadow.y = (int)(_rivalSy + down / 1.75 - down * 140 / 320);
	_rivalShadow.scale = (int)(down + 5);
	_rivalShadow.z = 500;
}

void Race::draw() {
	enum { kSkyRows = 159, kSkyWidth = 1920, kFirstRow = 157 };
	Graphics::Surface &screen = _vm._screen;
	const uint16 *sky = (const uint16 *)&_sky[0] + (int)((_shown.heading + M_PI) * (kSkyWidth / (2 * M_PI)));
	const uint16 *skyEnd = (const uint16 *)(&_sky[0] + _sky.size()) - kScreenWidth;
	for (int y = 0; y < kSkyRows; y++, sky += kSkyWidth)
		memcpy(screen.getBasePtr(0, y), MIN(sky, skyEnd), kScreenWidth * 2);
	// The ground only looks as if it moved
	const int shift = _boats || _throttle > 0.2 ? (_time >> 7 & 63) << 4 : 0;
	const uint16 *ground = (const uint16 *)&_ground[0] + kFirstRow * kScreenWidth + shift;
	for (int y = kSkyRows; y < kScreenHeight; y++, ground += kScreenWidth)
		memcpy(screen.getBasePtr(0, y), ground, kScreenWidth * 2);

	Common::Array<Actor *> sprites;
	for (auto &list : _signs) {
		for (Actor &sign : list) {
			if (sign.draw != kHidden)
				sprites.push_back(&sign);
		}
	}
	for (Actor *a : { &_player, &_shadow, &_pointer, &_rival, &_rivalShadow }) {
		if (a->draw != kHidden)
			sprites.push_back(a);
	}
	drawSprites(sprites);
}

// Goes where they went, slows down in turns, and doesn't overtake them
void Race::chase() {
	enum { kAhead = 200, kClose = 300, kFastEnough = 20 };
	_trail.push_back({ _rivalX, _rivalY });
	auto distance = [&](uint i) { return hypot(_trail[i].x - _camera.x, _trail[i].y - _camera.y); };
	for (uint i = _trailAt; i < _trail.size(); i++) {
		if (distance(i) < distance(_trailAt))
			_trailAt = i;
	}
	uint at = _trailAt;
	while (at + 1 < _trail.size() && distance(at) < kAhead)
		at++;
	const double ahead = turnedTo(atan2(_trail[at].x - _camera.x, _trail[at].y - _camera.y) - _camera.heading);
	_mouseX = CLIP((int)(kStraight + ahead * 640), 0, 639);
	_button = _distance > kClose && _speed < kFastEnough && (ABS(ahead) < 0.4 || _throttle < 0.5);
}

Common::String Race::describe() const {
	return Common::String::format("%d throttle %.3f speed %.3f boost %.1f at %.1f %.1f heading %.4f tile %d jump %.1f | rival %d %d heading %.4f base %.1f distance %.0f lean %d jump %.1f on screen %.1f %.1f",
		_time, _throttle, _speed, _boost, _camera.x, _camera.y, _camera.heading, tile(_camera.x, _camera.y), _jump.height,
		_rivalX, _rivalY, _rivalHeading, _rivalBase, _distance, _lean, _rivalJump.height, _rivalSx, _rivalSy);
}

} // End of namespace DetectiveBarbie
