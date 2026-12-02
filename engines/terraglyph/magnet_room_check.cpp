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

// The checks of Hotspot Magnet's provider (WP-107): every room of the game
// entered through showRoom() as a player enters it, its opening skipped,
// then as it starts and again with the toolbar open. In each, the listing
// hook (its plan's 12.7: every target, its identity, label and point, and
// what makes a list fail), the show-all overrides, the `current` decision
// (5.5) and the per-room reachability check (5.8).

#include "common/debug.h"
#include "common/system.h"

#include "terraglyph/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/hotspot_magnet.h"
#include "terraglyph/inventory.h"
#include "terraglyph/room.h"
#include "terraglyph/room_class.h"
#include "terraglyph/room_script.h"
#include "terraglyph/sound.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/toolbar_rooms.h"
#include "terraglyph/wfr_rooms.h"

namespace Terraglyph {

namespace {

using HotspotMagnet::Direction;

const Direction kDirs[4] = { HotspotMagnet::kDirRight, HotspotMagnet::kDirDown, HotspotMagnet::kDirLeft, HotspotMagnet::kDirUp };
const char kDirNames[4] = { 'R', 'D', 'L', 'U' };
const Common::Rect kScreen(640, 480);

// Ticks a room gets to settle after its opening is skipped, and to open its
// toolbar.
const uint kSettleTicks = 400;
const uint kToolbarTicks = 400;

typedef Common::Array<Graphics::HotspotInfo> Targets;

/** The press graph: for each target and direction, the target a press selects. */
void pressGraph(const Targets &targets, Common::Array<int> &edges) {
	const uint n = targets.size();
	edges.resize(n * 4);
	for (uint i = 0; i < n; i++) {
		for (int d = 0; d < 4; d++)
			edges[i * 4 + d] = HotspotMagnet::navigate(targets, i, targets[i].position, kDirs[d], false);
	}
}

/** The targets reachable from @p from, forward along @p edges or backward against them. */
void reach(const Common::Array<int> &edges, uint n, uint from, bool forward, Common::Array<bool> &seen) {
	seen.clear();
	seen.resize(n, false);
	Common::Array<uint> stack;
	seen[from] = true;
	stack.push_back(from);
	while (!stack.empty()) {
		const uint at = stack.back();
		stack.pop_back();
		for (uint i = 0; i < n; i++) {
			if (seen[i])
				continue;
			bool linked = false;
			for (int d = 0; d < 4 && !linked; d++)
				linked = forward ? (i == at ? false : edges[at * 4 + d] == (int)i) : edges[i * 4 + d] == (int)at;
			if (linked) {
				seen[i] = true;
				stack.push_back(i);
			}
		}
	}
}

bool allSeen(const Common::Array<bool> &seen) {
	for (uint i = 0; i < seen.size(); i++) {
		if (!seen[i])
			return false;
	}
	return true;
}

Common::String describeId(const MagnetTarget &id) {
	return Common::String::format("%s %d", id.source == MagnetTarget::kRoom ? "room" : "class", id.index);
}

} // End of anonymous namespace

void TerraglyphEngine::checkMagnetRooms() {
	_checking = true;
	const uint32 started = _system->getMillis();
	const Common::String base = getFirstGameRoom();
	const char *const kWFR = "ROOM_P30_WFR";

	uint rooms = 0, states = 0, failures = 0, fallbacks = 0, empties = 0, unpointedCount = 0, toolbarStates = 0;
	uint currentChecks = 0, currentFailed = 0, classHovers = 0, dirtyChecks = 0, dirtyFailed = 0;
	uint32 slowestList = 0;
	Common::String slowestRoom, fallbackRooms, emptyRooms;

	struct Checker {
		TerraglyphEngine &e;
		uint &failures;

		void fail(const Common::String &room, const char *state, const Common::String &what) {
			failures++;
			debugC(3, kDebugScript, "magnet room %s %s: FAILED %s", room.c_str(), state, what.c_str());
		}

		/** The sprite a target's point must hit, or -1 for a class target with none. */
		int spriteOf(const MagnetTarget &id) {
			if (id.source == MagnetTarget::kRoom)
				return id.index;
			Common::Array<RoomClass::NavTarget> nav;
			if (e._roomClass)
				e._roomClass->addNavTargets(nav);
			return id.index < (int)nav.size() ? nav[id.index].sprite : -1;
		}

		void dump(const Targets &targets, const Common::Array<MagnetTarget> &ids, const Common::Array<int> &edges) {
			for (uint i = 0; i < targets.size(); i++) {
				Common::String presses;
				for (int d = 0; d < 4 && i * 4 + d < edges.size(); d++)
					presses += Common::String::format(" %c%d", kDirNames[d], edges[i * 4 + d]);
				debugC(3, kDebugScript, "magnet room   %u: %s %s (%d,%d)%s", i, describeId(ids[i]).c_str(), targets[i].name.encode().c_str(),
				       targets[i].position.x, targets[i].position.y, presses.c_str());
			}
		}
	} check = { *this, failures };

	// Ticks a room until input is free for two ticks running (12.7): each
	// scene, opening or class hold skipped, and the sound stopped, since the
	// ticks run faster than it and some rooms wait on their clips (a page
	// read out, Gummy's whistle). A room that enters itself again (the hotel
	// room's lamp) is entered again once; any other room asked for ends it.
	struct Settler {
		TerraglyphEngine &e;
		uint settle(const Common::String &name, Common::String &redirect, bool &skippedOut) {
			Common::String next;
			int movie = -1;
			bool followed = false, skipped = false;
			uint t = 0;
			for (uint idle = 0; t < kSettleTicks && idle < 2; t++) {
				next.clear();
				if (e.tickOnce(next, movie)) {
					if (next == name && !followed) {
						followed = true;
						e.showRoom(name);
						e._script->skip();
						idle = 0;
						continue;
					}
					redirect = next.empty() ? Common::String("a load") : next;
					skippedOut = skipped;
					break;
				}
				if (e._script->isBusy() || e._inventory->isInputBlocked() || (e._roomClass && e._roomClass->isBusy())) {
					if (e._roomClass && e._roomClass->isBusy() && e._roomClass->skip())
						skipped = true;
					else
						e._script->skip();
					e._sound->stop();
					idle = 0;
				} else {
					idle++;
				}
			}
			return t;
		}
	} settler = { *this };

	for (uint r = 0; r < _art->getRoomCount(); r++) {
		const Common::String name = _art->getRoomName(r);
		rooms++;

		// A fresh story and a fresh class, from one fixed room, with the
		// opening skipped (12.7).
		newGameForCheck();
		// What a new game sets that newGameForCheck() leaves: no clue waiting
		// to be named (the suspects' book holds input for one). And a time
		// on the vault's clock its hands don't start at, or the vault opens
		// on entry (Showdown's new game sets 12:00, which they do).
		setNewClue(false);
		setGameInt("ClockHour", 10);
		setGameInt("ClockMinute", 23);
		RoomClass *old;
		if (_roomClasses.tryGetVal(name, old)) {
			if (_roomClass == old)
				_roomClass = nullptr;
			delete old;
			_roomClasses.erase(name);
		}
		_mouseDown = false;
		showRoom(base);
		showRoom(name);
		// Wizard's Rule's clock is its song: held at the start.
		if (name == kWFR && _roomClass)
			static_cast<WizardsRuleRoom *>(_roomClass)->setClockForCheck(0);
		Common::String redirect = _requestedRoom;
		_requestedRoom.clear();
		_script->skip();
		bool skippedOut = false;
		uint t = redirect.empty() ? settler.settle(name, redirect, skippedOut) : 0;
		Common::String next;
		int movie = -1;

		for (int open = 0; open <= 1; open++) {
			const char *state = open ? "open" : "start";
			if (open) {
				// The toolbar opens as a click on the van opens it, where the
				// room shows the toolbar at all (5.8).
				if (!redirect.empty() || isToolbarHidden(name) || _inventory->getState() != Inventory::kStateParked)
					break;
				_inventory->click(_inventory->getVanSprite());
				uint w = 0;
				while (w < kToolbarTicks && _inventory->getState() != Inventory::kStateOpen) {
					next.clear();
					if (tickOnce(next, movie))
						break;
					w++;
				}
				// The tick the van stops on still shows the moving toolbar's hit
				// blocker in front (updateToolbar() returns before it hides it);
				// the next one hides it.
				for (int k = 0; k < 2; k++) {
					next.clear();
					tickOnce(next, movie);
				}
				if (_inventory->getState() != Inventory::kStateOpen) {
					check.fail(name, state, Common::String::format("the toolbar didn't open in %u ticks", w));
					break;
				}
				toolbarStates++;
				// The van's drive may start a scene: skipped as at entry.
				t = settler.settle(name, redirect, skippedOut);
				if (!redirect.empty()) {
					debugC(3, kDebugScript, "magnet room %s open: left for %s after %u ticks", name.c_str(), redirect.c_str(), t);
					break;
				}
			}
			states++;
			const uint failsBefore = failures;

			Targets targets;
			Common::Array<MagnetTarget> ids, unpointed;
			const uint32 before = _system->getMillis();
			buildMagnetTargets(targets, ids, &unpointed);
			const uint32 took = _system->getMillis() - before;
			if (took > slowestList || slowestRoom.empty()) {
				slowestList = took;
				slowestRoom = name;
			}
			const uint n = targets.size();
			uint fromClass = 0;
			for (uint i = 0; i < n; i++)
				fromClass += ids[i].source == MagnetTarget::kRoomClass;

			// Empty: why (4.6 rule 4, a redirect, or nothing eligible).
			if (n == 0) {
				empties++;
				const char *why = !redirect.empty() ? (skippedOut ? "input held, and a skip leaves" : "leaves by itself") :
				                  _script->isBusy() ? "a scene runs" :
				                  _inventory->isInputBlocked() ? "input held" :
				                  (_roomClass && _roomClass->isBusy()) ? "the class is busy" : "nothing eligible";
				debugC(3, kDebugScript, "magnet room %s %s: empty, %s%s%s after %u ticks", name.c_str(), state, why,
				       redirect.empty() ? "" : " to ", redirect.c_str(), t);
				emptyRooms += Common::String::format(" %s(%s)", name.c_str(), why);
				continue;
			}

			// The listing (12.7).
			debugC(3, kDebugScript, "magnet room %s %s: %u targets, %u from the class", name.c_str(), state, n, fromClass);
			for (uint i = 0; i < n; i++) {
				debugC(3, kDebugScript, "magnet room   %u: %s %s (%d,%d)", i, describeId(ids[i]).c_str(), targets[i].name.encode().c_str(),
				       targets[i].position.x, targets[i].position.y);
			}
			for (uint i = 0; i < unpointed.size(); i++) {
				const int s = check.spriteOf(unpointed[i]);
				const Common::Rect box = s >= 0 ? _currentRoom->getHitBox(s) : Common::Rect();
				// What a click at the box's centre would hit instead.
				const int hit = s >= 0 ? _currentRoom->hitTest((box.left + box.right) / 2, (box.top + box.bottom) / 2) : -1;
				debugC(3, kDebugScript, "magnet room %s %s: no point for %s %s, box %d,%d %dx%d, its centre hits %s", name.c_str(), state,
				       describeId(unpointed[i]).c_str(), s >= 0 ? _currentRoom->getLabel(s).c_str() : "-", box.left, box.top,
				       box.width(), box.height(), hit >= 0 ? _currentRoom->getLabel(hit).c_str() : "nothing");
				unpointedCount++;
			}
			// Exit-kind sprites with no destination aren't exits to the
			// provider (3.5): listed, so a class that clicks them is seen.
			if (!open) {
				Common::String noDest;
				for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
					if (_currentRoom->getKind(s) == Room::kKindExit && _currentRoom->getDestination(s).empty() && !_currentRoom->isDetached(s))
						noDest += " " + _currentRoom->getLabel(s);
				}
				if (!noDest.empty())
					debugC(3, kDebugScript, "magnet room %s: exit-kind sprites with no destination:%s", name.c_str(), noDest.c_str());
			}

			// What fails a list: a point off screen or missing its target, two
			// targets on one point, two toolbar targets on one index (H22).
			int perIndex[9] = {};
			for (uint i = 0; i < n; i++) {
				const Common::Point &p = targets[i].position;
				if (!kScreen.contains(p))
					check.fail(name, state, Common::String::format("target %u off screen", i));
				const int s = check.spriteOf(ids[i]);
				if (s >= 0 && _currentRoom->hitTest(p.x, p.y) != s)
					check.fail(name, state, Common::String::format("target %u's point hits sprite %d", i, _currentRoom->hitTest(p.x, p.y)));
				if (ids[i].source == MagnetTarget::kRoomClass && _roomClass->navTargetAt(p) != ids[i].index)
					check.fail(name, state, Common::String::format("target %u's point is class target %d", i, _roomClass->navTargetAt(p)));
				for (uint j = 0; j < i; j++) {
					if (targets[j].position == p)
						check.fail(name, state, Common::String::format("targets %u and %u share a point", j, i));
				}
				const int index = ids[i].source == MagnetTarget::kRoom ? _inventory->getToolbarIndex(ids[i].index) : -1;
				if (index >= 0 && index < 9 && ++perIndex[index] > 1)
					check.fail(name, state, Common::String::format("toolbar index %d has two targets", index));
			}
			if (name == kWFR && !open && fromClass != 6)
				check.fail(name, state, Common::String::format("%u bottles listed, not 6", fromClass));

			// The show-all display's list is the same list.
			Targets shown;
			getHotspotPositions(shown);
			bool same = shown.size() == n;
			for (uint i = 0; same && i < n; i++)
				same = shown[i].position == targets[i].position && shown[i].name == targets[i].name && shown[i].type == targets[i].type;
			if (!same)
				check.fail(name, state, "getHotspotPositions() differs from listTargets()");

			// hotspotDirty(): true after the room's entry, false with no
			// change, true after a hide or show and after a step (6.5).
			if (!open) {
				const bool entered = hotspotDirty();
				const bool again = hotspotDirty();
				bool hidden = true, shownAgain = true, stepped = true, settled = false;
				int s = -1;
				for (uint i = 0; i < n && s < 0; i++) {
					if (ids[i].source == MagnetTarget::kRoom)
						s = ids[i].index;
				}
				if (s >= 0) {
					_currentRoom->setHidden(s, true);
					hidden = hotspotDirty();
					_currentRoom->setHidden(s, false);
					shownAgain = hotspotDirty();
					const uint32 step = _currentRoom->getStep(s);
					const int mode = _currentRoom->getMode(s);
					if (_currentRoom->getStepCount(s) > 1) {
						_currentRoom->setStep(s, step == 0 ? 1 : 0);
						stepped = hotspotDirty();
						_currentRoom->setPlayer(s, mode, step);
						hotspotDirty();
					}
					settled = !hotspotDirty();
				} else {
					settled = true;
				}
				dirtyChecks++;
				if (!entered || again || !hidden || !shownAgain || !stepped || !settled) {
					dirtyFailed++;
					check.fail(name, state, Common::String::format("hotspotDirty() entered %d again %d hidden %d shown %d stepped %d settled %d",
					                                               entered, again, hidden, shownAgain, stepped, !settled));
				}
				// The restored sprite must list as before.
				Targets after;
				Common::Array<MagnetTarget> afterIds;
				listTargets(after, afterIds);
				bool restored = after.size() == n;
				for (uint i = 0; restored && i < n; i++)
					restored = after[i].position == targets[i].position && afterIds[i] == ids[i];
				if (!restored)
					check.fail(name, state, "the list changed after the sprite was restored");
			}

			// 5.5's `current`: the selection at its point and within the
			// slack, the cursor moved off, a stale point, hover, and nothing.
			for (uint i = 0; i < n; i++) {
				const Common::Point p = targets[i].position;
				bool dropped;
				int got = magnetCurrent(targets, ids, &ids[i], p, p, dropped);
				currentChecks++;
				if (got != (int)i || dropped) {
					currentFailed++;
					check.fail(name, state, Common::String::format("current: target %u selected at its point gives %d", i, got));
				}
				got = magnetCurrent(targets, ids, &ids[i], Common::Point(p.x + kMagnetPointSlack, p.y - kMagnetPointSlack), p, dropped);
				currentChecks++;
				if (got != (int)i || dropped) {
					currentFailed++;
					check.fail(name, state, Common::String::format("current: target %u within %d px gives %d", i, kMagnetPointSlack, got));
				}
				const Common::Point off(p.x + kMagnetPointSlack + 1, p.y);
				got = magnetCurrent(targets, ids, &ids[i], off, p, dropped);
				currentChecks++;
				if (!dropped || got != targetAt(ids, off)) {
					currentFailed++;
					check.fail(name, state, Common::String::format("current: target %u, cursor %d px off, gives %d, dropped %d", i,
					                                               kMagnetPointSlack + 1, got, dropped));
				}
				got = magnetCurrent(targets, ids, &ids[i], p, Common::Point(p.x, p.y + 4), dropped);
				currentChecks++;
				if (!dropped || got != (int)i) {
					currentFailed++;
					check.fail(name, state, Common::String::format("current: target %u with its point moved gives %d, dropped %d", i, got, dropped));
				}
				got = magnetCurrent(targets, ids, nullptr, p, p, dropped);
				currentChecks++;
				if (got != (int)i || dropped) {
					currentFailed++;
					check.fail(name, state, Common::String::format("current: hover on target %u gives %d", i, got));
				}
				classHovers += ids[i].source == MagnetTarget::kRoomClass;
			}
			// A point over no target, if the room has one on the 40 px grid.
			for (int y = 20; y < 480; y += 40) {
				int x = 20;
				for (; x < 640; x += 40) {
					if (targetAt(ids, Common::Point(x, y)) < 0)
						break;
				}
				if (x < 640) {
					bool dropped;
					const int got = magnetCurrent(targets, ids, &ids[0], Common::Point(x, y), targets[0].position, dropped);
					currentChecks++;
					if (got != -1 || !dropped) {
						currentFailed++;
						check.fail(name, state, Common::String::format("current: over nothing at %d,%d gives %d", x, y, got));
					}
					break;
				}
			}

			// 5.8: the press graph is strongly connected, the same with the
			// list reversed, and from no selection every press selects.
			Common::Array<int> edges;
			pressGraph(targets, edges);
			Common::Array<bool> fwd, bwd;
			reach(edges, n, 0, true, fwd);
			reach(edges, n, 0, false, bwd);
			if (!allSeen(fwd) || !allSeen(bwd)) {
				Common::String lost;
				for (uint i = 0; i < n; i++) {
					if (!fwd[i] || !bwd[i])
						lost += Common::String::format(" %u%s", i, !fwd[i] ? " (unreached from 0)" : " (can't reach 0)");
				}
				check.fail(name, state, "the press graph isn't strongly connected:" + lost);
				check.dump(targets, ids, edges);
			}
			const bool geometric = HotspotMagnet::isGeometricConnected(targets);
			if (!geometric) {
				// The stranded targets: those some target can't reach by 5.1's
				// choices alone.
				Common::Array<int> geo;
				geo.resize(n * 4);
				for (uint i = 0; i < n; i++) {
					for (int d = 0; d < 4; d++) {
						const int c = HotspotMagnet::geometricChoice(targets, targets[i].position, kDirs[d]);
						geo[i * 4 + d] = c < 0 ? (int)i : c;
					}
				}
				Common::String stranded;
				for (uint i = 0; i < n; i++) {
					Common::Array<bool> to;
					reach(geo, n, i, false, to);
					if (!allSeen(to))
						stranded += Common::String::format(" %u %s (%d,%d);", i, targets[i].name.encode().c_str(), targets[i].position.x,
						                                   targets[i].position.y);
				}
				fallbacks++;
				fallbackRooms += Common::String::format(" %s(%s)", name.c_str(), state);
				debugC(3, kDebugScript, "magnet room %s %s: needs the reading-order fallback; stranded:%s", name.c_str(), state, stranded.c_str());
			}
			Targets reversed;
			for (uint i = n; i-- > 0;)
				reversed.push_back(targets[i]);
			Common::Array<int> edgesR;
			pressGraph(reversed, edgesR);
			for (uint i = 0; i < n; i++) {
				for (int d = 0; d < 4; d++) {
					if (edges[i * 4 + d] != (int)(n - 1) - edgesR[(n - 1 - i) * 4 + d])
						check.fail(name, state, Common::String::format("reversed, target %u's %c press differs", i, kDirNames[d]));
				}
			}
			uint gridFails = 0;
			for (int y = 0; y <= 480; y += 40) {
				for (int x = 0; x <= 640; x += 40) {
					const Common::Point p(MIN(x, 639), MIN(y, 479));
					for (int d = 0; d < 4; d++)
						gridFails += HotspotMagnet::navigate(targets, -1, p, kDirs[d], false) < 0;
				}
			}
			if (gridFails)
				check.fail(name, state, Common::String::format("%u presses from no selection select nothing", gridFails));

			debugC(3, kDebugScript, "magnet room %s %s: %u targets, fallback %s, %s", name.c_str(), state, n, geometric ? "no" : "yes",
			       failures == failsBefore ? "ok" : "FAILED");
		}
		if (name == kWFR && _roomClass == getRoomClass(kWFR))
			static_cast<WizardsRuleRoom *>(_roomClass)->setClockForCheck(-2);
	}

	// Leave the game as a new game finds it.
	newGameForCheck();
	_sound->stop();
	_checking = false;
	debugC(3, kDebugScript, "magnet room check current: %u checks, %u failed, %u on class targets", currentChecks, currentFailed, classHovers);
	debugC(3, kDebugScript, "magnet room check dirty: %u rooms, %u failed", dirtyChecks, dirtyFailed);
	debugC(3, kDebugScript, "magnet room check fallback in %u:%s", fallbacks, fallbackRooms.c_str());
	debugC(3, kDebugScript, "magnet room check empty in %u:%s", empties, emptyRooms.c_str());
	debugC(3, kDebugScript, "magnet room check: %u rooms, %u states (%u with the toolbar open), %u failures, %u unpointed, "
	       "the slowest list %u ms (%s), %u ms in all", rooms, states, toolbarStates, failures, unpointedCount, slowestList,
	       slowestRoom.c_str(), _system->getMillis() - started);
}

} // End of namespace Terraglyph
