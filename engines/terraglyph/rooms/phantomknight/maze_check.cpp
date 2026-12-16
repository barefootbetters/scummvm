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

// The script-level check of Phantom's hedge maze and maze map (WP-074),
// against an independent reference written from the trace.

#include "common/debug.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/rooms/phantomknight/maze.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkMaze() {
	const char *const kHedge = "ROOM_Hedge_Maze";
	const char *const kMap = "ROOM_Maze_Map";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kHedge;
	if (!found) {
		debugC(3, kDebugScript, "maze check: no hedge maze");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	auto story = [&](int level) {
		newGameForCheck();
		setDifficulty(level);
		_sound->stop();
	};
	auto has = [&](const char *name) {
		return _sound->findClip(name) != nullptr ? 1 : 0;
	};

	// The classes.
	{
		RoomClass *a = createRoomClass(*this, kHedge);
		RoomClass *b = createRoomClass(*this, kMap);
		debugC(3, kDebugScript, "maze check classes: Hedge_Maze %s, Maze_Map %s",
		       dynamic_cast<HedgeMazeRoom *>(a) ? "hedge maze" : "-",
		       dynamic_cast<MazeMapRoom *>(b) ? "maze map" : "-");
		delete a;
		delete b;
	}

	// The music, the nine unicycle clips and the three idle lines.
	{
		Common::String out = Common::String::format("music %s found %d; unicycle", HedgeMazeRoom::kMusic, has(HedgeMazeRoom::kMusic));
		static const char *const kTag[9] = { "idle", "startL", "startR", "startU", "startD", "endU", "endD", "endL", "endR" };
		for (int i = 0; i < 9; i++)
			out += Common::String::format(" %s %d", kTag[i], has(HedgeMazeRoom::kUnicycle[i]));
		out += "; idle";
		for (int i = 0; i < 3; i++)
			out += Common::String::format(" %s %d", HedgeMazeRoom::kIdle[i], _sound->hasClipPrefix(HedgeMazeRoom::kIdle[i]) ? 1 : 0);
		out += Common::String::format("; map music %s found %d", MazeMapRoom::kMusic, has(MazeMapRoom::kMusic));
		debugC(3, kDebugScript, "maze check clips: %s", out.c_str());
	}

	// The four directional moves: the dir code, the step, the clips, the anims.
	{
		static const char *const kName[4] = { "back", "front", "r", "l" };
		Common::String out;
		for (int i = 0; i < 4; i++) {
			const HedgeMazeRoom::Move &m = HedgeMazeRoom::kMoves[i];
			out += Common::String::format("%s%s dir %d d %d %d start %s end %s anim %s/%s",
			                              i ? "; " : "", kName[i], m.code, m.dx, m.dy, m.startClip, m.endClip, m.overlay, m.exitAnim);
		}
		debugC(3, kDebugScript, "maze check moves: %s", out.c_str());
	}

	// The per-level maze table, loaded by enter into the grid.
	for (int l = 0; l < 3; l++) {
		story(l);
		showRoom(kHedge);
		HedgeMazeRoom *maze = dynamic_cast<HedgeMazeRoom *>(getRoomClass(kHedge));
		Common::String out;
		int cells = 0;
		for (uint i = 0; i < HedgeMazeRoom::kGrid; i++) {
			if (maze->getGridCell(i) >= 0) {
				out += Common::String::format("%s%u:%d", cells ? " " : "", i, maze->getGridCell(i));
				cells++;
			}
		}
		Common::String paths;
		int pc = 0;
		for (uint i = 0; i < HedgeMazeRoom::kGrid; i++) {
			if (maze->getPathCell(i) >= 0) {
				paths += Common::String::format("%s%u:%d", pc ? " " : "", i, maze->getPathCell(i));
				pc++;
			}
		}
		debugC(3, kDebugScript, "maze check level %d: %d cells %s; path %s; patch cell %d",
		       l, cells, out.c_str(), paths.c_str(), HedgeMazeRoom::patchCell(l));
	}

	// The start cells by entry source, and the garden-exit cells.
	for (int l = 0; l < 3; l++) {
		HedgeMazeRoom::Start g = HedgeMazeRoom::computeStart("ROOM_P06_Garden", l, false);
		HedgeMazeRoom::Start b = HedgeMazeRoom::computeStart("ROOM_P27_Below_Balcony", l, false);
		HedgeMazeRoom::Start c0 = HedgeMazeRoom::computeStart("ROOM_P23_Maze_Center", l, false);
		HedgeMazeRoom::Start c1 = HedgeMazeRoom::computeStart("ROOM_P23_Maze_Center", l, true);
		const int *exits;
		uint n;
		HedgeMazeRoom::Start repo;
		HedgeMazeRoom::gardenExits(l, exits, n, repo);
		Common::String ex;
		for (uint e = 0; e < n; e++)
			ex += Common::String::format("%s%d", e ? "," : "", exits[e]);
		debugC(3, kDebugScript,
		       "maze check starts %d: garden %d %d dir %d; balcony %d %d dir %d; center0 %d %d dir %d patch %d; center1 %d %d dir %d patch %d; garden-exits %s -> %d %d dir %d",
		       l, g.x, g.y, g.dir, b.x, b.y, b.dir, c0.x, c0.y, c0.dir, c0.patch, c1.x, c1.y, c1.dir, c1.patch,
		       n ? ex.c_str() : "none", repo.x, repo.y, repo.dir);
	}

	// The maze played through the engine (WP-097): in from the garden, the
	// landing, a click on a button through the engine's mouse, the ride and
	// the room it leads to.
	{
		const char *const kGarden = "ROOM_P06_Garden";
		static const char *const kName[4] = { "back", "front", "r", "l" };
		static const char *const kSign[7] = { "-", "SE", "NE", "SW", "NW", "NS", "EW" };
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto maze = [&]() { return dynamic_cast<HedgeMazeRoom *>(getRoomClass(kHedge)); };
		// Up to @p limit ticks for a room change; "-" if none.
		auto until = [&](int limit) {
			for (int t = 0; t < limit; t++)
				if (tick1())
					return Common::String::format("%s movie %d", next.c_str(), movie);
			return Common::String("-");
		};
		auto fresh = [&](int level) {
			story(level);
			maze()->setMutteringsForCheck(false);
		};
		// A point that hits the button, or (-1, -1).
		auto pointOn = [&](int sprite) {
			for (int y = 0; y < 480; y += 3)
				for (int x = 0; x < 640; x += 3)
					if (_currentRoom->hitTest(x, y) == sprite)
						return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		// A click on button @p i through the engine's mouse; the room the
		// ride leads to, the ticks until it changes.
		auto ride = [&](int i) {
			const Common::Point p = pointOn(maze()->getButton(i));
			if (p.x < 0)
				return Common::String::format("%s not hit", kName[i]);
			handleMouse(false, p);
			handleMouse(true, p);
			return until(600);
		};
		// From the garden, then the maze entered again from itself.
		auto inFromGarden = [&]() {
			showRoom(kGarden);
			showRoom(kHedge);
			Common::String first = until(5);
			HedgeMazeRoom *m = maze();
			const Common::String at = Common::String::format("(%d,%d) dir %d", m->getX(), m->getY(), m->getDir());
			if (next == kHedge)
				showRoom(kHedge);
			return first + ", at " + at;
		};
		auto unicycle = [&]() { return _script->getCharacter("UNICYCLE"); };

		fresh(0);
		const Common::String in1 = inFromGarden();
		HedgeMazeRoom *m = maze();
		Common::String buttons, signs;
		for (int i = 0; i < 4; i++) {
			const Common::String a = m->getButton(i) >= 0 ? _currentRoom->getAnim(m->getButton(i)) : Common::String("-");
			buttons += Common::String::format("%s%s %s", i ? ", " : "", kName[i], a.hasSuffix("EXIT") ? "EXIT" : a.hasSuffix("OVERLAY") ? "OVERLAY" : a.c_str());
			buttons += m->getButton(i) >= 0 && _currentRoom->getMode(m->getButton(i)) == 1 ? "" : " (not looping)";
		}
		for (int v = 1; v < 7; v++) {
			const int s = m->getPathSprite(v);
			if (s >= 0 && !_currentRoom->isHidden(s))
				signs += Common::String(signs.empty() ? "" : " ") + kSign[v];
		}
		Character *u = unicycle();
		const int cell = m->getX() * 10 + m->getY();
		debugC(3, kDebugScript, "maze check ride in: %s; cell %d mask %d path %d; buttons %s; signs shown %s; unicycle state %d, End_Down playing %d; MazeEntered %d",
		       in1.c_str(), cell, m->getGridCell(cell), m->getPathCell(cell), buttons.c_str(), signs.empty() ? "-" : signs.c_str(),
		       u ? u->getState() : -1, _sound->isClipPlaying("Hedge_Maze.Unicycle_End_Down") ? 1 : 0, getGameFlag("MazeEntered") ? 1 : 0);

		{
			Common::String pts;
			for (int i = 0; i < 4; i++) {
				const Common::Point p = pointOn(m->getButton(i));
				pts += Common::String::format("%s%s %d,%d", i ? "; " : "", kName[i], p.x, p.y);
			}
			debugC(3, kDebugScript, "maze check ride points: %s", pts.c_str());
		}
		// The unicycle idle, once it has landed.
		bool idle = false;
		for (int t = 0; t < 300 && !idle; t++) {
			tick1();
			idle = u && u->getState() == Character::kStateIdle && _sound->isClipPlaying("Hedge_Maze.Unicycle_Idle");
		}

		// Walls: one step left, to (1,4), mask 3.
		const Common::String left = ride(3);
		showRoom(kHedge);
		m = maze();
		Common::String hits;
		for (int i = 0; i < 4; i++)
			hits += Common::String::format("%s%s %d", i ? ", " : "", kName[i], pointOn(m->getButton(i)).x >= 0 ? 1 : 0);
		debugC(3, kDebugScript, "maze check ride walls: l -> %s; in (%d,%d) mask %d: %s; unicycle idle %d",
		       left.c_str(), m->getX(), m->getY(), m->getGridCell(m->getX() * 10 + m->getY()), hits.c_str(), idle ? 1 : 0);

		// The ride to the garden: front from (2,4).
		fresh(0);
		inFromGarden();
		m = maze();
		{
			const Common::Point p = pointOn(m->getButton(1));
			handleMouse(false, p);
			handleMouse(true, p);
			u = unicycle();
			const Common::String during = Common::String::format("next %s, busy %d, cursor hidden %d, unicycle state %d, Start_Down playing %d",
			                                                     m->getNext().c_str(), m->isBusy() ? 1 : 0, m->hidesCursor() ? 1 : 0,
			                                                     u ? u->getState() : -1, _sound->isClipPlaying("Hedge_Maze.Unicycle_Start_Down") ? 1 : 0);
			const Common::String to = until(600);
			const Common::String again = inFromGarden();
			debugC(3, kDebugScript, "maze check ride out: front: %s; then %s; from the garden again %s", during.c_str(), to.c_str(), again.c_str());
		}

		// To the centre: l, back, back from (2,4).
		fresh(0);
		inFromGarden();
		Common::String path;
		static const int kSteps[3] = { 3, 0, 0 };
		for (int k = 0; k < 3; k++) {
			const Common::String to = ride(kSteps[k]);
			path += Common::String::format("%s%s -> %s", k ? ", " : "", kName[kSteps[k]], to.c_str());
			if (next == kHedge)
				showRoom(kHedge);
			else
				break;
		}
		// Below the balcony: back from (1,0).
		fresh(0);
		inFromGarden();
		maze()->setPosition(1, 0, 4);
		showRoom(kHedge);
		const Common::String balcony = ride(0);
		debugC(3, kDebugScript, "maze check ride centre: %s; balcony: back from (1,0) -> %s", path.c_str(), balcony.c_str());

		// Level 1's trap: r from (3,4) into (4,4).
		fresh(1);
		inFromGarden();
		maze()->setPosition(3, 4, 1);
		showRoom(kHedge);
		const Common::String into = ride(2);
		showRoom(kHedge);
		const Common::String trap = until(5);
		debugC(3, kDebugScript, "maze check ride trap: level 1 r from (3,4) -> %s; entered again -> %s, the gang at (%d,%d) dir %d",
		       into.c_str(), trap.c_str(), maze()->getX(), maze()->getY(), maze()->getDir());

		// The maze map held, in a slot.
		fresh(0);
		_inventory->addItem("OBJ_INV_MAZE_MAP");
		showRoom(kGarden);
		showRoom(kHedge);
		const Common::String mapTo = until(5);
		int inSlot = 0;
		for (uint i = 0; i < Inventory::kSlotCount; i++)
			inSlot += _inventory->getSlot(i) == "OBJ_INV_MAZE_MAP" ? 1 : 0;
		debugC(3, kDebugScript, "maze check ride map: from the garden -> %s; the map in a slot %d, held %d", mapTo.c_str(), inSlot,
		       _inventory->hasItem("OBJ_INV_MAZE_MAP") ? 1 : 0);

		// The mutterings, as the scene they are.
		fresh(0);
		inFromGarden();
		_sound->stop();
		const bool started = _script->startScene(HedgeMazeRoom::kIdle[0]);
		Common::String spoke = "-";
		for (int t = 0; t < 30 && spoke == "-"; t++) {
			tick1();
			if (_sound->isPlaying() && _sound->getPlayingName().hasPrefix(HedgeMazeRoom::kIdle[0]))
				spoke = _sound->getPlayingName();
		}
		_script->skip();
		debugC(3, kDebugScript, "maze check ride mutterings: %s starts a scene %d, the line %s", HedgeMazeRoom::kIdle[0], started ? 1 : 0, spoke.c_str());
		maze()->setMutteringsForCheck(true);
	}

	// The maze map's markers and their destination rooms.
	{
		Common::String out;
		for (int i = 0; i < 4; i++)
			out += Common::String::format("%s%s->%s", i ? ", " : "", MazeMapRoom::kMarkers[i].object, MazeMapRoom::kMarkers[i].room);
		debugC(3, kDebugScript, "maze check map: %s", out.c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
