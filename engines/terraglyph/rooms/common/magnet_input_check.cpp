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

// The scripted passes of Hotspot Magnet's input (WP-162, item 12): with
// Hotspot Assist on for the check's length, the test_script verbs (nav, ok,
// okhold) in a few rooms of the game, entered through showRoom() as a player
// enters them. A press moves the cursor to the target navigate() gives; OK
// on an exit leaves by it and on a clickable plays it; a long OK switches the
// mode and clicks nothing; cursor mode doesn't navigate and clicks at the
// pointer; each room starts in its mode; the corral's OK clicks with no
// target; and a click's release comes after one tick, with none left after
// a room change, a movie or a pause.

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/file.h"
#include "common/system.h"

#include "terraglyph/audio/sound.h"
#include "terraglyph/detection.h"
#include "terraglyph/formats/art_archive.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/hotspot_magnet/navigation.h"
#include "terraglyph/metaengine.h"
#include "terraglyph/rooms/class.h"
#include "terraglyph/rooms/script.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

using HotspotMagnet::kModeCursor;
using HotspotMagnet::kModeMagnet;

const uint kSettleTicks = 400;
const uint kExitTicks = 3000;
const char *const kDirWords[4] = { "up", "down", "left", "right" };

typedef Common::Array<Graphics::HotspotInfo> Targets;

/** The keymaps initKeymaps() gives @p target: each one's id and its actions' default inputs. */
Common::String describeKeymaps(const char *target, uint &count, uint &joyA, uint &joyCenter) {
	TerraglyphMetaEngine meta;
	Common::KeymapArray keymaps = meta.initKeymaps(target);
	Common::String out;
	count = keymaps.size();
	joyA = joyCenter = 0;
	for (uint k = 0; k < keymaps.size(); k++) {
		out += Common::String::format("%s%s [", k ? " " : "", keymaps[k]->getId().c_str());
		bool hasA = false, hasCenter = false;
		const Common::Keymap::ActionArray &actions = keymaps[k]->getActions();
		for (uint a = 0; a < actions.size(); a++) {
			out += Common::String::format("%s%s:", a ? " " : "", actions[a]->id);
			const Common::Array<Common::String> &inputs = actions[a]->getDefaultInputMapping();
			for (uint i = 0; i < inputs.size(); i++) {
				out += Common::String::format("%s%s", i ? "," : "", inputs[i].c_str());
				hasA = hasA || inputs[i] == "JOY_A";
				hasCenter = hasCenter || inputs[i] == "JOY_CENTER";
			}
		}
		out += "]";
		joyA += hasA;
		joyCenter += hasCenter;
		delete keymaps[k];
	}
	return out;
}

} // End of anonymous namespace

void TerraglyphEngine::checkMagnetInput() {
	_checking = true;
	const bool wasOn = _magnetOn;
	_magnetOn = true;
	_magnetInput = HotspotMagnet::InputAdapter();
	_magnetWarp = Common::Point(-1, -1);
	_magnetReleaseTicks = -1;
	const bool showdown = getGameId() == "showdown";
	const Common::String base = getFirstGameRoom();
	uint passes = 0, failed = 0;

	struct Checker {
		TerraglyphEngine &e;
		uint &passes, &failed;
		void expect(bool ok, const Common::String &room, const Common::String &what) {
			passes++;
			if (!ok)
				failed++;
			debugC(3, kDebugScript, "magnet input %s: %s %s", room.c_str(), what.c_str(), ok ? "ok" : "FAILED");
		}
		/** The events the cursor adapter pushed, as the run loop takes them. */
		void pump() {
			Common::Event ev;
			while (e._system->getEventManager()->pollEvent(ev))
				e.handleEvent(ev);
		}
		void verb(const char *step) {
			bool known = false;
			const bool done = e.runMagnetVerb(step, known);
			if (!known || !done)
				debugC(3, kDebugScript, "magnet input: verb %s refused", step);
			pump();
		}
		bool tick() {
			Common::String next;
			int movie = -1;
			return e.tickOnce(next, movie);
		}
		/** A long OK as okhold gives it: down, the time, a tick, up. */
		void okHold(uint32 ms) {
			e.magnetAction(HotspotMagnet::kActOk, true);
			e._system->delayMillis(ms);
			tick();
			e.magnetAction(HotspotMagnet::kActOk, false);
		}
		bool noClick() const { return e._magnetReleaseTicks < 0 && !e._mouseDown; }
		bool clickPending() const { return e._magnetReleaseTicks == 1 && e._mouseDown; }
		/** Enter @p room from a fresh game, its opening skipped, until input is free for two ticks. */
		bool enter(const Common::String &room) {
			e.newGameForCheck();
			e.setNewClue(false);
			e.showRoom(room);
			e._requestedRoom.clear();
			for (uint t = 0, idle = 0; t < kSettleTicks && idle < 2; t++) {
				if (tick())
					return false;
				if (e._script->isBusy() || e._inventory->isInputBlocked() || (e._roomClass && e._roomClass->isBusy())) {
					if (!(e._roomClass && e._roomClass->isBusy() && e._roomClass->skip()))
						e._script->skip();
					e._sound->stop();
					idle = 0;
				} else {
					idle++;
				}
			}
			return e._currentRoom->getName() == room;
		}
		/** The cursor moved there as a mouse would, then the events taken. */
		void mouseTo(const Common::Point &p) {
			e.handleMouse(false, p);
			e._magnetWarp = Common::Point(-1, -1);
		}
		/** The first listed target of a room sprite that @p want accepts, or -1. */
		int find(const Targets &targets, const Common::Array<MagnetTarget> &ids, bool exit) {
			for (uint i = 0; i < ids.size(); i++) {
				if (ids[i].source != MagnetTarget::kRoom)
					continue;
				const int s = ids[i].index;
				if (exit ? !e._currentRoom->getDestination(s).empty() : e._currentRoom->isClickable(s))
					return i;
			}
			return -1;
		}
	} check = { *this, passes, failed };

	// 0. The keymaps (its plan's 6.4): WP-113's alone with the key unset,
	// false, not a bool, or for a Gen 2 game; the three with it on, JOY_A and
	// JOY_CENTER each in one.
	{
		const char *const target = _targetName.c_str();
		const bool had = ConfMan.hasKey("hotspot_assist", _targetName);
		const Common::String old = had ? ConfMan.get("hotspot_assist", _targetName) : Common::String();
		uint count = 0, joyA = 0, joyCenter = 0;
		ConfMan.removeKey("hotspot_assist", _targetName);
		const Common::String unset = describeKeymaps(target, count, joyA, joyCenter);
		debugC(3, kDebugScript, "magnet input keymaps, Hotspot Assist unset: %s", unset.c_str());
		check.expect(count == 1 && joyA == 1 && joyCenter == 1, getGameId(), "keymaps unset: terraglyph-default alone");
		static const char *const offValues[] = { "false", "maybe" };
		for (uint v = 0; v < ARRAYSIZE(offValues); v++) {
			ConfMan.set("hotspot_assist", offValues[v], _targetName);
			check.expect(describeKeymaps(target, count, joyA, joyCenter) == unset, getGameId(),
			             Common::String::format("keymaps with hotspot_assist=%s as unset", offValues[v]));
		}
		ConfMan.set("hotspot_assist", "true", _targetName);
		const Common::String on = describeKeymaps(target, count, joyA, joyCenter);
		debugC(3, kDebugScript, "magnet input keymaps, Hotspot Assist on: %s", on.c_str());
		check.expect(count == 3 && joyA == 1 && joyCenter == 1, getGameId(), "keymaps on: three, JOY_A and JOY_CENTER in one each");
		// A Gen 2 game with the key on gets WP-113's.
		const char *const gen2 = "wp162-check-gen2";
		ConfMan.addGameDomain(gen2);
		ConfMan.set("gameid", "jinxsphinx", gen2);
		ConfMan.set("hotspot_assist", "true", gen2);
		const Common::String jinx = describeKeymaps(gen2, count, joyA, joyCenter);
		ConfMan.removeGameDomain(gen2);
		check.expect(jinx == unset, "jinxsphinx", "keymaps with hotspot_assist=true as unset (Gen 2)");
		ConfMan.removeKey("hotspot_assist", _targetName);
		if (had)
			ConfMan.set("hotspot_assist", old, _targetName);
	}

	// 1. The first game room: it starts in Magnet mode, and each press from
	// the cursor goes where navigate() says.
	{
		const bool entered = check.enter(base);
		check.expect(entered, base, "entered");
		check.expect(_magnetInput.getMode() == kModeMagnet, base, "starts in Magnet mode");
		check.mouseTo(Common::Point(320, 240));
		Targets targets;
		Common::Array<MagnetTarget> ids;
		for (int d = 0; d < 4; d++) {
			listTargets(targets, ids);
			bool dropped = false;
			const int current = magnetCurrent(targets, ids, nullptr, _mousePos, _magnetWarp, dropped);
			const int want = HotspotMagnet::navigate(targets, current, _mousePos, (HotspotMagnet::Direction)d, false);
			check.verb(Common::String::format("nav %s", kDirWords[d]).c_str());
			const bool moved = want >= 0 && _magnetWarp == targets[want].position && _mousePos == targets[want].position;
			// The cursor's point hit-tests to the target: the next press starts there.
			Targets again;
			Common::Array<MagnetTarget> againIds;
			listTargets(again, againIds);
			const int under = targetAt(againIds, _mousePos);
			const bool hovered = want >= 0 && under >= 0 && againIds[under] == ids[want];
			check.expect(moved && hovered, base,
			             Common::String::format("nav %s to %s at %d,%d", kDirWords[d], want >= 0 ? targets[want].name.encode().c_str() : "-",
			                                    want >= 0 ? targets[want].position.x : -1, want >= 0 ? targets[want].position.y : -1));
		}

		// 2. A long OK switches to cursor mode and clicks nothing; there a
		// press moves nothing and OK clicks at the pointer; a long OK again
		// switches back.
		check.okHold(700);
		check.expect(_magnetInput.getMode() == kModeCursor && check.noClick(), base, "okhold 700 to cursor mode, no click");
		const Common::Point pointer = _mousePos, warp = _magnetWarp;
		check.verb("nav right");
		check.expect(_mousePos == pointer && _magnetWarp == warp, base, "nav right in cursor mode moves nothing");
		check.mouseTo(Common::Point(5, 5));
		check.verb("ok");
		const bool pending = check.clickPending() && _magnetReleaseAt == Common::Point(5, 5);
		check.tick();
		check.expect(pending && check.noClick(), base, "ok in cursor mode clicks at the pointer, released after a tick");
		check.okHold(700);
		check.expect(_magnetInput.getMode() == kModeMagnet && check.noClick(), base, "okhold 700 to Magnet mode, no click");
		// A short OK stays short.
		check.okHold(100);
		check.expect(_magnetInput.getMode() == kModeMagnet, base, "okhold 100 stays in Magnet mode");
		check.tick();
	}

	// 3. OK on an exit leaves by it: the first room, in the art's order,
	// whose first listed exit the game lets the gang take now (a room's class
	// may keep them, as the town centre does until a snack). Each exit tried
	// is logged.
	{
		bool left = false;
		uint tried = 0;
		for (uint r = 0; r < _art->getRoomCount() && !left && tried < 12; r++) {
			const Common::String name = _art->getRoomName(r);
			if (!name.hasPrefix("ROOM_P") || !check.enter(name))
				continue;
			Targets targets;
			Common::Array<MagnetTarget> ids;
			listTargets(targets, ids);
			const int exit = check.find(targets, ids, true);
			if (exit < 0)
				continue;
			tried++;
			const Common::String to = _currentRoom->getDestination(ids[exit].index);
			moveCursorTo(targets[exit].position);
			check.pump();
			check.verb("ok");
			const bool clicked = check.clickPending();
			check.tick();
			const bool released = check.noClick();
			Common::String next;
			int movie = -1;
			for (uint t = 0; t < kExitTicks; t++) {
				if (tickOnce(next, movie))
					break;
				_script->skip();
				_sound->stop();
			}
			_requestedRoom.clear();
			left = clicked && released && next.equalsIgnoreCase(to);
			if (left)
				check.expect(true, name, Common::String::format("ok on exit %s leaves for %s", targets[exit].name.encode().c_str(), to.c_str()));
			else
				debugC(3, kDebugScript, "magnet input %s: ok on exit %s: clicked %d, released %d, went to %s", name.c_str(),
				       targets[exit].name.encode().c_str(), clicked, released, next.empty() ? "-" : next.c_str());
		}
		if (!left)
			check.expect(false, base, Common::String::format("an exit OK leaves by, in %u rooms tried", tried));
	}

	// 4. OK on a clickable plays it: the first room, in the art's order,
	// with one listed.
	{
		bool found = false;
		for (uint r = 0; r < _art->getRoomCount() && !found; r++) {
			const Common::String name = _art->getRoomName(r);
			if (!name.hasPrefix("ROOM_P") || !check.enter(name))
				continue;
			Targets targets;
			Common::Array<MagnetTarget> ids;
			listTargets(targets, ids);
			const int c = check.find(targets, ids, false);
			if (c < 0)
				continue;
			found = true;
			moveCursorTo(targets[c].position);
			check.pump();
			check.verb("ok");
			check.tick();
			const int s = ids[c].index;
			check.expect(_script->isClickablePlaying(s) || _script->isBusy(), name,
			             Common::String::format("ok on clickable %s plays it", targets[c].name.encode().c_str()));
		}
		if (!found)
			check.expect(false, base, "a room with a clickable listed");
	}

	// 5. Each room's starting mode: the pointer rooms in cursor mode, Big
	// Head keeping the player's, the rest in Magnet mode (H10).
	{
		const char *const pointerRooms[] = { "ROOM_P32_Pie_Noon", "ROOM_P31_KST", "ROOM_Maria" };
		for (uint i = 0; i < ARRAYSIZE(pointerRooms); i++) {
			if (!isRoomName(pointerRooms[i]))
				continue;
			showRoom(pointerRooms[i]);
			check.expect(_magnetInput.getMode() == kModeCursor, pointerRooms[i], "starts in cursor mode");
			showRoom("ROOM_Big_Head");
			check.expect(_magnetInput.getMode() == kModeCursor, "ROOM_Big_Head", "keeps cursor mode");
			showRoom(base);
			check.expect(_magnetInput.getMode() == kModeMagnet, base, "starts in Magnet mode again");
			showRoom("ROOM_Big_Head");
			check.expect(_magnetInput.getMode() == kModeMagnet, "ROOM_Big_Head", "keeps Magnet mode");
		}
		_requestedRoom.clear();
	}

	// 6. The corral: OK with no target under the cursor clicks.
	if (showdown) {
		const char *const corral = "ROOM_P30_Horseshoe_Corral";
		check.enter(corral);
		Targets targets;
		Common::Array<MagnetTarget> ids;
		listTargets(targets, ids);
		Common::Point empty(-1, -1);
		for (int y = 8; y < 480 && empty.x < 0; y += 16) {
			for (int x = 8; x < 640 && empty.x < 0; x += 16) {
				if (targetAt(ids, Common::Point(x, y)) < 0)
					empty = Common::Point(x, y);
			}
		}
		check.mouseTo(empty);
		check.verb("ok");
		const bool clicked = check.clickPending();
		check.tick();
		check.expect(empty.x >= 0 && clicked && check.noClick(), corral,
		             Common::String::format("ok with no target at %d,%d clicks", empty.x, empty.y));
		// Elsewhere OK with no target does nothing.
		check.enter(base);
		listTargets(targets, ids);
		empty = Common::Point(-1, -1);
		for (int y = 8; y < 480 && empty.x < 0; y += 16) {
			for (int x = 8; x < 640 && empty.x < 0; x += 16) {
				if (targetAt(ids, Common::Point(x, y)) < 0)
					empty = Common::Point(x, y);
			}
		}
		check.mouseTo(empty);
		check.verb("ok");
		check.expect(empty.x >= 0 && check.noClick(), base, Common::String::format("ok with no target at %d,%d does nothing", empty.x, empty.y));
	}

	// 7. No release left pending after a room change, a movie or a pause, and
	// no hold either.
	{
		check.enter(base);
		check.mouseTo(Common::Point(5, 5));
		magnetClick(_mousePos);
		const bool clicked = check.clickPending();
		showRoom(base);
		_requestedRoom.clear();
		check.expect(clicked && check.noClick(), base, "a room change makes the pending release");

		magnetClick(_mousePos);
		_magnetInput.actionStart(HotspotMagnet::kActOk, _system->getMillis());
		int movie = -1;
		for (int id = 1; id < 100 && movie < 0; id++) {
			if (SearchMan.hasFile(Common::Path(Common::String::format("BK.%03d", id))))
				movie = id;
		}
		if (movie < 0) {
			// The copies the self-test runs on have no BK files.
			resetMagnetInput("a movie");
			_magnetInput.actionEnd(HotspotMagnet::kActOk, _system->getMillis());
			debugC(3, kDebugScript, "magnet input %s: no movie file here, playMovie() not run", base.c_str());
		} else {
			// Seen, and skipped by a key already waiting.
			_seenMovies[movie] = true;
			Common::Event esc;
			esc.type = Common::EVENT_KEYDOWN;
			esc.kbd = Common::KeyState(Common::KEYCODE_ESCAPE, Common::ASCII_ESCAPE);
			_system->getEventManager()->pushEvent(esc);
			playMovie(movie);
			_seenMovies.erase(movie);
			_requestedRoom.clear();
			const HotspotMagnet::Result end = _magnetInput.actionEnd(HotspotMagnet::kActOk, _system->getMillis());
			check.expect(check.noClick() && end.kind == HotspotMagnet::Result::kNone, base,
			             Common::String::format("movie %d makes the pending release and ends OK's hold", movie));
		}

		magnetClick(_mousePos);
		_requestedRoom.clear();
		_magnetInput.actionStart(HotspotMagnet::kActUp, _system->getMillis());
		{
			PauseToken pause = pauseEngine();
			check.expect(check.noClick(), base, "a pause makes the pending release");
		}
		const HotspotMagnet::Result up = _magnetInput.actionStart(HotspotMagnet::kActUp, _system->getMillis() + 1000);
		check.expect(up.kind == HotspotMagnet::Result::kNavigate, base, "after a pause a held direction counts as up");
		_magnetInput.actionEnd(HotspotMagnet::kActUp, _system->getMillis() + 1000);
	}

	// 8. The show-all display's frame: hotspotDirty() each frame, and the
	// list again when it says so (6.5).
	{
		check.enter(base);
		uint32 slowest = 0;
		for (uint f = 0; f < 36; f++) {
			const uint32 at = _system->getMillis();
			if (hotspotDirty()) {
				Targets shown;
				getHotspotPositions(shown);
			}
			slowest = MAX(slowest, _system->getMillis() - at);
			check.tick();
		}
		debugC(3, kDebugScript, "magnet input %s: show-all display, the slowest of 36 frames %u ms", base.c_str(), slowest);
	}

	// Leave the game as a new game finds it, Hotspot Assist as it was.
	_magnetOn = wasOn;
	_magnetInput = HotspotMagnet::InputAdapter();
	_magnetWarp = Common::Point(-1, -1);
	_magnetReleaseTicks = -1;
	_mouseDown = false;
	newGameForCheck();
	_sound->stop();
	_checking = false;
	debugC(3, kDebugScript, "magnet input check: %u passes, %u failed", passes, failed);
}

} // End of namespace Terraglyph
