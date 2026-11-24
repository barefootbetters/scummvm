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
#include "terraglyph/rooms/phantomknight/dining.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkDining() {
	// Phantom's dining room (WP-063).
	const char *const kDining = "ROOM_P12_Dining_Room";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kDining;
	if (!found) {
		debugC(3, kDebugScript, "dining check: no dining room");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *c = createRoomClass(*this, kDining);
		debugC(3, kDebugScript, "dining check classes: Dining Room %s", dynamic_cast<DiningRoomRoom *>(c) ? "dining room" : "-");
		delete c;
	}
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto dining = [&]() { return dynamic_cast<DiningRoomRoom *>(getRoomClass(kDining)); };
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
		const char *kind = r.isClickable(s) ? "clickable" : r.isInventoryObject(s) ? "inventory" : !r.getDestination(s).empty() ? "exit" : "other";
		return Common::String::format("%s %s %s depth %d hit %d under %s hidden %d", kind, r.getObjectName(s).c_str(), r.getAnim(s).c_str(), r.getDepth(s),
		                              r.getHitType(s), p == 0 ? "root" : r.getLabel(p).c_str(), r.isHidden(s) ? 1 : 0);
	};
	// A fresh story; Maria's movie already played unless @p movieToCome.
	auto story = [&](bool movieToCome) {
		newGameForCheck();
		setGameString("Whodunit", "JESTER");
		dining()->setMoviePlayed(!movieToCome);
		_sound->stop();
	};
	// Run ticks, skipping each scene as it starts; the scenes in order.
	auto scenes = [&](uint maxTicks, bool &acted) {
		Common::String out, last;
		acted = false;
		for (uint t = 0; t < maxTicks; t++) {
			tick1();
			Character *maria = _script->getCharacter("MARIA");
			acted = acted || (maria && maria->getState() == Character::kStateAct);
			const Common::String s = _script->getScene();
			if (!s.empty() && s != last) {
				out += Common::String::format("%s%s", out.empty() ? "" : " ", s.c_str());
				last = s;
				_script->skip();
			} else if (s.empty()) {
				last.clear();
			}
			if (!next.empty())
				break;
		}
		return out.empty() ? Common::String("none") : out;
	};

	// The placements, before and after Maria's game is won.
	{
		Common::String out;
		for (int won = 0; won < 2; won++) {
			story(false);
			setGameFlag("MariaPuzzle", won != 0);
			showRoom(kDining);
			const Common::String burger = sprite(find("OBJ_INV_BURGER"));
			out += Common::String::format("%swon %d: burger %s", won ? "; " : "", won, burger.c_str());
		}
		static const char *const kObjects[] = { "OBJ_P12_DINING_ROOM_MUG", "OBJ_P12_DINING_ROOM_HOTSPOT1", "OBJ_P12_DINING_ROOM_HOTSPOT2",
		                                        "OBJ_P12_DINING_ROOM_HOTSPOT3", "OBJ_P12_DINING_ROOM_HOTSPOT4" };
		for (uint i = 0; i < ARRAYSIZE(kObjects); i++) {
			const Common::String one = sprite(find(kObjects[i]));
			out += Common::String::format("; %s", one.c_str());
		}
		const int mug = find("OBJ_P12_DINING_ROOM_MUG");
		out += Common::String::format(" to %s", mug >= 0 ? _currentRoom->getDestination(mug).c_str() : "-");
		debugC(3, kDebugScript, "dining check placements: %s", out.c_str());
	}

	// Entry: the first time Maria's movie into her game; after, she is met
	// and one snack is needed; won, her clue.
	{
		story(true);
		showRoom("ROOM_P11_Room_Of_Doors");
		showRoom(kDining);
		const int played = dining()->isMoviePlayed() ? 1 : 0;
		const int met = _inventory->hasMetSuspect("MARIA") ? 1 : 0;
		tick1();
		Common::String out = Common::String::format("first: to %s movie %d, MariaMoviePlayed %d, met %d", next.c_str(), movie, played, met);
		story(false);
		showRoom(kDining);
		const int met2 = _inventory->hasMetSuspect("MARIA") ? 1 : 0;
		const uint snacks = _script->getSnacksNeeded();
		const Common::String scene = _script->getScene();
		tick1();
		out += Common::String::format("; again: to '%s', met %d, snacks needed %u, scene '%s'", next.c_str(), met2, snacks, scene.c_str());
		story(false);
		setGameFlag("MariaPuzzle", true);
		showRoom(kDining);
		const Common::String clueScene = _script->getScene();
		const int held = _script->isBusy() ? 1 : 0;
		const int owner = isClueOwner("MARIA") ? 1 : 0;
		const Common::String clue = getGameString("CluesFound0");
		const bool own = clue == "MARIA_LICENSE" || clue == "MARIA_COUPON" || clue == "MARIA_KEYS" || clue == "MARIA_BOOTS" || clue == "MARIA_BOW";
		const int giving = dining()->isGiving() ? 1 : 0;
		out += Common::String::format("; won: scene '%s' held %d, owner %d, one of her own clues %d, giving %d", clueScene.c_str(), held, owner, own ? 1 : 0, giving);
		showRoom("ROOM_P11_Room_Of_Doors");
		showRoom(kDining);
		out += Common::String::format("; won again: scene '%s', giving %d", _script->getScene().c_str(), dining()->isGiving() ? 1 : 0);
		debugC(3, kDebugScript, "dining check entry: %s", out.c_str());
	}

	// Her clue given: GIVES, then the thanks and the suspects.
	{
		story(false);
		setGameFlag("MariaPuzzle", true);
		showRoom(kDining);
		bool acted = false;
		const Common::String s = scenes(4000, acted);
		debugC(3, kDebugScript, "dining check clue: scenes %s; Maria acted %d; then to %s", s.c_str(), acted ? 1 : 0, next.c_str());
	}

	// Maria clicked with the arrow: before her game is won, to it; after,
	// nothing.
	{
		Common::String out;
		for (int won = 0; won < 2; won++) {
			story(false);
			setGameFlag("MariaPuzzle", won != 0);
			if (won)
				giveClue("MARIA");
			showRoom(kDining);
			_script->skip();
			Character *maria = _script->getCharacter("MARIA");
			dining()->click(maria ? maria->getSprite() : -1);
			bool acted = false;
			const Common::String s = scenes(won ? 100 : 1000, acted);
			out += Common::String::format("%swon %d: to '%s' movie %d, scenes %s", won ? "; " : "", won, next.c_str(), movie, s.c_str());
		}
		debugC(3, kDebugScript, "dining check Maria: %s", out.c_str());
	}

	// Hotspot 2 scares the gang.
	{
		story(false);
		showRoom(kDining);
		_script->skip();
		_script->clickClickable(find("OBJ_P12_DINING_ROOM_HOTSPOT2"));
		tick1();
		static const char *const kGang[] = { "DAPHNE", "SHAGGY", "SCOOBY", "FRED", "VELMA" };
		Common::String states;
		for (uint g = 0; g < ARRAYSIZE(kGang); g++) {
			Character *ch = _script->getCharacter(kGang[g]);
			states += Common::String::format("%s%s %d", g ? " " : "", kGang[g], ch ? ch->getState() : -1);
		}
		debugC(3, kDebugScript, "dining check hotspot: clicked: %s", states.c_str());
	}

	// The idle chatter and Maria's idle line.
	{
		story(false);
		showRoom(kDining);
		_script->skip();
		DiningRoomRoom *c = dining();
		Character *velma = _script->getCharacter("VELMA");
		if (velma)
			velma->setState(*_currentRoom, *_sound, Character::kStateIdle);
		c->idle();
		const Common::String scene = _script->getScene();
		const int held = _script->isBusy() ? 1 : 0;
		const int acting = velma && velma->getState() == Character::kStateAct ? 1 : 0;
		Common::String out = Common::String::format("idle: scene '%s' held %d, Velma acting %d", scene.c_str(), held, acting);
		const Common::String base = _script->getBaseIdleLine("MARIA");
		const Common::String before = c->idleLine(*_script, "MARIA");
		out += Common::String::format("; Maria's line before her game is won the base one %d", before == base ? 1 : 0);
		setGameFlag("MariaPuzzle", true);
		uint seen = 0;
		for (uint k = 0; k < 200; k++) {
			const Common::String l = c->idleLine(*_script, "MARIA");
			seen |= l == "Dining_Room.1010I1_1_MARIA" ? 1 : l == "Dining_Room.1010I3_1_MARIA" ? 2 : l == "Dining_Room.1010I4_1_MARIA" ? 4 : 8;
		}
		out += Common::String::format("; won: 1010I1_ %d, 1010I3_ %d, 1010I4_ %d, other %d", seen & 1 ? 1 : 0, seen & 2 ? 1 : 0, seen & 4 ? 1 : 0, seen & 8 ? 1 : 0);
		const Common::String fred = c->idleLine(*_script, "FRED");
		const Common::String fredBase = _script->getBaseIdleLine("FRED");
		out += Common::String::format("; Fred's the base one %d", fred == fredBase ? 1 : 0);
		debugC(3, kDebugScript, "dining check idle: %s", out.c_str());
	}

	// The profile.
	{
		story(true);
		DiningRoomRoom *c = dining();
		c->reset();
		Common::INIFile ini;
		c->saveKeys(ini);
		Common::String a;
		ini.getKey("MariaMoviePlayed", kDining, a);
		Common::String out = Common::String::format("a new game: MariaMoviePlayed=%s", a.c_str());
		showRoom(kDining);
		tick1();
		Common::INIFile ini2;
		c->saveKeys(ini2);
		ini2.getKey("MariaMoviePlayed", kDining, a);
		c->reset();
		c->loadKeys(ini2);
		out += Common::String::format("; after a visit: MariaMoviePlayed=%s; loaded: played %d", a.c_str(), c->isMoviePlayed() ? 1 : 0);
		debugC(3, kDebugScript, "dining check profile: %s", out.c_str());
	}

	// -----------------------------------------------------------------------
	// The room played through the engine's event path (WP-121): mouse moves,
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
		// A visit from the room of doors, the room left before the new story.
		auto visit = [&](bool movieToCome, bool won) {
			showRoom("ROOM_P11_Room_Of_Doors");
			story(movieToCome);
			setGameFlag("MariaPuzzle", won);
			showRoom("ROOM_P11_Room_Of_Doors");
			_sound->stop();
			showRoom(kDining);
		};

		// The first visit: Maria's movie into her game.
		visit(true, false);
		{
			const bool changed = tick1();
			debugC(3, kDebugScript, "dining check play movie: first visit: %s %s movie %d", changed ? "to" : "no room change,", next.c_str(), movie);
		}

		// Again: Maria met, the snack, the hovers.
		visit(false, false);
		Character *maria = _script->getCharacter("MARIA");
		Common::String out = Common::String::format("again: met %d, snacks needed %u, opening '%s' held %d", _inventory->hasMetSuspect("MARIA") ? 1 : 0,
		                                            _script->getSnacksNeeded(), _script->getOpening().c_str(), _script->isBusy() ? 1 : 0);
		pastScene();
		out += Common::String::format("; hover on Maria %s, hotspot 1 %s, hotspot 2 %s, the mug %s, TO_P11 %s, TO_P13 %s, the burger %s",
		                              maria ? hoverOn(maria->getSprite()).c_str() : "-", hoverOn(find("OBJ_P12_DINING_ROOM_HOTSPOT1")).c_str(),
		                              hoverOn(find("OBJ_P12_DINING_ROOM_HOTSPOT2")).c_str(), hoverOn(find("OBJ_P12_DINING_ROOM_MUG")).c_str(),
		                              hoverOn(find("OBJ_P12_TO_P11")).c_str(), hoverOn(find("OBJ_P12_TO_P13")).c_str(), hoverOn(find("OBJ_INV_BURGER")).c_str());
		debugC(3, kDebugScript, "dining check play entry: %s", out.c_str());
		{
			static const char *const kPointed[] = { "OBJ_MARIA", "OBJ_P12_DINING_ROOM_HOTSPOT2", "OBJ_P12_DINING_ROOM_MUG", "OBJ_P12_TO_P11", "OBJ_P12_TO_P13" };
			Common::String points;
			for (uint i = 0; i < ARRAYSIZE(kPointed); i++) {
				const Common::Point p = pointOn(find(kPointed[i]));
				points += Common::String::format("%s%s %d,%d", i ? "; " : "", kPointed[i] + 4, p.x, p.y);
			}
			debugC(3, kDebugScript, "dining check play points: %s", points.c_str());
		}

		// Maria clicked with the arrow, her game not won: to her game.
		clickOn(maria ? maria->getSprite() : -1);
		debugC(3, kDebugScript, "dining check play maria: %s", leave().c_str());

		// Hotspot 2: the five scared.
		visit(false, false);
		pastScene();
		{
			clickOn(find("OBJ_P12_DINING_ROOM_HOTSPOT2"));
			static const char *const kGang[] = { "DAPHNE", "SHAGGY", "SCOOBY", "FRED", "VELMA" };
			int at = -1, scared = 0;
			for (int t = 1; t <= 10 && at < 0; t++) {
				tick1();
				int n = 0;
				for (uint g = 0; g < ARRAYSIZE(kGang); g++) {
					Character *ch = _script->getCharacter(kGang[g]);
					n += ch && ch->getState() == Character::kStateScared ? 1 : 0;
				}
				if (n) {
					at = t;
					scared = n;
				}
			}
			debugC(3, kDebugScript, "dining check play hotspot: scared at tick %d, %d of 5", at, scared);
		}

		// The mug: to the KST.
		visit(false, false);
		pastScene();
		clickOn(find("OBJ_P12_DINING_ROOM_MUG"));
		debugC(3, kDebugScript, "dining check play mug: %s", leave().c_str());

		// Her game won: 350A_, her clue, GIVES, the thanks.
		visit(false, true);
		{
			const int spot = find("OBJ_P12_DINING_ROOM_HOTSPOT1");
			const Common::Point spotAt = pointOn(spot);
			out = Common::String::format("won: scene '%s' held %d, owner %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0, isClueOwner("MARIA") ? 1 : 0);
			maria = _script->getCharacter("MARIA");
			Common::String gives = "never";
			Common::String went = "-", after = "none";
			for (int t = 1; t <= 900 && went == "-"; t++) {
				if (gives != "never" && after == "none" && !_script->getScene().empty())
					after = _script->getScene();
				if (_script->isScenePlaying())
					_script->skip();
				if (tick1()) {
					went = Common::String::format("%s movie %d", next.c_str(), movie);
					break;
				}
				if (gives == "never" && maria && maria->getState() == Character::kStateAct) {
					ev(Common::EVENT_MOUSEMOVE, spotAt);
					const Common::String cursor = drawn();
					const bool held = _script->isBusy(), roomBusy = dining()->isBusy();
					const bool before = _script->isClickablePlaying(spot);
					clickAt(spotAt);
					tick1();
					gives = Common::String::format("at tick %d (%s): held %d, room busy %d, cursor over hotspot 1 %s, hotspot 1 clicked: playing %d then %d", t,
					                               _currentRoom->getAnim(maria->getSprite()).c_str(), held ? 1 : 0, roomBusy ? 1 : 0, cursor.c_str(), before ? 1 : 0,
					                               _script->isClickablePlaying(spot) ? 1 : 0);
				}
			}
			out += Common::String::format("; GIVES %s; then scene %s, -> %s", gives.c_str(), after.c_str(), went.c_str());
			debugC(3, kDebugScript, "dining check play clue: %s", out.c_str());
		}

		// Her game won and her clue given: the burger.
		showRoom("ROOM_P11_Room_Of_Doors");
		story(false);
		setGameFlag("MariaPuzzle", true);
		giveClue("MARIA");
		showRoom("ROOM_P11_Room_Of_Doors");
		_sound->stop();
		showRoom(kDining);
		pastScene();
		{
			const int burger = find("OBJ_INV_BURGER");
			out = Common::String::format("the burger %s, hover %s", sprite(burger).c_str(), hoverOn(burger).c_str());
			clickOn(burger);
			Common::String to = "-";
			for (int t = 0; t < 5 && to == "-"; t++)
				if (tick1())
					to = Common::String::format("%s movie %d", next.c_str(), movie);
			bool had = false;
			for (uint i = 0; i < Inventory::kSlotCount; i++)
				had = had || _inventory->getSlot(i) == "OBJ_INV_BURGER";
			out += Common::String::format("; clicked: -> %s, in a slot %d", to.c_str(), had ? 1 : 0);
			debugC(3, kDebugScript, "dining check play burger: %s", out.c_str());
		}
	}

	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
