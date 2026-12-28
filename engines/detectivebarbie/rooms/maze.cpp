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

/** In the maze Barbie walks along paths from one node to another. */
static const struct MazeNode {
	int x, y, z;
} kNodes[] = {
	{ 0, 0, 0 }, { 865, 496, 213 }, { 1231, 495, 213 }, { 1992, 497, 213 }, { 913, 436, 353 }, { 1690, 443, 353 },
	{ 1154, 390, 475 }, { 1451, 390, 475 }, { 1661, 390, 475 }, { 1857, 392, 475 }, { 1307, 318, 706 }, { 1432, 323, 706 },
	{ 1608, 323, 706 }, { 1772, 321, 706 }, { 1071, 313, 729 }, { 924, 314, 729 }, { 769, 314, 729 }, { 688, 318, 729 },
	{ 749, 326, 681 }, { 914, 326, 681 }, { 1153, 360, 564 }, { 893, 364, 564 }, { 765, 364, 564 }, { 582, 364, 564 },
	{ 924, 407, 434 }, { 708, 407, 434 }, { 513, 407, 434 }, { 381, 407, 434 }, { 888, 456, 303 }, { 645, 456, 303 },
	{ 462, 459, 303 }, { 1233, 604, 52 }
};

/** From left to right, or from near to far. The first six after the start are where a hedge can be. */
static const byte kPaths[DetectiveBarbieEngine::kMazePaths][2] = {
	{ 31, 2 }, { 29, 28 }, { 25, 24 }, { 15, 14 }, { 10, 11 }, { 12, 13 }, { 8, 9 }, { 1, 2 }, { 2, 3 }, { 3, 9 },
	{ 9, 13 }, { 11, 12 }, { 1, 28 }, { 28, 4 }, { 4, 5 }, { 5, 8 }, { 8, 12 }, { 4, 24 }, { 6, 7 }, { 7, 8 },
	{ 7, 11 }, { 6, 20 }, { 21, 20 }, { 29, 25 }, { 30, 29 }, { 30, 26 }, { 26, 25 }, { 27, 26 }, { 26, 23 }, { 23, 22 },
	{ 25, 22 }, { 22, 21 }, { 21, 19 }, { 19, 15 }, { 18, 19 }, { 18, 16 }, { 17, 16 }
};

enum { kGate = 31, kSideGate = 27, kGazeboLeft = 14, kGazeboRight = 10, kGameRoomPath = 17 };

void DetectiveBarbieEngine::enterMaze(int entrance) {
	static const EntranceSpot kEntrances[] = {
		{ 1233, 604, 52, 23 },    // The front of the hotel
		{ 381, 407, 434, 29 },
		{ 1071, 313, 729, 42 },   // The gazebo
		{ 1307, 318, 706, 29 },
		{ 688, 318, 729, 29 }     // The game room
	};
	static const int kHedges[6][4] = {
		{ 774, 471, 176, 80 }, { 836, 421, 132, 88 }, { 999, 317, 92, 40 },
		{ 1368, 321, 64, 38 }, { 1691, 338, 116, 64 }, { 1756, 400, 136, 88 }
	};
	SpriteFile sprites;
	sprites.load("mazespr.s16");
	_room.load("maze", 116, 255, 800, 60);
	_room.setCamera(0.7, 480, 360);
	memcpy(_mazePaths, kPaths, sizeof(_mazePaths));
	for (int hedge = 1; hedge <= 6; hedge++) {
		if (_state.hedges & (1 << hedge)) {
			const int *at = kHedges[hedge - 1];
			_mazePaths[hedge][0] = _mazePaths[hedge][1] = 0;
			_room.paste(sprites.block(hedge - 1), at[0], at[1], at[2], at[3]);
		}
	}

	spawnBarbie(kEntrances[entrance < ARRAYSIZE(kEntrances) ? entrance : 0]);
	spawn(&DetectiveBarbieEngine::actPointer, _general);
	spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, 17);
	spawn(&DetectiveBarbieEngine::actTool, _general, 0, 0, 0, -1, 18);
	spawnClue(16);
	spawn(&DetectiveBarbieEngine::actGlassButton, _general);
	spawn(&DetectiveBarbieEngine::actComputerButton, _general);

	_sound.playMusic("bd2mus02.wav");
	roomLoop();
}

bool DetectiveBarbieEngine::isMazePathAcross(int path) const {
	return kNodes[_mazePaths[path][0]].z == kNodes[_mazePaths[path][1]].z;
}

// The path from a node to its right (or away), or the one that comes to it from the left (or from the front)
int DetectiveBarbieEngine::findMazePath(int node, bool across, bool from, int except) const {
	for (int i = 0; i < kMazePaths; i++) {
		if (i != except && isMazePathAcross(i) == across && _mazePaths[i][from ? 0 : 1] == node)
			return i;
	}
	return -1;
}

// How far it is along this path, and others in line with it, to one that branches off
int DetectiveBarbieEngine::mazeBranchDistance(const Actor &me, bool ahead, bool from) const {
	const bool across = isMazePathAcross(_mazePath);
	int node = _mazePaths[_mazePath][ahead ? 1 : 0];
	while (findMazePath(node, !across, from) < 0) {
		const int next = findMazePath(node, across, ahead);
		if (next < 0)
			return kNoBranch;
		node = _mazePaths[next][ahead ? 1 : 0];
	}
	return across ? ABS(kNodes[node].x - me.x) : ABS(kNodes[node].z - me.z);
}

// The way she goes for the way the player points
int DetectiveBarbieEngine::mazeDirection(const Actor &me) const {
	const int side = me.x < 837 ? 0 : me.x < 1738 ? 1 : 2;
	static const int kUp[3] = { kAwayRight, kAway, kAwayLeft }, kDown[3] = { kFrontLeft, kFront, kFrontRight };
	const bool across = isMazePathAcross(_mazePath);
	if (_walkDir == kNowhere)
		return kNowhere;

	if (_walkDir == kRight || _walkDir == kLeft) {
		if (across)
			return _walkDir;
		// To the nearest path that goes that way
		const bool right = _walkDir == kRight;
		const int up = mazeBranchDistance(me, true, right), down = mazeBranchDistance(me, false, right);
		if (up == kNoBranch && down == kNoBranch)
			return _mouse.y < 240 ? kUp[side] : kDown[side];
		return up < down ? kUp[side] : kDown[side];
	}

	const bool goingUp = _walkDir == kAway || _walkDir == kAwayLeft || _walkDir == kAwayRight;
	if (!across)
		return goingUp ? kUp[side] : kDown[side];
	if (_walkDir == kAway || _walkDir == kFront) {
		const int left = mazeBranchDistance(me, false, goingUp), right = mazeBranchDistance(me, true, goingUp);
		if (left != kNoBranch || right != kNoBranch)
			return left < right ? kLeft : kRight;
	}
	return _mouse.x < 320 ? kLeft : kRight;
}

// Goes on along her path. At its end she takes the next one, if there's one that way.
void DetectiveBarbieEngine::walkMaze(Actor &me, int direction, int distance) {
	if (direction == kNowhere)
		return;
	const bool across = isMazePathAcross(_mazePath);
	const int first = _mazePaths[_mazePath][0], last = _mazePaths[_mazePath][1];
	const MazeNode &a = kNodes[first], &b = kNodes[last];
	const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z, length = sqrt(dx * dx + dy * dy + dz * dz);
	const double px = me.x - a.x + 0.5, py = me.y - a.y + 0.5, pz = me.z - a.z + 0.5;
	double at = sqrt(px * px + py * py + pz * pz) / length;
	const bool sideways = direction == kRight || direction == kLeft;
	const bool forward = direction == kRight || direction == kAway || direction == kAwayLeft || direction == kAwayRight;
	if (sideways == across)
		at += (forward ? distance : -distance) / length;
	at = CLIP(at, 0., 1.);

	const int x = me.x, y = me.y, z = me.z;
	me.x = a.x - (int)(dx * at);
	me.y = a.y - (int)(dy * at);
	me.z = a.z - (int)(dz * at);
	if (me.x != x || me.y != y || me.z != z)
		return;
	const int node = me.x == b.x && me.z == b.z ? last : first;
	if (me.x != kNodes[node].x || me.z != kNodes[node].z)
		return;

	const bool up = _walkDir == kAway || _walkDir == kAwayLeft || _walkDir == kAwayRight;
	const bool down = _walkDir == kFront || _walkDir == kFrontLeft || _walkDir == kFrontRight;
	// Try the ways in turn. Each is whether it's a path across, and whether it starts here.
	Common::Array<Common::Pair<bool, bool>> ways;
	if (up || down) {
		ways.push_back({ false, up });
		const bool left = (_mouse.x < 320 && direction != kRight) || direction == kLeft;
		ways.push_back({ true, !left });
		ways.push_back({ true, left });
	}
	if (_walkDir != kAway && _walkDir != kFront) {
		ways.push_back({ true, _walkDir >= kAwayRight && _walkDir <= kFrontRight });
		const bool away = (_mouse.y < 240 && direction != kFront) || direction == kAway;
		ways.push_back({ false, away });
		ways.push_back({ false, !away });
	}
	for (const auto &way : ways) {
		const int path = findMazePath(node, way.first, way.second, _mazePath);
		if (path >= 0) {
			_mazePath = path;
			return;
		}
	}
}

// Where a saved game or an entrance puts her
int DetectiveBarbieEngine::nearestMazePath(const Actor &me) const {
	int best = 0;
	double least = 1e9;
	for (int i = 0; i < kMazePaths; i++) {
		const MazeNode &a = kNodes[_mazePaths[i][0]], &b = kNodes[_mazePaths[i][1]];
		const double dx = b.x - a.x, dz = b.z - a.z, square = dx * dx + dz * dz;
		if (!square)
			continue;
		const double at = CLIP(((me.x - a.x) * dx + (me.z - a.z) * dz) / square, 0., 1.);
		const double fx = a.x + dx * at - me.x, fz = a.z + dz * at - me.z, distance = fx * fx + fz * fz;
		if (distance < least) {
			least = distance;
			best = i;
		}
	}
	return best;
}

// p6 is the way she goes. The rest is as in actBarbie.
void DetectiveBarbieEngine::actBarbieInMaze(Actor &me) {
	enum { kPathSteps = 15 };
	bool front, left, right;
	ACTOR_BEGIN
	startBarbie(me);
	me.shadow = nullptr;
	_mazePath = nearestMazePath(me);
	if (me.x == kNodes[kGameRoomPath].x && me.z == kNodes[kGameRoomPath].z) {
		me.x -= 45;
		me.y += 30;
		me.show(walking(kRight));
		for (me.p[9] = 0; me.p[9] < kPathSteps; me.p[9]++) {
			ACTOR_WAIT(50);
			me.step();
			me.x += 3;
			me.y -= 2;
		}
		me.show(standing(kRight));
	}
	ACTOR_WAIT(1);

	for (;;) {
		if (_photoWanted) {
			ACTOR_CALL(actBarbiePhoto);
			_photoWanted = false;
			_stillSince = _now;
		}
		if (isBarbieBored(me))
			ACTOR_CALL(actBarbieFidget);

		me.p[6] = mazeDirection(me);
		if (me.p[7] != me.p[6]) {
			_stillSince = _now;
			_fidgeted = false;
			while (me.p[6] != kNowhere && me.p[8] != me.p[6]) {
				me.p[8] = nextFacing(me.p[8], me.p[6]);
				if (me.p[8] != me.p[6]) {
					me.show(standing(me.p[8]));
					ACTOR_WAIT(80);
				}
			}
			me.p[7] = me.p[6];
			me.show(me.p[6] == kNowhere ? standing(me.p[8]) : walking(me.p[6]));
		}
		walkMaze(me, me.p[6], _straightStep + 1);

		for (int node : { kGate, kSideGate, kGazeboLeft, kGazeboRight, kGameRoomPath }) {
			if (me.x == kNodes[node].x && me.y == kNodes[node].y && me.z == kNodes[node].z)
				me.p[9] = node;
		}
		if (me.p[9]) {
			front = _walkDir >= kFrontRight && _walkDir <= kFrontLeft;
			left = _walkDir >= kFrontLeft && _walkDir <= kAwayLeft;
			right = _walkDir >= kAwayRight && _walkDir <= kFrontRight;
			if (me.p[9] == kGate && front)
				leaveTo(kPlaceFacade, 5);
			else if (me.p[9] == kSideGate && left)
				leaveTo(kPlaceFacade, 6);
			else if ((me.p[9] == kGazeboLeft && right) || (me.p[9] == kGazeboRight && left))
				leaveTo(kPlaceGazebo, 0);
			if (_leaving)
				ACTOR_WAIT_FOREVER;
			if (me.p[9] != kGameRoomPath || !left || _state.gameRoomStage < 3)
				me.p[9] = 0;
		}
		if (me.p[9]) {
			me.show(walking(kLeft));
			for (me.p[9] = 0; me.p[9] < kPathSteps; me.p[9]++) {
				me.x -= 3;
				me.y += 2;
				me.step();
				ACTOR_WAIT(50);
			}
			leaveTo(kPlaceGameRoom, 2);
			ACTOR_WAIT_FOREVER;
		}

		ACTOR_WAIT(1);
		me.step();
		measureStep(me);
	}
	ACTOR_END
}

} // End of namespace DetectiveBarbie
