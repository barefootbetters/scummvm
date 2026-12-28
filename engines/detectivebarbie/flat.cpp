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
 * Barbie and the pointer in the rooms that are one screen. She has one place to stand
 * in each. An arrow sends her along a straight way out, and she walks back when it's gone.
 */

enum Edge {
	kTop = 1,
	kRightEdge = 2,
	kBottom = 4,
	kLeftEdge = 8
};

/** A way out of a room. */
struct FlatWay {
	Direction arrow;           ///< What the pointer says
	byte picture;              ///< Its frame in gen.s16
	byte edges;                ///< Where on the screen the pointer turns into it
	bool needsOpening;         ///< It's not there until _wayOpen
	Direction face;
	int dx, dy, dscale;        ///< Each frame
	int end;                   ///< She's out when she's past this x, or y if she only goes up
	int turn;                  ///< Which way she turns around: 1 is clockwise
};

struct FlatRoom {
	int place;
	int x, y, z, scale;
	Direction face;            ///< When she stands there
	Direction listen;          ///< While someone talks
	FlatWay ways[3];
};

static const FlatRoom kRooms[] = {
	{ kPlaceStudy, 423, 257, 50, 208, kFront, kFront, {
		{ kRight, 7, kRightEdge, false, kRight, 9, 0, 0, 550, 1 }
	} },
	{ kPlaceGreenhouse, 360, 278, 50, 173, kFront, kFrontRight, {
		{ kAwayRight, 3, kTop, false, kAway, 0, -1, -5, 263, 1 }
	} },
	{ kPlaceFrontDesk, 73, 289, 10, 282, kFront, kFrontRight, {
		{ kFrontLeft, 13, kLeftEdge | kBottom, false, kFrontLeft, -10, 1, 1, -39, -1 }
	} },
	{ kPlaceHoneymoonSuite, 185, 245, 10, 169, kFrontRight, kFrontRight, {
		{ kLeft, 16, kLeftEdge, false, kAwayLeft, -7, -1, -3, 85, -1 }
	} },
	{ kPlaceGazebo, 336, 239, 100, 159, kFrontRight, kFrontRight, {
		{ kAwayLeft, 19, kLeftEdge | kTop, false, kAwayLeft, -7, -1, -3, 256, -1 }
	} },
	{ kPlaceLighthouseInside, 345, 309, 10, 256, kFront, kFrontRight, {
		{ kFrontRight, 9, kRightEdge | kBottom, false, kRight, 10, 0, 0, 520, 1 }
	} },
	{ kPlaceKitchen, 353, 222, 50, 207, kFrontLeft, kFrontLeft, {
		{ kLeft, 16, kLeftEdge, false, kLeft, -9, 0, 0, 141, -1 },
		{ kRight, 7, kRightEdge, false, kRight, 9, 0, 0, 495, 1 },
		{ kAway, 3, kTop, true, kAwayLeft, -4, -1, -2, 197, -1 }
	} },
	{ kPlaceAttic, 231, 254, 130, 128, kFront, kFront, {
		{ kAway, 3, kTop, false, kAway, 0, -1, -2, 235, -1 },
		{ kFront, 11, kBottom, false, kFrontRight, 4, 2, 3, 354, -1 },
		{ kLeft, 16, kLeftEdge, true, kLeft, -6, 0, 0, 101, -1 }
	} },
	{ kPlaceGameRoom, 300, 292, 100, 175, kFront, kAwayRight, {
		{ kAway, 3, kTop, true, kAway, 0, -1, -2, 270, -1 },
		{ kRight, 7, kRightEdge, false, kRight, 7, 0, 0, 609, -1 },
		{ kLeft, 16, kLeftEdge, false, kLeft, -7, 0, 0, 206, -1 }
	} },
	{ kPlaceLauncher, 172, 330, 10, 294, kFront, kFront, {
		{ kLeft, 16, kLeftEdge, false, kLeft, -10, 0, 0, -40, -1 }
	} },
	// Its arrows aren't at the edges
	{ kPlaceLighthouse, 277, 275, 50, 131, kFront, kFront, {
		{ kLeft, 16, 0, false, kFrontLeft, -5, 1, 1, 51, -1 },
		{ kRight, 7, 0, false, kAwayRight, 5, -1, -1, 530, 1 },
		{ kAway, 3, 0, false, kAway, -1, -1, -1, 204, -1 }
	} }
};

/** Where she comes in, if she doesn't start where she stands. */
static const struct {
	int place, entrance;
	int x, y, scale;
	Direction way;
} kComingIn[] = {
	{ kPlaceKitchen, 1, 137, 222, 207, kLeft },
	{ kPlaceAttic, 1, 355, 316, 221, kFront },
	{ kPlaceGameRoom, 1, 615, 292, 175, kRight },
	{ kPlaceLighthouse, 1, 492, 232, 88, kRight },
	{ kPlaceLighthouse, 2, 205, 203, 59, kAway }
};

const FlatRoom &DetectiveBarbieEngine::flatRoom(int place) {
	for (const FlatRoom &room : kRooms) {
		if (room.place == place)
			return room;
	}
	error("Place %d isn't one screen", place);
}

const FlatWay *DetectiveBarbieEngine::flatWay(const FlatRoom &room, int direction) {
	for (const FlatWay &way : room.ways) {
		if (way.picture && way.arrow == direction)
			return &way;
	}
	return nullptr;
}

// The pointer's arrows
void DetectiveBarbieEngine::pointAcross(Actor &me) {
	enum { kNear = 30, kFarRight = 610, kFarDown = 450, kStill = 180 };
	const FlatRoom &room = flatRoom(_place);
	const FlatWay *found = nullptr;
	if (_toolInHand >= 0)
		return;
	if (_place == kPlaceLighthouse) {
		// Around the middle of the screen, from straight down to the right and on
		const int x = me.x - kScreenWidth / 2, y = me.y - kScreenHeight / 2;
		if (x * x + y * y > kStill * kStill) {
			double angle = atan2((double)x, (double)y) * 180 / M_PI;
			if (angle < 0)
				angle += 360;
			if (angle > 45 && angle < 135)
				found = flatWay(room, kRight);
			else if (angle >= 135 && angle < 240)
				found = flatWay(room, kAway);
			else if (angle >= 240 && angle < 337.5)
				found = flatWay(room, kLeft);
		}
	} else {
		const int edges = (me.y <= kNear ? kTop : 0) | (me.x >= kFarRight ? kRightEdge : 0) | (me.y >= kFarDown ? kBottom : 0) | (me.x <= kNear ? kLeftEdge : 0);
		for (const FlatWay &way : room.ways) {
			if (!found && (way.edges & edges) && (_wayOpen || !way.needsOpening))
				found = &way;
		}
	}
	me.show(found ? found->picture : 0);
	me.alpha = found ? 200 : 255;
	if (found) {
		_walkDir = found->arrow;
		me.x = CLIP<int>(me.x, kNear, kFarRight);
		me.y = CLIP<int>(me.y, kNear, kFarDown);
	}
}

void DetectiveBarbieEngine::spawnFlatBarbie(int entrance) {
	const FlatRoom &room = flatRoom(_place);
	_barbie = spawn(&DetectiveBarbieEngine::actFlatBarbie, _general, room.x, room.y, room.z, standing(room.face));
	Actor &barbie = _actors[_barbie];
	barbie.scale = room.scale;
	barbie.p[8] = room.face;
	if (!_loadedSpot.set) {
		for (const auto &in : kComingIn) {
			if (in.place == _place && in.entrance == entrance) {
				const FlatWay *way = flatWay(room, in.way);
				barbie.x = in.x;
				barbie.y = in.y;
				barbie.scale = in.scale;
				barbie.p[0] = way - room.ways + 1;
				barbie.p[1] = -1;
				barbie.p[8] = (way->face + 4) & 7;
				barbie.show(walking(barbie.p[8]));
			}
		}
	}
	if (_place == kPlaceKitchen && !entrance && !_loadedSpot.set) {
		// She starts out turned to the chef, but moves as if she wasn't
		barbie.show(standing(kLeft));
	}
	_loadedSpot.set = false;
}

// p0 is the way she's on, from 1, or 0 where she stands. p1 is 1 on her way out and -1 on
// her way back, p2 is the way the arrow says, and p8 is the way she faces.
void DetectiveBarbieEngine::actFlatBarbie(Actor &me) {
	const FlatRoom &room = flatRoom(_place);
	Routine wayOut;
	ACTOR_BEGIN
	me.draw = kInRoom;
	me.width = 60;
	me.height = 270;
	_photoWanted = false;
	_walkDir = kNowhere;
	centerMouse();
	ACTOR_WAIT(1);

	for (;;) {
		if (_walkDir == kNowhere && _photoWanted) {
			ACTOR_CALL(actBarbiePhoto);
			_photoWanted = false;
			if (me.p[0])
				me.show(walking(me.p[8]));
		}
		if (_controlsOff && !me.p[0])
			ACTOR_CALL(actFlatWait);

		{
			const FlatWay *way = _controlsOff ? nullptr : flatWay(room, _walkDir);
			me.p[2] = way ? way - room.ways + 1 : 0;
		}
		if (!me.p[0]) {
			if (me.p[2]) {
				me.p[0] = me.p[2];
				me.p[1] = 1;
				me.p[9] = room.ways[me.p[0] - 1].face;
				me.p[6] = (me.p[9] - me.p[8] + 8) % 8;
				me.p[6] = me.p[6] == 4 ? -room.ways[me.p[0] - 1].turn : me.p[6] < 4 ? 1 : -1;
				ACTOR_CALL(actFlatTurn);
			}
		} else if ((me.p[2] == me.p[0]) != (me.p[1] > 0)) {
			// Changes her mind
			me.p[1] = -me.p[1];
			me.p[9] = (me.p[8] + 4) & 7;
			me.p[6] = -me.p[1] * room.ways[me.p[0] - 1].turn;
			ACTOR_CALL(actFlatTurn);
		} else {
			{
				const FlatWay &way = room.ways[me.p[0] - 1];
				me.x += me.p[1] * way.dx;
				me.y += me.p[1] * way.dy;
				me.scale += me.p[1] * way.dscale;
				if (me.p[1] < 0 && (way.dx > 0 ? me.x <= room.x : way.dx < 0 ? me.x >= room.x : me.y >= room.y)) {
					me.x = room.x;
					me.y = room.y;
					me.scale = room.scale;
					me.p[0] = 0;
				}
			}
			if (!me.p[0]) {
				if (!me.p[2]) {
					me.p[9] = room.face;
					me.p[6] = (me.p[9] - me.p[8] + 8) % 8 <= 4 ? 1 : -1;
					ACTOR_CALL(actFlatTurn);
					me.show(standing(me.p[8]));
				}
			} else if (me.p[1] > 0) {
				wayOut = flatExit(me);
				if (_leaving)
					ACTOR_WAIT_FOREVER;
				if (wayOut)
					ACTOR_CALL_ROUTINE(wayOut);
			}
		}
		me.step();
		ACTOR_WAIT(50);
	}
	ACTOR_END
}

// Turns to p9 by p6 at a time, and sets off
void DetectiveBarbieEngine::actFlatTurn(Actor &me) {
	ACTOR_BEGIN
	while (me.p[8] != me.p[9]) {
		me.p[8] = (me.p[8] + me.p[6]) & 7;
		if (me.p[8] != me.p[9]) {
			me.show(standing(me.p[8]));
			ACTOR_WAIT(50);
		}
	}
	me.show(walking(me.p[8]));
	ACTOR_END
}

void DetectiveBarbieEngine::actFlatWait(Actor &me) {
	ACTOR_BEGIN
	me.show(standing(me.p[8]));
	while (me.p[8] != flatRoom(_place).listen) {
		me.p[8] = nextFacing(me.p[8], flatRoom(_place).listen);
		me.show(standing(me.p[8]));
		ACTOR_WAIT(50);
	}
	while (_controlsOff)
		ACTOR_WAIT(30);
	while (me.p[8] != flatRoom(_place).face) {
		me.p[8] = nextFacing(me.p[8], flatRoom(_place).face);
		me.show(standing(me.p[8]));
		ACTOR_WAIT(50);
	}
	centerMouse();
	ACTOR_END
}

// Leaves the room if she's at the end of her way, or returns what she has to do first
Routine DetectiveBarbieEngine::flatExit(Actor &me) {
	const FlatWay &way = flatRoom(_place).ways[me.p[0] - 1];
	if (way.dx > 0 ? me.x <= way.end : (way.dx < 0 && way.arrow != kAway ? me.x : me.y) >= way.end)
		return nullptr;
	switch (_place) {
	case kPlaceStudy:
		leaveTo(kPlaceLibrary, 2);
		break;
	case kPlaceGreenhouse:
		leaveTo(kPlaceFacade, 4);
		break;
	case kPlaceFrontDesk:
		leaveTo(kPlaceLobby, 1);
		break;
	case kPlaceHoneymoonSuite:
		leaveTo(kPlaceLanding, 1);
		break;
	case kPlaceGazebo:
		// The hedge decides which side of it is open
		leaveTo(kPlaceMaze, _state.hedges & (1 << 3) ? 3 : 2);
		break;
	case kPlaceLighthouseInside:
		return &DetectiveBarbieEngine::actLeaveLighthouse;
	case kPlaceKitchen:
		if (way.arrow == kLeft)
			return &DetectiveBarbieEngine::actLeaveByBeachDoor;
		if (way.arrow == kRight) {
			leaveTo(kPlaceBallroom, 2);
		} else {
			_state.moveClue(_random, 19);
			leaveTo(kPlaceLobby, 2);
		}
		break;
	case kPlaceAttic:
		if (way.arrow == kAway)
			return &DetectiveBarbieEngine::actLookOutside;
		if (way.arrow == kFront)
			return &DetectiveBarbieEngine::actLeaveForLibrary;
		_state.moveClue(_random, 13);
		leaveTo(kPlaceFacade, 1);
		break;
	case kPlaceGameRoom:
		if (way.arrow == kRight) {
			leaveTo(kPlaceBallroom, 4);
		} else if (way.arrow == kLeft) {
			leaveTo(kPlaceLauncher, 0);
		} else {
			_state.moveClue(_random, 16);
			leaveTo(kPlaceMaze, 4);
		}
		break;
	case kPlaceLighthouse:
		if (way.arrow == kAway)
			return &DetectiveBarbieEngine::actRideDown;
		if (way.arrow == kRight)
			return &DetectiveBarbieEngine::actEnterLighthouse;
		leaveTo(kPlaceHangGlider, 0);
		break;
	default:
		break;
	}
	return nullptr;
}

} // End of namespace DetectiveBarbie
