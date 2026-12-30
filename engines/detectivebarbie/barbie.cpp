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

#include "common/events.h"
#include "common/system.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

// Where each way of facing starts in gen.s16
static const int kStanding[8] = { 23, 26, 29, 32, 35, 38, 42, 46 };
static const int kWalking[8] = { 50, 69, 88, 107, 126, 145, 180, 215 };

enum {
	kShadowShape = 253,
	kFidgetRight = 513,
	kFidgetLeft = 531,
	kLongWalk = 7000   ///< How long she stands before she fidgets
};

int DetectiveBarbieEngine::standing(int direction) {
	return kStanding[direction & 7];
}

int DetectiveBarbieEngine::walking(int direction) {
	return kWalking[direction & 7];
}

int DetectiveBarbieEngine::nextFacing(int from, int to) {
	const int turn = (to - from + 8) % 8;
	return turn == 0 ? from : (from + (turn <= 4 ? 1 : 7)) % 8;
}

void DetectiveBarbieEngine::spawnBarbie(const EntranceSpot &spot) {
	EntranceSpot at = spot;
	if (_loadedSpot.set) {
		at = { _loadedSpot.x, _loadedSpot.y, _loadedSpot.z, kStanding[_loadedSpot.facing & 7] };
		_loadedSpot.set = false;
	}
	_barbie = spawn(_place == kPlaceMaze ? &DetectiveBarbieEngine::actBarbieInMaze : &DetectiveBarbieEngine::actBarbie, _general, at.x, at.y, at.z, at.frame);
}

void DetectiveBarbieEngine::startBarbie(Actor &me) {
	me.p[8] = kAwayLeft;
	for (int i = 0; i < 8; i++) {
		if (me.pos == _general.next(kStanding[i]) || me.pos == kStanding[i])
			me.p[8] = i;
	}
	me.p[7] = _walkDir = me.p[8];
	me.shadow = _general.block(kShadowShape);
	me.shadowY = 137;
	me.draw = kInRoom;
	me.width = 60;
	me.height = 270;
	me.solidDepth = 1;
	me.scale = 192;
	_straightLeft = _diagonalLeft = 0;
	_straightStep = _diagonalStep = 0;
	_sideFrames = 0;
	_photoWanted = false;
	_stillSince = _now;
	_fidgeted = false;
	_lastSpot = Common::Point(me.x, me.y);
	_lastDepth = me.z;
	placeMouse(160, 360);
}

// Whether she has stood in one place long enough to fidget, once
bool DetectiveBarbieEngine::isBarbieBored(const Actor &me) {
	if (_lastSpot != Common::Point(me.x, me.y) || _lastDepth != me.z) {
		_stillSince = _now;
		_fidgeted = false;
	}
	_lastSpot = Common::Point(me.x, me.y);
	_lastDepth = me.z;
	if (_fidgeted || _now - _stillSince <= kLongWalk)
		return false;
	_fidgeted = true;
	return true;
}

// How far she gets in the next frame. The farther away, the slower.
void DetectiveBarbieEngine::measureStep(const Actor &me) {
	const double speed = _room.walkSpeed(me.scale, me.z, 12);
	_straightLeft += speed;
	_diagonalLeft += speed * 0.7071;
	_straightStep = (int)_straightLeft;
	_diagonalStep = (int)_diagonalLeft;
	_straightLeft -= _straightStep;
	_diagonalLeft -= _diagonalStep;
}

// A TV's remote moves the pointer from where the last event had it, and a warp doesn't make one there
void DetectiveBarbieEngine::placeMouse(int x, int y) {
	_mouse = Common::Point(x, y);
	_system->warpMouse(x, y);
	Common::Event event;
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse = _mouse;
	_eventMan->pushEvent(event);
}

void DetectiveBarbieEngine::centerMouse() {
	placeMouse(kScreenWidth / 2, kScreenHeight / 2);
}

// p0 to p2 are the walk in this frame, p7 is the way she last walked, p8 is the way
// she faces, and p9 is for counting
void DetectiveBarbieEngine::actBarbie(Actor &me) {
	Routine wayOut;
	ACTOR_BEGIN
	startBarbie(me);
	ACTOR_WAIT(1);

	for (;;) {
		if (_photoWanted) {
			ACTOR_CALL(actBarbiePhoto);
			_photoWanted = false;
			_stillSince = _now;
		}
		if (_controlsOff)
			ACTOR_CALL_ROUTINE(barbieWithoutControls(me));
		if (isBarbieBored(me))
			ACTOR_CALL(actBarbieFidget);

		if (_sideFrames)
			me.p[8] = _sideDir;

		if (me.p[7] != _walkDir) {
			_stillSince = _now;
			_fidgeted = false;
			// The way can change while she turns
			while (_walkDir != kNowhere && me.p[8] != _walkDir) {
				me.p[8] = nextFacing(me.p[8], _walkDir);
				if (me.p[8] != _walkDir) {
					me.show(kStanding[me.p[8]]);
					ACTOR_WAIT(80);
				}
			}
			me.p[7] = _walkDir;
			me.show(_walkDir == kNowhere ? kStanding[me.p[8]] : kWalking[_walkDir]);
		}

		wayOut = checkExits(me);
		if (_leaving)
			ACTOR_WAIT_FOREVER;
		if (wayOut)
			ACTOR_CALL_ROUTINE(wayOut);

		sidestep(me);
		me.step();
		measureStep(me);
		ACTOR_WAIT(1);
	}

	ACTOR_END
}

static Common::Point wayToWalk(int dir, int straight, int diagonal) {
	static const int8 kWays[8][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 1, -1 }, { 0, -1 }, { -1, -1 }, { -1, 0 }, { -1, 1 } };
	const int n = dir & 1 ? diagonal : straight;
	return Common::Point(kWays[dir][0] * n, kWays[dir][1] * n);
}

// Walks one frame. If something is in the way she goes around it for 7 frames.
void DetectiveBarbieEngine::sidestep(Actor &me) {
	const int x = me.x, y = me.y, z = me.z;
	const Common::Point way = _walkDir == kNowhere ? Common::Point() : wayToWalk(_walkDir, _straightStep, _diagonalStep);
	walk(me, way.x, way.y);

	if (_sideFrames) {
		_sideFrames--;
		return;
	}
	if (me.x != x || me.y != y || me.z != z || (!way.x && !way.y))
		return;

	_blockedDir = _walkDir;
	_sideFrames = 7;
	switch (_walkDir) {
	case kAway:
	case kFront:
		_sideDir = _mouse.x < 321 ? kLeft : kRight;
		break;
	case kRight:
	case kLeft:
		_sideDir = _mouse.y < 241 ? kAway : kFront;
		break;
	default: {
		// Try one way square to it. If that's blocked too, go the other.
		const int tryDir = (_walkDir + 6) % 8;
		const Common::Point side = wayToWalk(tryDir, _straightStep, _diagonalStep);
		walk(me, side.x, side.y);
		_sideDir = (me.x != x || me.z != z) ? tryDir : (_walkDir + 2) % 8;
		me.x = x;
		me.y = y;
		me.z = z;
	}
	}
	me.p[8] = _sideDir;
}

// Moves an actor along the ground, up and down stairs, and off edges
int DetectiveBarbieEngine::walk(Actor &me, int dx, int dz) {
	const Body body = { me.scale, me.width, me.height, me.solidDepth, 0, _bodyDown, 0 };
	if (!dx && !dz && !me.fallSpeed)
		return 0;

	const int falling = CLIP(me.fallSpeed + 1, 1, 20);
	if (me.fall) {
		const int drop = MIN(me.fall, falling);
		me.y += drop;
		me.fall -= drop;
		me.fallSpeed = falling;
		return 5;
	}

	int across = _room.across(dx);
	if (!across)
		across = dx > 0 ? 1 : dx < 0 ? -1 : 0;
	const int stair = MAX(1, _room.down(_stepUp));

	if (me.fallSpeed > 0) {
		// Caught on an edge, with a drop on the other side of her: slip off it
		const int deep = _room.depthStep();
		const struct {
			int blockedX, blockedZ, x, z, newZ;
		} edges[] = {
			{ 0, deep, 0, -deep, me.z / deep * deep - 1 },
			{ 0, -deep, 0, deep, (me.z / deep + 2) * deep - 1 },
			{ 3, 0, -3, 0, me.z },
			{ -3, 0, 3, 0, me.z }
		};
		for (const auto &edge : edges) {
			if (_room.isFree(body, me.x + edge.blockedX, me.y - stair, me.z + edge.blockedZ))
				continue;
			const int below = _room.roomBelow(body, me.x + edge.x, me.y, me.z + edge.z, stair * 2);
			if (below <= stair)
				continue;
			me.x += edge.x;
			me.z = edge.newZ;
			me.y += MIN(below, 5);
			me.fall = MAX(0, below - 5);
			me.fallSpeed = 1;
			return 5;
		}
	}

	if (me.fallSpeed) {
		// In the air
		const int drop = MAX(1, _room.down(falling));
		if (_room.isFree(body, me.x + across, me.y + drop, me.z + dz)) {
			me.x += across;
			me.y += drop;
			me.z += dz;
			me.fallSpeed = falling;
			return 3;
		}
		if (_room.isFree(body, me.x, me.y + drop, me.z)) {
			me.y += drop;
			me.fallSpeed = falling;
			return 3;
		}
		me.fallSpeed = 0;
		me.y += _room.roomBelow(body, me.x, me.y, me.z, drop); // Up by one if her feet are in the ground
		return 100;
	}

	// Lift her by a stair, and see how far she comes down again
	const int below = _room.roomBelow(body, me.x + across, me.y - stair, me.z + dz, stair * 2 + 1);
	if (below == -1)
		return 1;
	me.x += across;
	me.z += dz;
	if (below > stair * 2) {
		me.fallSpeed = 1;
		return 3;
	}
	// The first change the other way doesn't count, so she doesn't tremble on uneven ground
	const int change = below - stair;
	if (change && (change > 0) != _goingDown)
		_goingDown = !_goingDown;
	else
		me.y += CLIP(change, -5, 5);
	return 0;
}

void DetectiveBarbieEngine::actBarbieFidget(Actor &me) {
	ACTOR_BEGIN
	while (me.p[8] < kFrontRight || me.p[8] > kFrontLeft) {
		me.p[8] += me.p[8] < kFrontRight ? 1 : -1;
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(60);
	}
	if (me.p[8] == kFront)
		me.p[8] = kFrontLeft;
	me.show(me.p[8] == kFrontRight ? kFidgetRight : kFidgetLeft);
	ACTOR_END
}

void DetectiveBarbieEngine::actBarbieFaceTalker(Actor &me) {
	ACTOR_BEGIN
	{
		const Actor *talker = findActor(kIdTalker);
		me.p[9] = talker && me.x < talker->x ? kFrontRight : kFrontLeft;
	}
	while (me.p[8] != me.p[9]) {
		me.p[8] = nextFacing(me.p[8], me.p[9]);
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(40);
	}
	me.show(kStanding[me.p[8]]);
	while (_controlsOff)
		ACTOR_WAIT(30);
	me.p[7] = _walkDir = me.p[8];
	centerMouse();
	ACTOR_END
}

Routine DetectiveBarbieEngine::barbieWithoutControls(const Actor &me) const {
	enum { kPiano = 1206 };
	if (_conversation)
		return &DetectiveBarbieEngine::actBarbieFaceTalker;
	if (_place == kPlaceLibrary && _state.scene == kSceneCase)
		return &DetectiveBarbieEngine::actBarbieFirstScene;
	if (_place == kPlaceLibrary && _state.scene == kSceneThief)
		return &DetectiveBarbieEngine::actBarbieLastScene;
	if (_place == kPlaceBallroom && me.x >= kPiano)
		return &DetectiveBarbieEngine::actBarbieLeavePiano;
	return &DetectiveBarbieEngine::actBarbieStand;
}

// While something else goes on. In the library she stays as she came in. p9 is where she turns to.
void DetectiveBarbieEngine::actBarbieStand(Actor &me) {
	ACTOR_BEGIN
	me.p[9] = _place == kPlaceLibrary ? me.p[8] : _place == kPlaceBoathouse ? kFrontLeft : kFrontRight;
	while (me.p[8] != me.p[9]) {
		me.p[8] = nextFacing(me.p[8], me.p[9]);
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(40);
	}
	me.show(kStanding[me.p[8]]);
	while (_controlsOff)
		ACTOR_WAIT(50);
	if (_place != kPlaceLibrary && _place != kPlaceBoathouse)
		ACTOR_WAIT(500);
	me.p[7] = kNowhere;
	ACTOR_END
}

// She turns to the clue and photographs it. p3 is the way she turns to, p4 is the
// way she faced, and p5 counts frames.
void DetectiveBarbieEngine::actBarbiePhoto(Actor &me) {
	ACTOR_BEGIN
	me.p[4] = me.p[8];
	me.p[3] = me.x > _photoX ? (me.z < _photoZ ? kAwayLeft : kFrontLeft) : (me.z < _photoZ ? kAwayRight : kFrontRight);
	while (me.p[8] != me.p[3]) {
		me.p[8] = nextFacing(me.p[8], me.p[3]);
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(50);
	}
	me.show(me.p[3] == kAwayLeft ? 626 : me.p[3] == kFrontLeft ? 698 : me.p[3] == kAwayRight ? 601 : 673);
	ACTOR_WAIT(1000);
	me.p[5] = 1;
	while (me.step()) {
		if (me.p[5] == 12) {
			ACTOR_WAIT(1000);
			_flash = 2;
			_sound.playEffect("camera.wav");
		}
		me.p[5]++;
		ACTOR_WAIT(50);
	}
	ACTOR_WAIT(1500);
	while (me.p[8] != me.p[4]) {
		me.p[8] = nextFacing(me.p[8], me.p[4]);
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(50);
	}
	me.show(kStanding[me.p[8]]);
	me.p[7] = kNowhere;
	ACTOR_END
}

void DetectiveBarbieEngine::openDoor(int id) {
	if (Actor *door = findActor(id))
		door->p[0] = 0;
}

// The door goes to the next room when it's open
void DetectiveBarbieEngine::actWaitForDoor(Actor &me) {
	ACTOR_BEGIN
	me.show(kStanding[me.p[8]]);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

// Leaves the room, or returns what she has to do first
Routine DetectiveBarbieEngine::checkExits(Actor &me) {
	const int x = me.x, z = me.z;
	const bool goingAway = _walkDir == kAway || _walkDir == kAwayLeft || _walkDir == kAwayRight;
	int door = 0;
	switch (_place) {
	case kPlaceBallroom:
		if (x >= 2041 && z >= 485)
			leaveTo(kPlaceLobby, 0);
		else if (x < 352 && z > 114 && z < 250)
			leaveTo(kPlaceLanding, 2);
		else if (x >= 225 && x <= 372 && z >= 780)
			door = kIdKitchenDoor;
		else if (x > 1394 && x < 1559 && z > 876)
			door = kIdGameRoomDoor;
		break;

	case kPlaceLobby:
		if (x < 1206 && z > 790)
			leaveTo(kPlaceBallroom, 1);
		else if (x >= 1791 && z <= 220)
			leaveTo(kPlaceLanding, 3);
		else if (x < 931 && z > 515)
			leaveTo(kPlaceFrontDesk, 0);
		else if (x < 195 && z > 273 && z < 508)
			leaveTo(kPlaceFacade, 3);
		else if (x > 1399 && x < 1596 && z > 820)
			return &DetectiveBarbieEngine::actLeaveLobbyByLift;
		break;

	case kPlaceLanding:
		if (x >= 2362 && z >= 361)
			leaveTo(kPlaceLobby, 3);
		else if (x < 225 && z < 310)
			leaveTo(kPlaceBallroom, 3);
		else if (x >= 474 && x <= 600 && z >= 450 && goingAway)
			door = kIdHoneymoonDoor;
		else if (x >= 1269 && x <= 1383 && z >= 448 && goingAway)
			door = kIdLibraryDoor;
		else if (x > 2556 && z > 189)
			return &DetectiveBarbieEngine::actLeaveLandingByLift;
		break;

	case kPlaceBoathouse:
		if (x < 760 && z > 81 && goingAway)
			leaveTo(kPlaceBoats, 0);
		else if (x >= 2007)
			leaveTo(kPlaceFacade, 0);
		else if (x < 1141 && z > 224)
			leaveTo(kPlaceBalloon, 0);
		break;

	case kPlaceLibrary:
		if (x < 1 && z < 171)
			leaveTo(kPlaceLanding, 0);
		else if (x >= 1097 && x <= 1188 && z >= 345)
			return &DetectiveBarbieEngine::actClimbToAttic;
		else if (x > 1300 && z > 211)
			leaveTo(kPlaceStudy, 0);
		break;

	case kPlaceFacade:
		if (x < 178)
			leaveTo(kPlaceBoathouse, 0);
		else if (x >= 1045 && x <= 1126 && z >= 426)
			door = kIdFrontDoor;
		else if (x >= 1605 && z >= 514)
			leaveTo(kPlaceGreenhouse, 0);
		else if (x < 350 && z > 560)
			leaveTo(kPlaceBeach, 0);
		else if (x > 2001 && z > 260)
			return &DetectiveBarbieEngine::actLeaveForMaze;
		break;

	case kPlaceBeach:
		if (x >= 2070 && z >= 491)
			leaveTo(kPlaceBeachRacers, 0);
		else if (x < 1)
			leaveTo(kPlaceFacade, 2);
		else if (x >= 384 && x <= 662 && z <= 114)
			leaveTo(kPlaceKitchen, 1);
		else if (x > 190 && x < 352 && z > 267 && z < 303)
			return &DetectiveBarbieEngine::actBoardGondola;
		break;

	default:
		break;
	}
	if (!door)
		return nullptr;
	openDoor(door);
	return &DetectiveBarbieEngine::actWaitForDoor;
}

// p0 is the door's actor number, and p9 counts
void DetectiveBarbieEngine::actLeaveLobbyByLift(Actor &me) {
	ACTOR_BEGIN
	while (me.p[8] != kFront) {
		me.p[8] = nextFacing(me.p[8], kFront);
		me.show(kStanding[me.p[8]]);
		ACTOR_WAIT(40);
	}
	me.p[0] = findActor(kIdLiftDoor) - _actors;
	_actors[me.p[0]].p[0] = 1;
	ACTOR_WAIT(2000);
	me.shadow = nullptr;
	for (me.p[9] = 0; me.p[9] < 78; me.p[9]++) {
		me.y -= 3;
		_actors[me.p[0] + 1].y -= 3;
		ACTOR_WAIT(50);
	}
	_state.liftUpstairs = true;
	leaveTo(kPlaceLanding, 4);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

void DetectiveBarbieEngine::actLeaveLandingByLift(Actor &me) {
	ACTOR_BEGIN
	while (me.p[8] != kFront) {
		me.p[8] = nextFacing(me.p[8], kFront);
		me.show(kStanding[me.p[8]]);
		if (me.x < 2599)
			me.x += 10;
		else if (me.x >= 2659)
			me.x -= 10;
		ACTOR_WAIT(60);
	}
	me.p[0] = findActor(kIdLiftDoor) - _actors;
	_actors[me.p[0]].p[0] = 1;
	ACTOR_WAIT(2000);
	me.shadow = nullptr;
	for (me.p[9] = 0; me.p[9] < 77; me.p[9]++) {
		me.y += 3;
		_actors[me.p[0] + 1].y += 3;
		ACTOR_WAIT(50);
	}
	_state.liftUpstairs = false;
	leaveTo(kPlaceLobby, 5);
	ACTOR_WAIT_FOREVER;
	ACTOR_END
}

} // End of namespace DetectiveBarbie
