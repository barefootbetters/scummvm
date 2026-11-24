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

#ifndef TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_H
#define TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_H

#include "common/str.h"

#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/class.h"

namespace Terraglyph {

/**
 * Phantom's hedge maze, ROOM_Hedge_Maze (0x42AA90, vtable 0x45F3C4): the gang
 * rides a unicycle from cell to cell through a grid maze. Each cell carries a
 * 4-bit mask of which of its four sides (up/down/right/left) is a passage
 * rather than a wall; the four direction buttons are exits (0x408D20) that
 * show a passage (EXIT anim) or a wall (OVERLAY anim) accordingly.
 *
 * The maze position is (X=+0xc4, Y=+0xc8); the cell index is Y + X*10. A
 * button's handler (0x42C0F0/200/310/420) steps the position, picks the next
 * room (0x42C530: off the grid to the garden or below the balcony, onto the
 * centre's cell to the centre, else the maze again), and rides the unicycle
 * off; when it has gone the room changes (the tick). The maze entered again
 * from itself lands the unicycle and draws the new cell (enter 0x42AEB0).
 * Coming in from the garden, the centre or below the balcony sets the start
 * cell and enters again through movie 41, or 42 once MazeEntered is set. With
 * the maze map item held, the maze is the map (ROOM_Maze_Map).
 * WP-097 ported the ride from the decompile; WP-074 had modelled it.
 */
class HedgeMazeRoom : public RoomClass {
public:
	explicit HedgeMazeRoom(TerraglyphEngine &engine) : RoomClass(engine) {}

	void enter(const Common::String &from) override;                                // 0x42AEB0
	void roomLeft() override;                                                        // 0x42BAE0
	void tick() override;                                                            // 0x42AD00
	bool click(int sprite) override;                                                 // the buttons' handlers
	void claimPlacement(const Common::String &object, Room::Claim &claim) override;  // 0x42BB00
	bool isBusy() const override { return !_next.empty(); }      // the ride: input held (game +0x24)
	bool hidesCursor() const override { return !_next.empty(); } // and the cursor hidden (0x435E80)

	enum { kGrid = 100, kCols = 10 };

	// A direction button (claim's OBJ_HEDGE_MAZE_BACK/FRONT/R/L): its mask bit
	// (== its dir code), the (dX, dY) it steps, the unicycle clip it plays off
	// and the one it lands on, and its passage/wall anims.
	struct Move {
		const char *object;
		int code;        // +0xc0: 1 up, 4 down, 2 right, 8 left
		int dx, dy;
		const char *startClip, *endClip;
		const char *overlay, *exitAnim;
		const char *rideTo;   // the unicycle rides off this way (0x405D90)
		const char *landFrom; // and lands in the next cell from this side
	};
	static const Move kMoves[4]; // back, front, r, l

	// The maze geometry the check reads (populated by enter / computeStart).
	int getGridCell(uint i) const { return i < kGrid ? _grid[i] : -1; }
	int getPathCell(uint i) const { return i < kGrid ? _path[i] : -1; }
	int getX() const { return _x; }
	int getY() const { return _y; }
	int getDir() const { return _dir; }

	// The per-level table (cell -> mask), the path table, and the +0x440 patch
	// cell, straight from the binary; and the start cell for an entry source.
	struct Cell { int cell, value; };
	static void levelMask(int level, const Cell *&cells, uint &count);
	static void levelPath(int level, const Cell *&cells, uint &count);
	static int patchCell(int level);            // forced to 0xb when the center path is taken
	struct Start { int x, y, dir, patch; };
	static Start computeStart(const Common::String &from, int level, bool centerFlag);
	// Moving into one of these cells sends the gang back to ROOM_P06_Garden
	// through movie 36 (the top of enter), at the garden's start.
	static void gardenExits(int level, const int *&cells, uint &count, Start &reposition);
	// 0x42C530: the room a move to (x, y) leads to, the maze itself if none.
	static const char *nextRoom(int level, int x, int y);

	// The clips, for the check.
	static const char *kMusic;
	static const char *kUnicycle[9]; // idle, startL, startR, startU, startD, endU, endD, endL, endR
	static const char *kIdle[3];
	// For the check.
	int getButton(int i) const { return _button[i]; }
	int getPathSprite(int i) const { return _pathSprite[i]; }
	const Common::String &getNext() const { return _next; }
	void setPosition(int x, int y, int dir) { _x = x; _y = y; _dir = dir; }
	void setMutteringsForCheck(bool on) { _mutter = on; }

private:
	void loadLevel(int level, bool centerPath);
	void drawCell();                 // the four buttons' passage/wall anims, the path sign
	void stopClips();                // all nine unicycle clips (0x4359E0)

	int _grid[kGrid];
	int _path[kGrid];
	int _x = 2, _y = 4, _dir = 1;    // +0xc4, +0xc8, +0xc0
	bool _centerPath = false;        // +0x440
	int _button[4] = { -1, -1, -1, -1 }; // the back/front/r/l exits (+0x408..+0x414)
	int _pathSprite[7] = { -1, -1, -1, -1, -1, -1, -1 }; // +0x3EC + 4 * the path value (1-6)
	Common::String _next;            // +0xB8: the room the ride leads to
	bool _mutter = true;             // the checks turn the random mutterings off
};

/**
 * Phantom's maze map, ROOM_Maze_Map (0x42A7D0, vtable 0x45F384): the close-up
 * of the maze map item. Four clickable markers jump the game straight to a
 * maze location (claim 0x42A850, handler 0x42A9A0).
 */
class MazeMapRoom : public RoomClass {
public:
	explicit MazeMapRoom(TerraglyphEngine &engine) : RoomClass(engine) {}

	bool click(int sprite) override;
	void claimPlacement(const Common::String &object, Room::Claim &claim) override; // 0x42A850

	struct Marker { const char *object, *room; };
	static const Marker kMarkers[4];
	static const char *kMusic; // "1"
};

/** The maze's room class for @p room, or nullptr. */
RoomClass *createMazeRoom(TerraglyphEngine &engine, const Common::String &room);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_ROOMS_PHANTOMKNIGHT_MAZE_H
