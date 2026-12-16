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

#include "common/debug.h"

#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/character.h"
#include "terraglyph/rooms/phantomknight/maze.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

static const int kLoop = 1;

static const char *const kHedge = "ROOM_Hedge_Maze";
static const char *const kMap = "ROOM_Maze_Map";
static const char *const kGarden = "ROOM_P06_Garden";
static const char *const kCenter = "ROOM_P23_Maze_Center";
static const char *const kBalcony = "ROOM_P27_Below_Balcony";
static const char *const kMazeMap = "OBJ_INV_MAZE_MAP";
static const char *const kUnicycleName = "UNICYCLE";

// The cell mask's bits, which are also the move's +0xc0 dir codes.
enum { kUp = 1, kDown = 4, kRight = 2, kLeft = 8 };

const char *HedgeMazeRoom::kMusic = "Hedge_Maze.Music";
const char *HedgeMazeRoom::kUnicycle[9] = {
	"Hedge_Maze.Unicycle_Idle", "Hedge_Maze.Unicycle_Start_Left", "Hedge_Maze.Unicycle_Start_Right",
	"Hedge_Maze.Unicycle_Start_Up", "Hedge_Maze.Unicycle_Start_Down", "Hedge_Maze.Unicycle_End_Up",
	"Hedge_Maze.Unicycle_End_Down", "Hedge_Maze.Unicycle_End_Left", "Hedge_Maze.Unicycle_End_Right"
};
const char *HedgeMazeRoom::kIdle[3] = { "Hedge_Maze.240A_", "Hedge_Maze.240A1_", "Hedge_Maze.240A2_" };

// The four directional buttons (claim 0x42BB00), each with the bit it reads, the
// step it takes (0x42C0F0/200/310/420), the unicycle clip it rides off on and the
// one it lands on (enter's switch), and its passage/wall anims.
const HedgeMazeRoom::Move HedgeMazeRoom::kMoves[4] = {
	{ "OBJ_HEDGE_MAZE_BACK", kUp, 0, -1, "Hedge_Maze.Unicycle_Start_Up", "Hedge_Maze.Unicycle_End_Down",
	  "ANIM_HEDGE_MAZE_BACKOVERLAY", "ANIM_HEDGE_MAZE_BACKEXIT", "U", "D" },
	{ "OBJ_HEDGE_MAZE_FRONT", kDown, 0, 1, "Hedge_Maze.Unicycle_Start_Down", "Hedge_Maze.Unicycle_End_Up",
	  "ANIM_HEDGE_MAZE_FRONTOVERLAY", "ANIM_HEDGE_MAZE_FRONTEXIT", "D", "U" },
	{ "OBJ_HEDGE_MAZE_R", kRight, 1, 0, "Hedge_Maze.Unicycle_Start_Right", "Hedge_Maze.Unicycle_End_Left",
	  "ANIM_HEDGE_MAZE_ROVERLAY", "ANIM_HEDGE_MAZE_REXIT", "R", "L" },
	{ "OBJ_HEDGE_MAZE_L", kLeft, -1, 0, "Hedge_Maze.Unicycle_Start_Left", "Hedge_Maze.Unicycle_End_Right",
	  "ANIM_HEDGE_MAZE_LOVERLAY", "ANIM_HEDGE_MAZE_LEXIT", "L", "R" },
};

// The per-level cell tables (cell = Y + X*10), the binary's resolved code
// constants from enter 0x42AEB0, derived mechanically from the decompile.
static const HedgeMazeRoom::Cell kMask0[] = {
	{0,6}, {1,5}, {2,3}, {3,6}, {4,1}, {10,9}, {11,0}, {12,13}, {13,15}, {14,3},
	{20,6}, {21,14}, {22,6}, {23,13}, {24,15}, {30,12}, {31,9}, {32,12}, {33,5}, {34,9}
};
static const HedgeMazeRoom::Cell kMask1[] = {
	{1,6}, {2,7}, {3,5}, {4,3}, {5,6}, {6,1}, {10,3}, {11,14}, {12,9}, {13,6}, {14,13}, {15,15}, {16,3},
	{20,10}, {21,10}, {22,6}, {23,11}, {24,6}, {25,13}, {26,15}, {30,12}, {31,11}, {32,14}, {33,9},
	{34,14}, {35,7}, {36,11}, {41,8}, {42,8}, {44,8}, {45,12}, {46,9}
};
static const HedgeMazeRoom::Cell kMask2[] = {
	{0,4}, {1,5}, {2,7}, {3,1}, {4,6}, {5,7}, {6,5}, {7,3}, {8,6}, {9,1}, {10,7}, {11,3}, {12,14}, {13,3},
	{14,14}, {15,9}, {16,6}, {17,13}, {18,15}, {19,3}, {20,14}, {21,9}, {22,10}, {23,10}, {24,10}, {25,6},
	{26,11}, {27,6}, {28,13}, {29,15}, {30,12}, {31,7}, {32,9}, {33,12}, {34,11}, {35,14}, {36,9}, {37,14},
	{38,7}, {39,11}, {40,6}, {41,15}, {42,7}, {43,3}, {44,8}, {45,10}, {46,2}, {47,10}, {48,14}, {49,11},
	{50,12}, {51,13}, {52,13}, {53,13}, {54,5}, {55,13}, {56,9}, {57,8}, {58,12}, {59,9}
};
static const HedgeMazeRoom::Cell kPath0[] = { {0,1}, {1,5}, {2,2}, {10,4}, {13,5}, {14,2}, {24,3} };
static const HedgeMazeRoom::Cell kPath1[] = {
	{2,1}, {3,5}, {4,2}, {10,2}, {11,1}, {12,4}, {15,2}, {20,6}, {21,6}, {25,3}, {26,5}, {30,3}, {31,4}
};
static const HedgeMazeRoom::Cell kPath2[] = {
	{5,1}, {7,2}, {10,5}, {11,2}, {12,1}, {13,2}, {14,1}, {15,4}, {17,3}, {18,2}, {20,1}, {21,4},
	{28,3}, {29,5}, {30,3}, {32,4}, {33,3}
};

void HedgeMazeRoom::levelMask(int level, const Cell *&cells, uint &count) {
	switch (level) {
	case 0: cells = kMask0; count = ARRAYSIZE(kMask0); break;
	case 1: cells = kMask1; count = ARRAYSIZE(kMask1); break;
	default: cells = kMask2; count = ARRAYSIZE(kMask2); break;
	}
}

void HedgeMazeRoom::levelPath(int level, const Cell *&cells, uint &count) {
	switch (level) {
	case 0: cells = kPath0; count = ARRAYSIZE(kPath0); break;
	case 1: cells = kPath1; count = ARRAYSIZE(kPath1); break;
	default: cells = kPath2; count = ARRAYSIZE(kPath2); break;
	}
}

// The cell enter forces to mask 0xb when the center path is taken (+0x440):
// +0x12C, +0x134 and +0x140 of the mask table.
int HedgeMazeRoom::patchCell(int level) {
	return level == 0 ? 24 : level == 1 ? 26 : 29;
}

HedgeMazeRoom::Start HedgeMazeRoom::computeStart(const Common::String &from, int level, bool centerFlag) {
	// enter's outside branch: the cell the gang starts in by which maze
	// location it came from. From the garden it rides up (dir 1); below the
	// balcony, down (dir 4); from the center, two cases by game+0x289, always
	// on the center path.
	if (from == kGarden) {
		const int y[] = { 4, 6, 9 };
		return Start{ 2, y[level], kUp, 0 };
	}
	if (from == kBalcony)
		return Start{ 1, 0, kDown, 0 };
	if (from == kCenter) {
		if (!centerFlag) {
			static const Start s[] = { { 0, 2, kLeft, 1 }, { 0, 4, kLeft, 1 }, { 3, 3, kUp, 1 } };
			return s[level];
		}
		static const Start s[] = { { 1, 3, kDown, 1 }, { 1, 5, kDown, 1 }, { 2, 4, kLeft, 1 } };
		return s[level];
	}
	// Not an outside entry: the position the room keeps (init 2, 4).
	return Start{ 2, 4, kUp, 0 };
}

void HedgeMazeRoom::gardenExits(int level, const int *&cells, uint &count, Start &reposition) {
	// The top of enter: level 1's (4,4); level 2's (4,1), (0,4) and (5,8).
	static const int l1[] = { 44 };
	static const int l2[] = { 41, 4, 58 };
	switch (level) {
	case 0: cells = nullptr; count = 0; reposition = Start{ 2, 4, kUp, 0 }; break;
	case 1: cells = l1; count = ARRAYSIZE(l1); reposition = Start{ 2, 6, kUp, 0 }; break;
	default: cells = l2; count = ARRAYSIZE(l2); reposition = Start{ 2, 9, kUp, 0 }; break;
	}
}

const char *HedgeMazeRoom::nextRoom(int level, int x, int y) {
	// 0x42C530: off the top to below the balcony, off the bottom to the
	// garden, onto the centre's cell to the centre; else the maze again.
	static const int gardenY[3] = { 5, 7, 10 };
	static const int centerX[3] = { 1, 1, 3 };
	static const int centerY[3] = { 2, 4, 4 };
	if (level < 0 || level > 2)
		return kHedge;
	if (x == 1 && y == -1)
		return kBalcony;
	if (x == 2 && y == gardenY[level])
		return kGarden;
	if (x == centerX[level] && y == centerY[level])
		return kCenter;
	return kHedge;
}

void HedgeMazeRoom::loadLevel(int level, bool centerPath) {
	for (uint i = 0; i < kGrid; i++)
		_grid[i] = _path[i] = -1;
	const Cell *m;
	uint n;
	levelMask(level, m, n);
	for (uint i = 0; i < n; i++)
		_grid[m[i].cell] = m[i].value;
	levelPath(level, m, n);
	for (uint i = 0; i < n; i++)
		_path[m[i].cell] = m[i].value;
	if (centerPath)
		_grid[patchCell(level)] = 0xb; // enter's +0x440 patch
}

void HedgeMazeRoom::stopClips() {
	for (int i = 0; i < 9; i++)
		_engine.getSound()->stopClip(kUnicycle[i]);
}

// The path signs (claim 0x42BB00): each object's slot, +0x3EC + 4 * the value
// the path table gives a cell.
static const struct { const char *object; int value; } kPathSigns[6] = {
	{ "OBJ_HEDGE_MAZE_PATH_SE", 1 }, { "OBJ_HEDGE_MAZE_PATH_NE", 2 }, { "OBJ_HEDGE_MAZE_PATH_SW", 3 },
	{ "OBJ_HEDGE_MAZE_PATH_NW", 4 }, { "OBJ_HEDGE_MAZE_PATH_NS", 5 }, { "OBJ_HEDGE_MAZE_PATH_EW", 6 }
};

void HedgeMazeRoom::claimPlacement(const Common::String &object, Room::Claim &claim) {
	// 0x42BB00: the four direction buttons are exits (0x408D20: layer 0,
	// depth -1000, the front one moved to 500) whose click is the room's move
	// handler; the six path signs are sprites (0x4314C0: layer 0, depth -1,
	// looping), hidden until entry shows the cell's.
	for (int i = 0; i < 4; i++) {
		if (object == kMoves[i].object) {
			claim.build = Room::Claim::kExit;
			claim.layer = 0;
			claim.depth = i == 1 ? 500 : -1000;
			return;
		}
	}
	for (int i = 0; i < 6; i++) {
		if (object == kPathSigns[i].object) {
			claim.build = Room::Claim::kSprite;
			claim.layer = 0;
			claim.depth = -1;
			claim.hidden = true;
			return;
		}
	}
}

void HedgeMazeRoom::drawCell() {
	// enter: each button a passage (EXIT) where the cell's mask has its bit,
	// a wall (OVERLAY) where not, looping; the cell's path sign shown.
	Room &room = *_engine.getRoom();
	const int cell = _x * kCols + _y;
	const int mask = cell >= 0 && cell < kGrid ? _grid[cell] : -1;
	for (int i = 0; i < 4; i++) {
		if (_button[i] < 0)
			continue;
		const bool open = mask >= 0 && (mask & kMoves[i].code);
		room.startAnim(_button[i], open ? kMoves[i].exitAnim : kMoves[i].overlay, kLoop, -1);
	}
	const int sign = cell >= 0 && cell < kGrid ? _path[cell] : -1;
	if (sign > 0 && sign < 7 && _pathSprite[sign] >= 0)
		room.setHidden(_pathSprite[sign], false);
}

void HedgeMazeRoom::enter(const Common::String &from) {
	// 0x42AEB0, after the base entry.
	Room &room = *_engine.getRoom();
	RoomScript &script = *_engine.getScript();
	Inventory &inventory = *_engine.getInventory();
	const int level = _engine.getDifficulty();

	// With the maze map held, the maze is the map. The first time it leaves
	// the toolbar (0x406C80). (The original also writes the room's name to
	// the game's pending-opening string, +0x8E, which names no clip.)
	if (inventory.hasItem(kMazeMap)) {
		for (uint i = 0; i < Inventory::kSlotCount; i++) {
			if (inventory.getSlot(i) == kMazeMap) {
				inventory.removeItem(kMazeMap);
				break;
			}
		}
		_engine.requestRoom(kMap);
		debugC(1, kDebugScript, "hedge maze: the maze map is held, to %s", kMap);
		return;
	}

	// A move into one of the level's trap cells: back to the garden's start,
	// through movie 36.
	const int *traps;
	uint n;
	Start garden;
	gardenExits(level, traps, n, garden);
	for (uint e = 0; e < n; e++) {
		if (_x * kCols + _y == traps[e]) {
			debugC(1, kDebugScript, "hedge maze: cell (%d,%d) sends the gang back to the garden, movie 36", _x, _y);
			_x = garden.x;
			_y = garden.y;
			_dir = garden.dir;
			_engine.requestRoom(kGarden, 36);
			return;
		}
	}

	if (from == kGarden || from == kCenter || from == kBalcony) {
		// From a maze location: the start cell, then the maze again through
		// movie 41, or 42 once the maze has been entered. From the centre the
		// start depends on how the centre was reached (game+0x289, the fork's
		// MazeCenterFromGarden).
		const bool centerFlag = from == kCenter && _engine.getGameFlag("MazeCenterFromGarden");
		const Start s = computeStart(from, level, centerFlag);
		_x = s.x;
		_y = s.y;
		_dir = s.dir;
		_centerPath = s.patch != 0;
		const int movie = _engine.getGameFlag("MazeEntered") ? 42 : 41;
		debugC(1, kDebugScript, "hedge maze: in from %s at (%d,%d) dir %d, movie %d", from.c_str(), _x, _y, _dir, movie);
		_engine.requestRoom(kHedge, movie);
		return;
	}

	// In the maze: the level's tables, the landing after a move, the cell.
	_engine.setGameFlag("MazeEntered", true);
	loadLevel(level, _centerPath);
	for (int i = 0; i < 4; i++)
		_button[i] = -1;
	for (int i = 0; i < 7; i++)
		_pathSprite[i] = -1;
	for (uint sp = 0; sp < room.getSpriteCount(); sp++) {
		if (room.isEngineSprite(sp))
			continue;
		const Common::String &obj = room.getObjectName(sp);
		for (int i = 0; i < 4; i++)
			if (obj == kMoves[i].object)
				_button[i] = sp;
		for (int i = 0; i < 6; i++)
			if (obj == kPathSigns[i].object)
				_pathSprite[kPathSigns[i].value] = sp;
	}
	Character *unicycle = script.getCharacter(kUnicycleName);
	if (from == kHedge) {
		// The unicycle lands from the side it rode toward (0x406020,
		// 0x405F60, 0x405FE0, 0x405FA0) and its landing clip plays.
		int i = 0;
		while (i < 3 && kMoves[i].code != _dir)
			i++;
		if (unicycle)
			unicycle->walkIn(room, *_engine.getSound(), kMoves[i].landFrom);
		stopClips();
		_engine.getSound()->play(kMoves[i].endClip);
	}
	drawCell();
	// The unicycle shows no open hand (+0xB5).
	if (unicycle && unicycle->getSprite() >= 0)
		room.setRollover(unicycle->getSprite(), "");
	const int cell = _x * kCols + _y;
	debugC(1, kDebugScript, "hedge maze: in cell (%d,%d)=%d mask %d path %d, from %s; buttons %d %d %d %d", _x, _y, cell,
	       cell >= 0 && cell < kGrid ? _grid[cell] : -1, cell >= 0 && cell < kGrid ? _path[cell] : -1, from.c_str(),
	       _button[0], _button[1], _button[2], _button[3]);
}

void HedgeMazeRoom::roomLeft() {
	// 0x42BAE0, after the base leave: the ride's room forgotten.
	_next.clear();
	for (int i = 0; i < 4; i++)
		_button[i] = -1;
	for (int i = 0; i < 7; i++)
		_pathSprite[i] = -1;
}

void HedgeMazeRoom::tick() {
	// 0x42AD00, after the base tick.
	Room &room = *_engine.getRoom();
	RoomScript &script = *_engine.getScript();
	Sound &sound = *_engine.getSound();
	Character *unicycle = script.getCharacter(kUnicycleName);
	// The unicycle idle: its idle clip again whenever it has stopped.
	if (unicycle && unicycle->getState() == Character::kStateIdle && !sound.isClipPlaying(kUnicycle[0])) {
		stopClips();
		sound.play(kUnicycle[0]);
	}
	// Each tick, 1 in 3000 for each of the gang's mutterings, as scenes.
	for (int i = 0; i < 3; i++)
		if (_engine.getRandomNumber(2999) == 0 && _mutter)
			script.startScene(kIdle[i]);
	// The ride: once the unicycle has gone, the next room (game vtable +0x04,
	// no movie).
	if (!_next.empty() && (!unicycle || unicycle->getSprite() < 0 || room.getMode(unicycle->getSprite()) == 0))
		_engine.requestRoom(_next);
}

bool HedgeMazeRoom::click(int sprite) {
	// A button's handler (0x42C0F0, 0x42C200, 0x42C310, 0x42C420): the
	// direction, the step, the room it leads to, the unicycle rides off, and
	// its clip. A wall's OVERLAY has no polygon to click.
	for (int i = 0; i < 4; i++) {
		if (sprite < 0 || sprite != _button[i])
			continue;
		_dir = kMoves[i].code;
		_x += kMoves[i].dx;
		_y += kMoves[i].dy;
		_next = nextRoom(_engine.getDifficulty(), _x, _y);
		if (Character *unicycle = _engine.getScript()->getCharacter(kUnicycleName))
			unicycle->walk(*_engine.getRoom(), *_engine.getSound(), kMoves[i].rideTo);
		stopClips();
		_engine.getSound()->play(kMoves[i].startClip);
		debugC(1, kDebugScript, "hedge maze: %s to (%d,%d), then %s", kMoves[i].object, _x, _y, _next.c_str());
		return true;
	}
	return false;
}

const MazeMapRoom::Marker MazeMapRoom::kMarkers[4] = {
	{ "OBJ_MAZEMAP_GARDEN", "ROOM_P06_Garden" },
	{ "OBJ_MAZEMAP_WELL", "ROOM_P22_Well_In_Maze" },
	{ "OBJ_MAZEMAP_CENTER", "ROOM_P23_Maze_Center" },
	{ "OBJ_MAZEMAP_BALCONY", "ROOM_P27_Below_Balcony" },
};
const char *MazeMapRoom::kMusic = "1";

void MazeMapRoom::claimPlacement(const Common::String &object, Room::Claim &claim) {
	// 0x42A850: each of the four location markers is a button (0x437980,
	// handler 0x42A9A0) that jumps straight to its maze room, built stopped
	// under the root (0x4314C0's parent 0) at depth 0. The port builds it as
	// a clickable there.
	for (int i = 0; i < 4; i++) {
		if (object == kMarkers[i].object) {
			claim.build = Room::Claim::kClickable;
			claim.layer = 10; // past the ten layer slots: the root
			claim.depth = 0;
		}
	}
}

bool MazeMapRoom::click(int sprite) {
	// A click on empty space (no sprite) has no object name to read.
	if (sprite < 0)
		return false;
	Room &room = *_engine.getRoom();
	const Common::String &obj = room.getObjectName(sprite);
	for (int i = 0; i < 4; i++) {
		if (obj == kMarkers[i].object) {
			debugC(1, kDebugScript, "maze map: %s clicked, to %s", kMarkers[i].object, kMarkers[i].room);
			_engine.requestRoom(kMarkers[i].room);
			return true;
		}
	}
	return false;
}

RoomClass *createMazeRoom(TerraglyphEngine &engine, const Common::String &room) {
	if (room == "ROOM_Hedge_Maze")
		return new HedgeMazeRoom(engine);
	if (room == "ROOM_Maze_Map")
		return new MazeMapRoom(engine);
	return nullptr;
}

} // End of namespace Terraglyph
