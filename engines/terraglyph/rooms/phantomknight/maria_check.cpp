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

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/rooms/phantomknight/maria.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkMaria() {
	// Phantom's Maria game (WP-064).
	const char *const kMariaRoom = "ROOM_Maria";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kMariaRoom;
	if (!found) {
		debugC(3, kDebugScript, "maria check: no Maria game");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *c = createRoomClass(*this, kMariaRoom);
		debugC(3, kDebugScript, "maria check classes: Maria %s", dynamic_cast<MariaGameRoom *>(c) ? "game" : "-");
		delete c;
	}
	const int savedDifficulty = _difficulty;
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto game = [&]() { return dynamic_cast<MariaGameRoom *>(getRoomClass(kMariaRoom)); };
	auto start = [&](int level) {
		newGameForCheck();
		_difficulty = level;
		showRoom(kMariaRoom);
		_sound->stop();
		return game();
	};
	auto mariaState = [&]() {
		MariaGameRoom *g = game();
		const int m = g->getMaria();
		if (m < 0)
			return Common::String("none");
		return Common::String::format("%s step %u", _currentRoom->getAnim(m).c_str(), _currentRoom->getStep(m));
	};
	auto playing = [&](const char *clip) { return _sound->isClipPlaying(clip) ? 1 : 0; };

	// The items each level generates, 40 times.
	{
		Common::String out;
		for (int level = 0; level < 3; level++) {
			bool count = true, split = true, floors = true, xs = true, depths = true, drawn = true, weights = true;
			for (int k = 0; k < 40; k++) {
				MariaGameRoom *g = start(level);
				Common::Array<MariaGameRoom::Item> &items = g->getItems();
				count = count && (int)items.size() == level * 2 + 6 && g->getTotal() == level * 2 + 6;
				int sum = 0;
				for (uint i = 0; i < items.size(); i++) {
					const MariaGameRoom::Item &it = items[i];
					sum += it.weight;
					weights = weights && (it.weight == 1 || it.weight == 2 || it.weight == 4) && (it.sound == (it.weight == 4 ? "Plate" : "Cup"));
					floors = floors && it.floor >= 443 && it.floor <= 469 && it.y == it.floor && it.resting;
					xs = xs && it.x >= 20 && it.x <= 619;
					depths = depths && _currentRoom->getDepth(it.sprite) == (int)it.floor - 393;
					drawn = drawn && _currentRoom->hasFrame(it.sprite) && _currentRoom->getAnim(it.sprite) == "ANIM_" + it.name + "IDLE";
				}
				// A split into two equal pans exists.
				bool can[64] = { true };
				for (uint i = 0; i < items.size(); i++) {
					for (int s = 63; s >= items[i].weight; s--)
						can[s] = can[s] || can[s - items[i].weight];
				}
				split = split && sum % 2 == 0 && sum / 2 < 64 && can[sum / 2];
			}
			out += Common::String::format("%slevel %d: %d items %d, weights 1 2 4 by kind %d, a balanced split %d, floors 443-469 resting %d, x 20-619 %d, depth floor - 393 %d, drawn %d",
			                              level ? "; " : "", level, level * 2 + 6, count ? 1 : 0, weights ? 1 : 0, split ? 1 : 0, floors ? 1 : 0, xs ? 1 : 0,
			                              depths ? 1 : 0, drawn ? 1 : 0);
		}
		debugC(3, kDebugScript, "maria check items: %s", out.c_str());
	}

	// The room: Maria, the way out, the timers.
	{
		MariaGameRoom *g = start(0);
		const int m = g->getMaria();
		int exitSprite = -1;
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == "OBJ_MARIAGAME_EXIT")
				exitSprite = s;
		}
		const Common::String maria = m >= 0 ? Common::String::format("%s mode %d step %u depth %d", _currentRoom->getAnim(m).c_str(), _currentRoom->getMode(m),
		                                                             _currentRoom->getStep(m), _currentRoom->getDepth(m))
		                                    : Common::String("none");
		const Common::String way = exitSprite >= 0 ? _currentRoom->getDestination(exitSprite) : Common::String("none");
		const int timer = g->getExitTimer();
		const int rebalancing = g->isRebalancing() ? 1 : 0;
		tick1();
		const int after = g->isRebalancing() ? 1 : 0;
		debugC(3, kDebugScript, "maria check room: Maria %s; the way out to %s; timer %d; rebalancing %d, after a tick %d, Maria %s", maria.c_str(), way.c_str(), timer,
		       rebalancing, after, mariaState().c_str());
	}

	// A throw: from (300, 200) at (4, 0) to its floor at 460.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		const int i = g->addItemForCheck(460, 0, 1, 300);
		MariaGameRoom::Item &it = g->getItems()[i];
		it.x = 300;
		it.y = 200;
		it.vx = 4;
		it.vy = 0;
		it.resting = false;
		int landed = -1, spin = 0;
		Common::String at;
		for (int t = 1; t <= 60 && landed < 0; t++) {
			tick1();
			MariaGameRoom::Item &now = g->getItems()[i];
			spin = spin || playing("Maria.Spin");
			if (now.resting) {
				landed = t;
				at = Common::String::format("(%d, %d)", (int)now.x, (int)now.y);
			}
		}
		const int spinAfterLanding = playing("Maria.Spin");
		tick1();
		const int floorSound = playing("Maria.Floor.Cup.1") || playing("Maria.Floor.Cup.2");
		const int spinAfter = playing("Maria.Spin");
		debugC(3, kDebugScript, "maria check throw: landed at tick %d at %s; Maria.Spin while flying %d, as it lands %d, a tick on %d; Maria.Floor.Cup a tick on %d", landed,
		       at.c_str(), spin, spinAfterLanding, spinAfter, floorSound);
	}

	// Off the right wall.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		const int i = g->addItemForCheck(460, 1, 0, 630);
		MariaGameRoom::Item &it = g->getItems()[i];
		it.y = 200;
		it.vx = 10;
		it.vy = 0;
		it.resting = false;
		tick1();
		const MariaGameRoom::Item &a = g->getItems()[i];
		const Common::String one = Common::String::format("x %g vx %g, Maria.Bounce %d", a.x, a.vx, playing("Maria.Bounce"));
		tick1();
		const MariaGameRoom::Item &b = g->getItems()[i];
		debugC(3, kDebugScript, "maria check wall: tick 1: %s; tick 2: x %g", one.c_str(), b.x);
	}

	// Taken, carried and thrown.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		const int i = g->addItemForCheck(460, 2, 1, 300);
		const int s = g->getItems()[i].sprite;
		_mousePos = Common::Point(310, 455);
		g->release(s);
		tick1();
		const MariaGameRoom::Item &a = g->getItems()[i];
		Common::String out = Common::String::format("taken: carried %d, cursor hidden %d, offset (%g, %g)", a.dragging ? 1 : 0, g->hidesCursor() ? 1 : 0, a.offX, a.offY);
		static const int kPath[][2] = { { 330, 445 }, { 350, 435 }, { 370, 425 } };
		for (uint k = 0; k < ARRAYSIZE(kPath); k++) {
			_mousePos = Common::Point(kPath[k][0], kPath[k][1]);
			if (k == ARRAYSIZE(kPath) - 1)
				g->release(-1);
			tick1();
		}
		const MariaGameRoom::Item &b = g->getItems()[i];
		out += Common::String::format("; let go at (%g, %g): carried %d, resting %d, pan %d, speed (%g, %g), %s mode %d, Maria.Throw.Cup %d, cursor hidden %d", b.x, b.y,
		                              b.dragging ? 1 : 0, b.resting ? 1 : 0, b.pan, b.vx, b.vy, _currentRoom->getAnim(s).c_str(), _currentRoom->getMode(s),
		                              playing("Maria.Throw.Cup"), g->hidesCursor() ? 1 : 0);
		debugC(3, kDebugScript, "maria check carry: %s", out.c_str());
	}

	// Into the first pan: Maria tilts, then is HAPPY again.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		for (int t = 0; t < 40; t++)
			tick1();
		const int i = g->addItemForCheck(460, 0, 1, 200);
		MariaGameRoom::Item &it = g->getItems()[i];
		it.y = 120;
		it.resting = false;
		it.pan = g->panAt(200, 120, it.panX, it.panY);
		Common::String out = Common::String::format("from (200, 120): pan %d at (%g, %g)", it.pan, it.panX, it.panY);
		int landed = -1, happy = -1;
		Common::String tilt;
		for (int t = 1; t <= 80; t++) {
			tick1();
			const MariaGameRoom::Item &now = g->getItems()[i];
			if (landed < 0 && now.resting) {
				landed = t;
				tilt = Common::String::format("landed at tick %d: pan 1 holds %u, Maria.Place.Cup %d, Maria %s, the cup at (%g, %g) depth %d", t, g->getPan(1).size(),
				                              playing("Maria.Place.Cup"), mariaState().c_str(), now.x, now.y, _currentRoom->getDepth(now.sprite));
			}
			if (landed > 0 && t == landed + 1)
				tilt += Common::String::format("; a tick on rebalancing %d", g->isRebalancing() ? 1 : 0);
			if (landed > 0 && happy < 0 && _currentRoom->getAnim(g->getMaria()) == "ANIM_MARIAGAME_MARIAHAPPY")
				happy = t;
		}
		out += Common::String::format("; %s; HAPPY again at tick %d, %s", tilt.c_str(), happy, mariaState().c_str());
		debugC(3, kDebugScript, "maria check pan: %s", out.c_str());
	}

	// Only a pan's top item can be taken.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		const int a = g->addItemForCheck(460, 0, 1, 100);
		const int b = g->addItemForCheck(460, 1, 1, 150);
		g->placeOnPan(a, 1);
		g->placeOnPan(b, 1);
		Common::String out = Common::String::format("two in pan 1: the bottom one may be taken %d, the top %d", g->isPickable(a) ? 1 : 0, g->isPickable(b) ? 1 : 0);
		g->release(g->getItems()[a].sprite);
		tick1();
		out += Common::String::format("; the bottom clicked: carried %d", g->getItems()[a].dragging ? 1 : 0);
		g->release(g->getItems()[b].sprite);
		tick1();
		out += Common::String::format("; the top clicked: carried %d, pan 1 holds %u, its depth %d", g->getItems()[b].dragging ? 1 : 0, g->getPan(1).size(),
		                              _currentRoom->getDepth(g->getItems()[b].sprite));
		debugC(3, kDebugScript, "maria check top: %s", out.c_str());
	}

	// Tipped over: a plate and a cup, 5, in the first pan.
	{
		MariaGameRoom *g = start(0);
		g->clearItemsForCheck();
		tick1();
		const int a = g->addItemForCheck(450, 0, 2, 100);
		const int b = g->addItemForCheck(460, 1, 1, 150);
		g->placeOnPan(a, 1);
		g->placeOnPan(b, 1);
		Common::String steps;
		int fell = -1;
		for (int t = 1; t <= 6; t++) {
			tick1();
			steps += Common::String::format("%s%u", t > 1 ? " " : "", _currentRoom->getStep(g->getMaria()));
			if (fell < 0 && g->getPan(1).empty())
				fell = t;
		}
		const MariaGameRoom::Item &ia = g->getItems()[a];
		const MariaGameRoom::Item &ib = g->getItems()[b];
		debugC(3, kDebugScript, "maria check tip: Maria's steps %s; fell off at tick %d; pans %u %u; resting %d %d; depths %d %d; rebalancing %d", steps.c_str(), fell,
		       g->getPan(1).size(), g->getPan(2).size(), ia.resting ? 1 : 0, ib.resting ? 1 : 0, _currentRoom->getDepth(ia.sprite), _currentRoom->getDepth(ib.sprite),
		       g->isRebalancing() ? 1 : 0);
	}

	// Won: every item in the pans, balanced.
	{
		MariaGameRoom *g = start(0);
		tick1();
		Common::Array<MariaGameRoom::Item> &items = g->getItems();
		int sum = 0;
		for (uint i = 0; i < items.size(); i++)
			sum += items[i].weight;
		// A subset of half the weight goes in the first pan.
		int from[64];
		for (int s = 0; s < 64; s++)
			from[s] = -2;
		from[0] = -1;
		for (uint i = 0; i < items.size(); i++) {
			for (int s = 63; s >= items[i].weight; s--) {
				if (from[s] == -2 && from[s - items[i].weight] != -2)
					from[s] = i;
			}
		}
		Common::Array<bool> first(items.size(), false);
		for (int s = sum / 2; s > 0 && from[s] >= 0; s -= items[from[s]].weight)
			first[from[s]] = true;
		for (uint i = 0; i < items.size(); i++) {
			if (first[i])
				g->placeOnPan(i, 1);
		}
		for (uint i = 0; i < items.size(); i++) {
			if (!first[i])
				g->placeOnPan(i, 2);
		}
		const uint pan1 = g->getPan(1).size(), pan2 = g->getPan(2).size();
		int won = -1, wrapped = -1;
		Common::String state, dest;
		for (int t = 1; t <= 400 && dest.empty(); t++) {
			tick1();
			if (won < 0 && getGameFlag("MariaPuzzle")) {
				won = t;
				state = Common::String::format("MariaPuzzle %s, held %d, timer %d", getGameString("MariaPuzzle").c_str(), g->isBusy() ? 1 : 0, g->getExitTimer());
			}
			if (won > 0 && wrapped < 0 && g->getExitTimer() == 129600)
				wrapped = t;
			dest = next;
		}
		debugC(3, kDebugScript, "maria check win: every item in a pan %d; won at tick %d: %s; the way back asked at tick %d; then to %s",
		       (int)(pan1 + pan2) == g->getTotal() ? 1 : 0, won, state.c_str(), wrapped, dest.c_str());
	}

	// -----------------------------------------------------------------------
	// The game played through the engine's event path (WP-122): mouse moves,
	// the button down and up, as the run loop takes them.
	{
		auto ev = [&](Common::EventType type, const Common::Point &p) {
			Common::Event e;
			e.type = type;
			e.mouse = p;
			handleEvent(e);
		};
		auto drawn = [&]() { return _currentRoom->getCursorAnim().empty() ? Common::String("-") : _currentRoom->getCursorAnim(); };
		// A point on @p target: the 3-pixel grid first, then every pixel.
		auto pointOn = [&](int target) {
			for (int stepBy = 3; stepBy >= 1; stepBy -= 2)
				for (int y = 0; y < 480; y += stepBy)
					for (int x = 0; x < 640; x += stepBy)
						if (target >= 0 && _currentRoom->hitTest(x, y) == target)
							return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto hoverOn = [&](int target) {
			const Common::Point p = pointOn(target);
			if (p.x < 0)
				return Common::String("none");
			ev(Common::EVENT_MOUSEMOVE, p);
			return drawn();
		};
		auto clickAt = [&](const Common::Point &p) {
			ev(Common::EVENT_MOUSEMOVE, p);
			ev(Common::EVENT_LBUTTONDOWN, p);
			ev(Common::EVENT_LBUTTONUP, p);
		};
		// The first item resting on the floor, and a point on it.
		auto floorItem = [&](MariaGameRoom *g, Common::Point &at) {
			for (uint i = 0; i < g->getItems().size(); i++) {
				const MariaGameRoom::Item &it = g->getItems()[i];
				if (it.resting && !it.pan && it.y == it.floor) {
					at = pointOn(it.sprite);
					if (at.x >= 0)
						return (int)i;
				}
			}
			return -1;
		};
		auto fromDining = [&](int level) {
			showRoom("ROOM_P12_Dining_Room");
			newGameForCheck();
			_difficulty = level;
			showRoom("ROOM_P12_Dining_Room");
			_sound->stop();
			showRoom(kMariaRoom);
			_sound->stop();
			for (int t = 0; t < 3; t++)
				tick1();
			return game();
		};

		// Entry and the hovers.
		MariaGameRoom *g = fromDining(0);
		Common::Point at;
		int i = floorItem(g, at);
		int exitSprite = -1;
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
			if (!_currentRoom->getDestination(s).empty())
				exitSprite = (int)s;
		Common::String out = Common::String::format("Maria %s; hover on an item %s, the way out %s (to %s), Maria %s", mariaState().c_str(),
		                                            i >= 0 ? hoverOn(g->getItems()[i].sprite).c_str() : "none", hoverOn(exitSprite).c_str(),
		                                            exitSprite >= 0 ? _currentRoom->getDestination(exitSprite).c_str() : "-", hoverOn(g->getMaria()).c_str());
		debugC(3, kDebugScript, "maria check play entry: %s", out.c_str());

		// A click on an item, a path, a click: taken, then thrown.
		{
			ev(Common::EVENT_MOUSEMOVE, at);
			ev(Common::EVENT_LBUTTONDOWN, at);
			tick1();
			const bool afterDown = g->getItems()[i].dragging;
			ev(Common::EVENT_LBUTTONUP, at);
			tick1();
			ev(Common::EVENT_MOUSEMOVE, at);
			const MariaGameRoom::Item &a = g->getItems()[i];
			out = Common::String::format("down on item %d at %d,%d: carried %d; up: carried %d, cursor %s", i, at.x, at.y, afterDown ? 1 : 0, a.dragging ? 1 : 0,
			                             drawn().c_str());
			// Carried up and left in steps; the last move and the click in one
			// tick, so the throw has its speed.
			const Common::Point path[] = { Common::Point(at.x - 20, at.y - 15), Common::Point(at.x - 40, at.y - 30), Common::Point(at.x - 60, at.y - 45) };
			for (uint k = 0; k + 1 < ARRAYSIZE(path); k++) {
				ev(Common::EVENT_MOUSEMOVE, path[k]);
				tick1();
			}
			clickAt(path[2]);
			tick1();
			const MariaGameRoom::Item &b = g->getItems()[i];
			const Common::String afterThrow = Common::String::format("carried %d, resting %d, pan %d, speed (%g, %g), %s", b.dragging ? 1 : 0, b.resting ? 1 : 0, b.pan,
			                                                         b.vx, b.vy, _currentRoom->getAnim(b.sprite).c_str());
			ev(Common::EVENT_MOUSEMOVE, path[2]);
			out += Common::String::format("; moved and clicked at %d,%d: %s, Maria.Throw %d, cursor %s", path[2].x, path[2].y, afterThrow.c_str(),
			                              playing("Maria.Throw.Cup") || playing("Maria.Throw.Plate"), drawn().c_str());
			debugC(3, kDebugScript, "maria check play throw: %s", out.c_str());
		}

		// A drag: down on an item, moved off it, up.
		{
			g = fromDining(0);
			i = floorItem(g, at);
			ev(Common::EVENT_MOUSEMOVE, at);
			ev(Common::EVENT_LBUTTONDOWN, at);
			tick1();
			const bool afterDown = g->getItems()[i].dragging;
			const Common::Point away(at.x < 320 ? at.x + 90 : at.x - 90, at.y - 60);
			ev(Common::EVENT_MOUSEMOVE, Common::Point((at.x + away.x) / 2, (at.y + away.y) / 2));
			tick1();
			ev(Common::EVENT_MOUSEMOVE, away);
			tick1();
			const int under = _currentRoom->hitTest(away.x, away.y);
			ev(Common::EVENT_LBUTTONUP, away);
			tick1();
			const MariaGameRoom::Item &c = g->getItems()[i];
			debugC(3, kDebugScript, "maria check play drag: down on item %d at %d,%d: carried %d; up at %d,%d (over %s): carried %d, at (%g, %g), cursor %s", i, at.x, at.y,
			       afterDown ? 1 : 0, away.x, away.y, under >= 0 ? _currentRoom->getLabel(under).c_str() : "-", c.dragging ? 1 : 0, c.x, c.y, drawn().c_str());
		}

		// Into the first tray: taken, moved over it, let go.
		{
			g = fromDining(0);
			i = floorItem(g, at);
			clickAt(at);
			tick1();
			float px = 0, py = 0;
			Common::Point over(-1, -1);
			for (int y = 60; y < 300 && over.x < 0; y += 5)
				for (int x = 20; x < 620 && over.x < 0; x += 5)
					if (g->panAt((float)x, (float)y, px, py) == 1)
						over = Common::Point(x, y);
			const MariaGameRoom::Item &held = g->getItems()[i];
			const Common::Point mouseAt(over.x + (int)held.offX, over.y + (int)held.offY);
			for (int k = 1; k <= 4; k++) {
				ev(Common::EVENT_MOUSEMOVE, Common::Point(at.x + (mouseAt.x - at.x) * k / 4, at.y + (mouseAt.y - at.y) * k / 4));
				tick1();
			}
			clickAt(mouseAt);
			int landed = -1;
			Common::String tilt;
			for (int t = 1; t <= 60 && landed < 0; t++) {
				tick1();
				if (g->getItems()[i].resting && g->getItems()[i].pan) {
					landed = t;
					tilt = Common::String::format("in pan %d at tick %d, Maria %s", g->getItems()[i].pan, t, mariaState().c_str());
				}
			}
			debugC(3, kDebugScript, "maria check play tray: over pan 1 at %d,%d, the mouse at %d,%d; %s", over.x, over.y, mouseAt.x, mouseAt.y,
			       landed > 0 ? tilt.c_str() : "never landed in a pan");
		}
	}

	_difficulty = savedDifficulty;
	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
