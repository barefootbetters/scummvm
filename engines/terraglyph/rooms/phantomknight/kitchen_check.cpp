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
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/rooms/phantomknight/kitchen.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkKitchen() {
	// Phantom's kitchen (WP-065).
	const char *const kKitchen = "ROOM_P13_Kitchen";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kKitchen;
	if (!found) {
		debugC(3, kDebugScript, "kitchen check: no kitchen");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *c = createRoomClass(*this, kKitchen);
		debugC(3, kDebugScript, "kitchen check classes: Kitchen %s", dynamic_cast<KitchenRoom *>(c) ? "kitchen" : "-");
		delete c;
	}
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto kitchen = [&]() { return dynamic_cast<KitchenRoom *>(getRoomClass(kKitchen)); };
	auto find = [&](const char *prefix) {
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s).hasPrefix(prefix))
				return (int)s;
		}
		return -1;
	};
	auto sprite = [&](int s) {
		if (s < 0)
			return Common::String("none");
		Room &r = *_currentRoom;
		const int p = r.getParent(s);
		const char *kind = r.isRequiresObject(s) ? "requires" : !r.getDestination(s).empty() ? "exit" : "other";
		return Common::String::format("%s %s %s depth %d hit %d under %s hidden %d", kind, r.getObjectName(s).c_str(), r.getAnim(s).c_str(), r.getDepth(s),
		                              r.getHitType(s), p == 0 ? "root" : r.getLabel(p).c_str(), r.isHidden(s) ? 1 : 0);
	};
	auto walker = [&]() {
		static const char *const kGang[] = { "FRED", "VELMA", "DAPHNE", "SHAGGY", "SCOOBY" };
		Common::String who;
		for (uint g = 0; g < ARRAYSIZE(kGang); g++) {
			Character *ch = _script->getCharacter(kGang[g]);
			if (ch && ch->getState() == Character::kStateEndWalk)
				who += Common::String::format("%s%s depth %d", who.empty() ? "" : " ", kGang[g], _currentRoom->getDepth(ch->getSprite()));
		}
		return who.empty() ? Common::String("nobody") : who;
	};
	auto use = [&](const char *item) {
		_inventory->addItem(item);
		_inventory->removeItem(item);
	};
	// A fresh story: Whodunit JESTER, so Ewan's clue is his own.
	auto story = [&]() {
		newGameForCheck();
		setGameString("Whodunit", "JESTER");
		_sound->stop();
	};
	auto ewanState = [&]() {
		Character *e = _script->getCharacter("EWAN");
		if (!e)
			return Common::String("none");
		return Common::String::format("state %d %s depth %d hit %d", e->getState(), _currentRoom->getAnim(e->getSprite()).c_str(), _currentRoom->getDepth(e->getSprite()),
		                              _currentRoom->getHitType(e->getSprite()));
	};

	// The placements: a new game; the quiz won with the screwdriver; and the
	// full bottle had.
	{
		Common::String out;
		for (int k = 0; k < 3; k++) {
			story();
			if (k >= 1) {
				setGameFlag("EwanPuzzle", true);
				_inventory->addItem("OBJ_INV_SCREWDRIVER");
				giveClue("EWAN");
			}
			if (k == 2)
				use("OBJ_INV_BOTTLE_FULL");
			showRoom(kKitchen);
			static const char *const kCase[] = { "a new game", "won with the screwdriver", "and the full bottle had" };
			const Common::String grease = sprite(find("OBJ_P13_KITCHEN_HOTSPOT1"));
			const Common::String way = sprite(find("OBJ_P13_TO_P17"));
			out += Common::String::format("%s%s: grease %s, to the storage room %s", k ? "; " : "", kCase[k], grease.c_str(), way.c_str());
		}
		debugC(3, kDebugScript, "kitchen check placements: %s", out.c_str());
	}

	// The walk-ins.
	{
		Common::String out;
		static const char *const kFrom[] = { "ROOM_P12_Dining_Room", "ROOM_P17_Kitchen_Storage", "ROOM_P04_Town" };
		for (uint i = 0; i < ARRAYSIZE(kFrom); i++) {
			story();
			showRoom(kFrom[i]);
			showRoom(kKitchen);
			out += Common::String::format("%sfrom %s: %s", i ? "; " : "", kFrom[i] + 5, walker().c_str());
		}
		debugC(3, kDebugScript, "kitchen check walk-ins: %s", out.c_str());
	}

	// Ewan on entry: before his quiz; won, his clue; then stirring,
	// sleeping with the screwdriver, stirring with the mirror used.
	{
		story();
		showRoom(kKitchen);
		Common::String out = Common::String::format("not won: %s", ewanState().c_str());
		story();
		setGameFlag("EwanPuzzle", true);
		showRoom(kKitchen);
		const Common::String scene = _script->getScene();
		const int held = _script->isBusy() ? 1 : 0;
		const Common::String clue = getGameString("CluesFound0");
		const bool own = clue == "EWAN_COUPON" || clue == "EWAN_BELLOWS" || clue == "EWAN_K" || clue == "EWAN_FILM" || clue == "EWAN_SPOON";
		out += Common::String::format("; won: scene '%s' held %d, his own clue %d, giving %d", scene.c_str(), held, own ? 1 : 0, kitchen()->isGiving() ? 1 : 0);
		for (int k = 0; k < 3; k++) {
			story();
			setGameFlag("EwanPuzzle", true);
			giveClue("EWAN");
			if (k >= 1)
				_inventory->addItem("OBJ_INV_SCREWDRIVER");
			if (k == 2)
				use("OBJ_INV_MIRROR");
			showRoom(kKitchen);
			static const char *const kCase[] = { "given", "the screwdriver", "the mirror used" };
			const int sleeping = kitchen()->isSleeping() ? 1 : 0;
			const int snore = _sound->isClipPlaying("Kitchen.Ewan_Sleeping") ? 1 : 0;
			out += Common::String::format("; %s: %s, sleeping %d, Ewan_Sleeping %d", kCase[k], ewanState().c_str(), sleeping, snore);
		}
		debugC(3, kDebugScript, "kitchen check Ewan: %s", out.c_str());
	}

	// His clue given: GIVES, then the thanks and the suspects.
	{
		story();
		setGameFlag("EwanPuzzle", true);
		showRoom(kKitchen);
		Common::String out, last;
		bool acted = false;
		for (uint t = 0; t < 4000 && next.empty(); t++) {
			tick1();
			Character *e = _script->getCharacter("EWAN");
			acted = acted || (e && e->getState() == Character::kStateAct);
			const Common::String s = _script->getScene();
			if (!s.empty() && s != last) {
				out += Common::String::format("%s%s", out.empty() ? "" : " ", s.c_str());
				last = s;
				_script->skip();
			} else if (s.empty()) {
				last.clear();
			}
		}
		debugC(3, kDebugScript, "kitchen check clue: scenes %s; Ewan acted %d; then to %s", out.empty() ? "none" : out.c_str(), acted ? 1 : 0, next.c_str());
	}

	// A click on Ewan: before his quiz, Big Head then the quiz; won, his
	// lines; asleep, his scenes.
	{
		story();
		showRoom(kKitchen);
		Character *e = _script->getCharacter("EWAN");
		kitchen()->click(e->getSprite());
		tick1();
		Common::String out = Common::String::format("first: to %s, '%s' on %s back to %s, met %d, EwanIntro %d", next.c_str(), getBigHeadScene().c_str(),
		                                            getBigHeadBackground().c_str(), getBigHeadNext().c_str(), _inventory->hasMetSuspect("EWAN") ? 1 : 0,
		                                            kitchen()->isIntroDone() ? 1 : 0);
		showRoom(kKitchen);
		kitchen()->click(_script->getCharacter("EWAN")->getSprite());
		tick1();
		out += Common::String::format("; again: to %s movie %d", next.c_str(), movie);

		story();
		setGameFlag("EwanPuzzle", true);
		giveClue("EWAN");
		showRoom(kKitchen);
		Common::String lines;
		for (int k = 0; k < 4; k++) {
			kitchen()->click(_script->getCharacter("EWAN")->getSprite());
			tick1();
			const Common::String l = kitchen()->getLine();
			const int locked = _script->isSpeechLocked() ? 1 : 0;
			lines += Common::String::format("%s%s (locked %d)", k ? " " : "", l.c_str(), locked);
			_sound->stop();
			tick1();
		}
		out += Common::String::format("; won, awake: %s; the lock free after %d", lines.c_str(), _script->isSpeechLocked() ? 0 : 1);

		story();
		setGameFlag("EwanPuzzle", true);
		giveClue("EWAN");
		_inventory->addItem("OBJ_INV_SCREWDRIVER");
		showRoom(kKitchen);
		Common::String scenes;
		for (int k = 0; k < 4; k++) {
			kitchen()->click(_script->getCharacter("EWAN")->getSprite());
			tick1();
			scenes += Common::String::format("%s'%s' held %d", k ? " " : "", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
			_script->skip();
			tick1();
		}
		out += Common::String::format("; asleep: %s", scenes.c_str());
		debugC(3, kDebugScript, "kitchen check click: %s", out.c_str());
	}

	// The grease: the arrow; the empty bottle, which Fred fills.
	{
		story();
		setGameFlag("EwanPuzzle", true);
		giveClue("EWAN");
		_inventory->addItem("OBJ_INV_SCREWDRIVER");
		_inventory->addItem("OBJ_INV_BOTTLE_EMPTY");
		showRoom(kKitchen);
		KitchenRoom *c = kitchen();
		_script->sendEvent("OBJ_P13_KITCHEN_HOTSPOT1", false);
		Common::String out = Common::String::format("the arrow: scene '%s' held %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
		_script->skip();
		tick1();
		_inventory->setCursor("ANIM_CURSORSPORTS_BOTTLE_EMPTY");
		_script->sendEvent("OBJ_P13_KITCHEN_HOTSPOT1", true);
		out += Common::String::format("; the bottle: greasing %d, busy %d", c->isGreasing() ? 1 : 0, c->isBusy() ? 1 : 0);
		Character *fred = _script->getCharacter("FRED");
		int fetch = -1, done = -1;
		Common::String at;
		for (int t = 1; t <= 400 && done < 0; t++) {
			tick1();
			if (fetch < 0 && fred->getState() == Character::kStateSpecial) {
				fetch = t;
				const int g = find("OBJ_P13_KITCHEN_HOTSPOT1");
				int slot = 0;
				for (uint i = 0; i < Inventory::kSlotCount; i++)
					slot = slot || _inventory->getSlot(i) == "OBJ_INV_BOTTLE_EMPTY";
				at = Common::String::format("%s, Get_Grease %d, the grease hidden %d, the empty bottle in a slot %d, the arrow %d",
				                            _currentRoom->getAnim(fred->getSprite()).c_str(), _sound->isClipPlaying("Kitchen.Get_Grease") ? 1 : 0,
				                            g >= 0 && _currentRoom->isHidden(g) ? 1 : 0, slot, _inventory->isDefaultCursor() ? 1 : 0);
			}
			if (fetch > 0 && !c->isGreasing())
				done = t;
		}
		out += Common::String::format("; Fred fetches at tick %d (%s); at tick %d the full bottle %d, scene '%s' held %d, busy %d", fetch, at.c_str(), done,
		                              _inventory->hasItem("OBJ_INV_BOTTLE_FULL") ? 1 : 0, _script->getScene().c_str(), _script->isBusy() ? 1 : 0, c->isBusy() ? 1 : 0);

		// Left with the bottle at the grease: the full bottle all the same.
		story();
		setGameFlag("EwanPuzzle", true);
		giveClue("EWAN");
		_inventory->addItem("OBJ_INV_SCREWDRIVER");
		_inventory->addItem("OBJ_INV_BOTTLE_EMPTY");
		showRoom(kKitchen);
		_script->sendEvent("OBJ_P13_KITCHEN_HOTSPOT1", true);
		showRoom("ROOM_P12_Dining_Room");
		out += Common::String::format("; left at once: the full bottle %d", _inventory->hasItem("OBJ_INV_BOTTLE_FULL") ? 1 : 0);
		debugC(3, kDebugScript, "kitchen check grease: %s", out.c_str());
	}

	// Hotspot 3, the way to the storage room's movie, the profile.
	{
		story();
		showRoom(kKitchen);
		_script->skip();
		_script->clickClickable(find("OBJ_P13_KITCHEN_HOTSPOT3"));
		tick1();
		Character *d = _script->getCharacter("DAPHNE");
		Common::String out = Common::String::format("hotspot 3: Daphne %d", d ? d->getState() : -1);
		KitchenRoom *c = kitchen();
		int m1 = 8, m2 = 8, m3 = 8;
		c->exitMovie("ROOM_P17_Kitchen_Storage", m1);
		c->exitMovie("ROOM_P12_Dining_Room", m3);
		_inventory->addItem("OBJ_INV_SCREWDRIVER");
		c->exitMovie("ROOM_P17_Kitchen_Storage", m2);
		out += Common::String::format("; to the storage room movie %d, with the screwdriver %d; to the dining room %d", m1, m2, m3);
		story();
		c = kitchen();
		c->reset();
		Common::INIFile ini;
		c->saveKeys(ini);
		Common::String a;
		ini.getKey("EwanIntro", kKitchen, a);
		out += Common::String::format("; a new game: EwanIntro=%s", a.c_str());
		c->setIntroDone(true);
		Common::INIFile ini2;
		c->saveKeys(ini2);
		c->reset();
		c->loadKeys(ini2);
		out += Common::String::format("; read back %d", c->isIntroDone() ? 1 : 0);
		debugC(3, kDebugScript, "kitchen check other: %s", out.c_str());
	}

	// -----------------------------------------------------------------------
	// The room played through the engine's event path (WP-124): mouse moves,
	// the button down and up, as the run loop takes them.
	{
		auto ev = [&](Common::EventType type, const Common::Point &p) {
			Common::Event e;
			e.type = type;
			e.mouse = p;
			handleEvent(e);
		};
		// A point on @p target: the 3-pixel grid first, then every pixel.
		auto pointOn = [&](int target) {
			for (int stepBy = 3; stepBy >= 1; stepBy -= 2)
				for (int y = 0; y < 480; y += stepBy)
					for (int x = 0; x < 640; x += stepBy)
						if (target >= 0 && _currentRoom->hitTest(x, y) == target)
							return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto drawn = [&]() { return _currentRoom->getCursorAnim().empty() ? Common::String("-") : _currentRoom->getCursorAnim(); };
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
		auto clickOn = [&](int target) {
			const Common::Point p = pointOn(target);
			if (p.x < 0)
				return false;
			clickAt(p);
			return true;
		};
		auto ewanSprite = [&]() {
			Character *e = _script->getCharacter("EWAN");
			return e ? e->getSprite() : -1;
		};
		auto pastScene = [&]() {
			for (int t = 0; t < 600 && _script->isBusy(); t++) {
				tick1();
				if (_script->isScenePlaying())
					_script->skip();
			}
		};
		// Ticks until the room changes; the first scene seen, skipped as it starts.
		auto leave = [&]() {
			Common::String first = "none";
			for (int t = 0; t < 600; t++) {
				if (first == "none" && !_script->getScene().empty())
					first = _script->getScene();
				if (tick1())
					return Common::String::format("%s, then %s movie %d", first.c_str(), next.c_str(), movie);
				if (first == "none" && !_script->getScene().empty())
					first = _script->getScene();
				if (_script->isScenePlaying())
					_script->skip();
			}
			return Common::String::format("%s, no room change", first.c_str());
		};
		// A visit from the dining room, the room left before the new story.
		// @p won EwanPuzzle, @p given his clue, then the items had.
		auto visit = [&](bool won, bool given, bool screwdriver, bool bottle) {
			showRoom("ROOM_P12_Dining_Room");
			story();
			setGameFlag("EwanPuzzle", won);
			if (given)
				giveClue("EWAN");
			if (screwdriver)
				_inventory->addItem("OBJ_INV_SCREWDRIVER");
			if (bottle)
				_inventory->addItem("OBJ_INV_BOTTLE_EMPTY");
			showRoom("ROOM_P12_Dining_Room");
			_sound->stop();
			showRoom(kKitchen);
		};

		// A new game: the walk-in, the hovers.
		visit(false, false, false, false);
		{
			const Common::String walk = walker();
			const Common::String opening = _script->getOpening();
			const int held = _script->isBusy() ? 1 : 0;
			pastScene();
			Common::String out = Common::String::format("new game: %s, opening '%s' held %d; hover on Ewan %s, hotspot 3 %s, TO_P12 %s, the grease %s, TO_P17 %s",
			                                            walk.c_str(), opening.c_str(), held, hoverOn(ewanSprite()).c_str(), hoverOn(find("OBJ_P13_KITCHEN_HOTSPOT3")).c_str(),
			                                            hoverOn(find("OBJ_P13_TO_P12")).c_str(), hoverOn(find("OBJ_P13_KITCHEN_HOTSPOT1")).c_str(),
			                                            hoverOn(find("OBJ_P13_TO_P17")).c_str());
			debugC(3, kDebugScript, "kitchen check play entry: %s", out.c_str());
			static const char *const kPointed[] = { "OBJ_EWAN", "OBJ_P13_KITCHEN_HOTSPOT3", "OBJ_P13_TO_P12" };
			Common::String points;
			for (uint i = 0; i < ARRAYSIZE(kPointed); i++) {
				const Common::Point p = pointOn(i == 0 ? ewanSprite() : find(kPointed[i]));
				points += Common::String::format("%s%s %d,%d", i ? "; " : "", kPointed[i] + 4, p.x, p.y);
			}
			debugC(3, kDebugScript, "kitchen check play points: %s", points.c_str());
		}

		// Ewan clicked, his quiz not won: Big Head the first time, then the quiz.
		{
			clickOn(ewanSprite());
			const Common::String first = leave();
			Common::String out = Common::String::format("first: %s; Big Head '%s' on %s back to %s, met %d, EwanIntro %d", first.c_str(), getBigHeadScene().c_str(),
			                                            getBigHeadBackground().c_str(), getBigHeadNext().c_str(), _inventory->hasMetSuspect("EWAN") ? 1 : 0,
			                                            kitchen()->isIntroDone() ? 1 : 0);
			showRoom("ROOM_P12_Dining_Room");
			_sound->stop();
			showRoom(kKitchen);
			pastScene();
			clickOn(ewanSprite());
			out += Common::String::format("; again: %s", leave().c_str());
			debugC(3, kDebugScript, "kitchen check play quiz: %s", out.c_str());
		}

		// His quiz won, his clue not given: 190B_, GIVES, the thanks.
		visit(true, false, false, false);
		{
			ev(Common::EVENT_MOUSEMOVE, Common::Point(320, 240));
			Common::String out = Common::String::format("won: scene '%s' held %d, owner %d, cursor %s", _script->getScene().c_str(), _script->isBusy() ? 1 : 0,
			                                            isClueOwner("EWAN") ? 1 : 0, drawn().c_str());
			Character *ewan = _script->getCharacter("EWAN");
			Common::String gives = "never", went = "-", after = "none";
			for (int t = 1; t <= 900 && went == "-"; t++) {
				if (gives != "never" && after == "none" && !_script->getScene().empty())
					after = _script->getScene();
				if (_script->isScenePlaying())
					_script->skip();
				if (tick1()) {
					went = Common::String::format("%s movie %d", next.c_str(), movie);
					break;
				}
				if (gives == "never" && ewan && ewan->getState() == Character::kStateAct) {
					const Common::Point at = pointOn(ewan->getSprite());
					ev(Common::EVENT_MOUSEMOVE, at);
					const Common::String cursor = drawn();
					const bool held = _script->isBusy(), roomBusy = kitchen()->isBusy();
					clickAt(at);
					const bool changed = tick1();
					gives = Common::String::format("at tick %d (%s): held %d, room busy %d, cursor on Ewan %s; clicked: room change %d, line '%s', scene '%s'", t,
					                               _currentRoom->getAnim(ewan->getSprite()).c_str(), held ? 1 : 0, roomBusy ? 1 : 0, cursor.c_str(), changed ? 1 : 0,
					                               kitchen()->getLine().c_str(), _script->getScene().c_str());
				}
			}
			out += Common::String::format("; GIVES %s; then scene %s, -> %s", gives.c_str(), after.c_str(), went.c_str());
			debugC(3, kDebugScript, "kitchen check play clue: %s", out.c_str());
		}

		// Won and given, awake: his lines with the speech lock.
		visit(true, true, false, false);
		pastScene();
		{
			Common::String out = Common::String::format("awake: %s", ewanState().c_str());
			clickOn(ewanSprite());
			tick1();
			out += Common::String::format("; clicked: '%s' playing %d, locked %d", kitchen()->getLine().c_str(), _sound->isClipPlaying(kitchen()->getLine()) ? 1 : 0,
			                              _script->isSpeechLocked() ? 1 : 0);
			clickOn(ewanSprite());
			tick1();
			out += Common::String::format("; again while it plays: '%s'", kitchen()->getLine().c_str());
			_sound->stop();
			tick1();
			out += Common::String::format("; over: line '%s', locked %d", kitchen()->getLine().c_str(), _script->isSpeechLocked() ? 1 : 0);
			clickOn(ewanSprite());
			tick1();
			out += Common::String::format("; clicked: '%s'", kitchen()->getLine().c_str());
			_sound->stop();
			tick1();
			debugC(3, kDebugScript, "kitchen check play lines: %s", out.c_str());
		}

		// With the screwdriver, asleep: his scenes, blocking.
		visit(true, true, true, false);
		pastScene();
		{
			Common::String out = Common::String::format("asleep: %s", ewanState().c_str());
			clickOn(ewanSprite());
			tick1();
			ev(Common::EVENT_MOUSEMOVE, Common::Point(320, 240));
			out += Common::String::format("; clicked: '%s' held %d, cursor %s", _script->getScene().c_str(), _script->isBusy() ? 1 : 0, drawn().c_str());
			clickOn(ewanSprite());
			tick1();
			out += Common::String::format("; clicked during it: '%s'", _script->getScene().c_str());
			pastScene();
			clickOn(ewanSprite());
			tick1();
			out += Common::String::format("; after: '%s'", _script->getScene().c_str());
			pastScene();
			debugC(3, kDebugScript, "kitchen check play asleep: %s", out.c_str());
		}

		// The grease: the arrow, then the empty bottle, which Fred fills.
		visit(true, true, true, true);
		for (int t = 0; t < 200 && _inventory->getState() != Inventory::kStateParked; t++)
			tick1();
		pastScene();
		{
			KitchenRoom *c = kitchen();
			const int g = find("OBJ_P13_KITCHEN_HOTSPOT1");
			const Common::Point gAt = pointOn(g);
			Common::String out = Common::String::format("the grease %s at %d,%d, hover %s", sprite(g).c_str(), gAt.x, gAt.y, hoverOn(g).c_str());
			clickOn(g);
			tick1();
			out += Common::String::format("; the arrow: scene '%s' held %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
			pastScene();
			_inventory->setCursor("ANIM_CURSORSPORTS_BOTTLE_EMPTY");
			out += Common::String::format("; the bottle: hover %s", hoverOn(g).c_str());
			clickOn(g);
			out += Common::String::format(", clicked: greasing %d", c->isGreasing() ? 1 : 0);
			Character *fred = _script->getCharacter("FRED");
			auto bottleInSlot = [&]() {
				bool in = false;
				for (uint i = 0; i < Inventory::kSlotCount; i++)
					in = in || _inventory->getSlot(i) == "OBJ_INV_BOTTLE_EMPTY";
				return in ? 1 : 0;
			};
			int fetch = -1, done = -1;
			Common::String at;
			for (int t = 1; t <= 400 && done < 0; t++) {
				tick1();
				if (fetch < 0 && fred && fred->getState() == Character::kStateSpecial) {
					fetch = t;
					ev(Common::EVENT_MOUSEMOVE, Common::Point(320 + t % 2, 240));
					out += Common::String::format(", that tick: greasing %d, busy %d", c->isGreasing() ? 1 : 0, c->isBusy() ? 1 : 0);
					at = Common::String::format("%s, Get_Grease %d, the grease hidden %d, the empty bottle in a slot %d, the default cursor %d, drawn %s",
					                            _currentRoom->getAnim(fred->getSprite()).c_str(), _sound->isClipPlaying("Kitchen.Get_Grease") ? 1 : 0,
					                            g >= 0 && _currentRoom->isHidden(g) ? 1 : 0, bottleInSlot(),
					                            _inventory->isDefaultCursor() ? 1 : 0, drawn().c_str());
				}
				if (fetch > 0 && !c->isGreasing())
					done = t;
			}
			out += Common::String::format("; Fred fetches at tick %d (%s); at tick %d the full bottle %d, scene '%s' held %d", fetch, at.c_str(), done,
			                              _inventory->hasItem("OBJ_INV_BOTTLE_FULL") ? 1 : 0, _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
			pastScene();
			ev(Common::EVENT_MOUSEMOVE, Common::Point(320, 240));
			out += Common::String::format("; after: cursor %s", drawn().c_str());
			debugC(3, kDebugScript, "kitchen check play grease: %s", out.c_str());
		}

		// Hotspot 3: Daphne scared.
		visit(false, false, false, false);
		pastScene();
		{
			clickOn(find("OBJ_P13_KITCHEN_HOTSPOT3"));
			Character *d = _script->getCharacter("DAPHNE");
			int at = -1;
			for (int t = 1; t <= 10 && at < 0; t++) {
				tick1();
				if (d && d->getState() == Character::kStateScared)
					at = t;
			}
			debugC(3, kDebugScript, "kitchen check play hotspot: Daphne scared at tick %d", at);
		}

		// The way to the storage room, won: without and with the screwdriver.
		{
			visit(true, true, false, false);
			pastScene();
			clickOn(find("OBJ_P13_TO_P17"));
			Common::String out = Common::String::format("without the screwdriver: %s", leave().c_str());
			visit(true, true, true, false);
			pastScene();
			clickOn(find("OBJ_P13_TO_P17"));
			out += Common::String::format("; with it: %s", leave().c_str());
			debugC(3, kDebugScript, "kitchen check play storage: %s", out.c_str());
		}
	}

	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
