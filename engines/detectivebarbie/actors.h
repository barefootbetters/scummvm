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

#ifndef DETECTIVEBARBIE_ACTORS_H
#define DETECTIVEBARBIE_ACTORS_H

#include "common/str.h"

namespace DetectiveBarbie {

class DetectiveBarbieEngine;
class SpriteFile;
struct Actor;

/** What an actor does. It runs until it waits, then goes on from there next time. */
typedef void (DetectiveBarbieEngine::*Routine)(Actor &me);

enum DrawMode {
	kHidden = 0,
	kInRoom = 1,        ///< Placed, sized and hidden by the room
	kOnScreen = 2,      ///< On top, at its own size
	kGlassOnly = 6      ///< In the room, but only seen through the magnifying glass
};

enum DrawOrder {
	kByDepth = 0,
	kFirst = 1,
	kLast = 2
};

/** What an actor can be told. */
enum Message {
	kNoMessage = 0,
	kClicked = 1,
	kClickedWithTool = 6,
	kShoot = 7                 ///< To a launcher, from whoever plays by themselves
};

/** The eight ways to face, clockwise from away. */
enum Direction {
	kNowhere = -1,
	kAway = 0, kAwayRight, kRight, kFrontRight, kFront, kFrontLeft, kLeft, kAwayLeft
};

enum ActorId {
	kIdPointer = 1,
	kIdGlass = 10,
	kIdLiftDoor = 100,
	kIdKitchenDoor = 100,    ///< Not in the same room
	kIdGameRoomDoor = 101,
	kIdGazeboDoor = 107,
	kIdFrontDoor = 108,
	kIdLibraryDoor = 109,
	kIdHoneymoonDoor = 110,
	kIdLiftCar = 111,
	kIdGondola = 112,
	kIdAtticWindow = 102,
	kIdLighthouseDoor = 103,
	kIdLighthouseGondola = 104,
	kIdBeachDoor = 105,
	kIdTalker = 150
};

struct Actor {
	enum { kMaxDepth = 5 };

	Routine routine[kMaxDepth] = {};
	int line[kMaxDepth] = {};      ///< Where each routine goes on from
	int depth = 0;
	uint32 wake = 0;

	const SpriteFile *sprites = nullptr;
	int pos = 0;                   ///< Position in the sprite file's table
	const uint16 *palette = nullptr;
	const byte *mask = nullptr;    ///< How solid each pixel of this frame is, if it has that
	const byte *shadow = nullptr;

	int x = 0, y = 0, z = 0;
	int id = 0;
	int message = kNoMessage;
	int width = 0, height = 0;
	int solidDepth = 0;
	int scale = 256;
	int number = 0;                ///< How many actors before it do the same thing
	int fall = 0, fallSpeed = 1;
	int shadowX = 0, shadowY = 0;
	DrawMode draw = kHidden;
	DrawOrder order = kByDepth;
	bool noDepth = false;          ///< Nothing in the room hides it
	int alpha = 255;
	bool ghost = false;            ///< The magnifying glass sees through it
	Common::String text;           ///< Drawn in place of a picture
	int p[10] = {};                ///< Its own variables

	bool active() const { return routine[0] != nullptr; }
	void show(int table);          ///< Goes to a table position
	bool step();                   ///< Next frame. False at the end of the animation
	const byte *frame(bool &mirror); ///< The frame to draw now
};

/**
 * These let a routine be written from top to bottom. A local variable doesn't
 * outlast a wait, and there can't be a switch around one.
 */
#define ACTOR_BEGIN switch (me.line[me.depth]) { case 0:
#define ACTOR_WAIT(ms) \
	do { \
		me.wake = _now + (ms); \
		me.line[me.depth] = __LINE__; \
		return; \
		case __LINE__:; \
	} while (0)
/** The same from when it should have gone on, so that slow frames don't slow it down. */
#define ACTOR_WAIT_STEADY(ms) \
	do { \
		me.wake = (me.wake + (ms) > _now ? me.wake : _now) + (ms); \
		me.line[me.depth] = __LINE__; \
		return; \
		case __LINE__:; \
	} while (0)
#define ACTOR_CALL(name) ACTOR_CALL_ROUTINE(&DetectiveBarbieEngine::name)
#define ACTOR_CALL_ROUTINE(what) \
	do { \
		me.line[me.depth] = __LINE__; \
		callRoutine(me, what); \
		return; \
		case __LINE__:; \
	} while (0)
#define ACTOR_END } endRoutine(me);
#define ACTOR_WAIT_FOREVER do { ACTOR_WAIT(100000); } while (true)

} // End of namespace DetectiveBarbie

#endif
