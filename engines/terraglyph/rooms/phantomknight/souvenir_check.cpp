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

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/rooms/phantomknight/souvenir.h"

namespace Terraglyph {

void TerraglyphEngine::checkSouvenirShop() {
	// Phantom's souvenir shop (WP-058): the class, the placements, the
	// openings by Screaming and IntroDone, the bottle with the arrow and with
	// the tokens, Fred fetching it, leaving while bought, the hotspot's
	// lines, and the profile.
	const char *const kShop = "ROOM_P03_Souvenir_Shop";
	const char *const kTown = "ROOM_P04_Town";
	const char *const kBottle = "OBJ_INV_BOTTLE_EMPTY";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kShop;
	if (!found) {
		debugC(3, kDebugScript, "souvenir check: no souvenir shop");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *c = createRoomClass(*this, kShop);
		debugC(3, kDebugScript, "souvenir check classes: Souvenir Shop %s", dynamic_cast<SouvenirShopRoom *>(c) ? "souvenir shop" : "-");
		delete c;
	}
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto shop = [&]() { return dynamic_cast<SouvenirShopRoom *>(getRoomClass(kShop)); };
	auto sprite = [&](int s) {
		if (s < 0)
			return Common::String("none");
		Room &r = *_currentRoom;
		const int p = r.getParent(s);
		return Common::String::format("%s %s mode %d step %u depth %d hit %d under %s%s%s", r.getObjectName(s).c_str(), r.getAnim(s).c_str(), r.getMode(s),
		                              r.getStep(s), r.getDepth(s), r.getHitType(s), p == 0 ? "root" : r.getLabel(p).c_str(),
		                              r.isRequiresObject(s) ? " requires" : "", r.isClickable(s) ? " clickable" : "");
	};
	auto find = [&](const char *object) {
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == object)
				return (int)s;
		}
		return -1;
	};
	// A visit: a new game, IntroDone and Screaming as given, from @p from.
	auto visit = [&](bool introDone, bool screaming, const char *from) {
		newGameForCheck();
		setGameFlag("Screaming", screaming);
		shop()->setIntroDone(introDone);
		if (from)
			showRoom(from);
		showRoom(kShop);
	};
	auto entry = [&]() {
		SouvenirShopRoom *c = shop();
		Character *fred = _script->getCharacter("FRED");
		return Common::String::format("opening '%s' played %d, held %d, IntroDone %d, scream %s; FRED state %d depth %d", _script->getOpening().c_str(),
		                              _script->isOpeningDone() ? 1 : 0, _script->isBusy() ? 1 : 0, c->isIntroDone() ? 1 : 0,
		                              c->getScream().empty() ? "none" : "one", fred ? fred->getState() : -1,
		                              fred && fred->getSprite() >= 0 ? _currentRoom->getDepth(fred->getSprite()) : 0);
	};

	// The placements and the openings.
	{
		visit(false, false, kTown);
		Common::String out = Common::String::format("bottle %s; hotspot %s; first visit from the town: %s", sprite(find(kBottle)).c_str(),
		                                            sprite(find("OBJ_P03_SOUVENIR_STORE_HOTSPOT1")).c_str(), entry().c_str());
		_script->skip();
		showRoom(kTown);
		showRoom(kShop);
		out += Common::String::format("; again: %s", entry().c_str());
		visit(false, true, nullptr);
		out += Common::String::format("; screaming: %s", entry().c_str());
		uint seen = 0;
		for (uint k = 0; k < 100; k++) {
			visit(true, true, nullptr);
			const Common::String &s = shop()->getScream();
			if (s.hasPrefix("Souvenir_Shop.Jane_Screaming") && s.size() == 29)
				seen |= 1 << (s[28] - '0');
		}
		Common::String sc;
		for (int v = 0; v < 10; v++) {
			if (seen & (1 << v))
				sc += Common::String::format(" %d", v);
		}
		out += Common::String::format("; screams seen over 100 visits%s", sc.c_str());
		debugC(3, kDebugScript, "souvenir check entry: %s", out.c_str());
	}

	// The bottle with the arrow, then with the tokens; Fred fetches it.
	{
		visit(true, false, nullptr);
		SouvenirShopRoom *c = shop();
		_script->sendEvent(kBottle, false);
		Common::String out = Common::String::format("the arrow: scene '%s' held %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
		_script->skip();
		_inventory->addItem("OBJ_INV_TOKENS");
		_inventory->setCursor("ANIM_CURSORTOKENS");
		_script->sendEvent(kBottle, true);
		bool tokens = false;
		for (uint i = 0; i < Inventory::kSlotCount; i++)
			tokens = tokens || _inventory->getSlot(i) == "OBJ_INV_TOKENS";
		out += Common::String::format("; the tokens: bought %d, busy %d, tokens in the toolbar %d, cursor %s", c->isBought() ? 1 : 0, c->isBusy() ? 1 : 0,
		                              tokens ? 1 : 0, _inventory->getCursor().c_str());
		Character *fred = _script->getCharacter("FRED");
		const int bottle = c->getBottle();
		int fetchAt = -1, toolbarAt = -1;
		Common::String atFetch;
		for (uint t = 1; t <= 400 && toolbarAt < 0; t++) {
			tick1();
			if (fetchAt < 0 && c->isFetching()) {
				fetchAt = t;
				atFetch = Common::String::format("FRED state %d %s, %s playing %d; bottle %s", fred->getState(), _currentRoom->getAnim(fred->getSprite()).c_str(),
				                                 "Souvenir_Shop.Fred_Takes_Bottle", _sound->isClipPlaying("Souvenir_Shop.Fred_Takes_Bottle") ? 1 : 0,
				                                 sprite(bottle).c_str());
			}
			if (_inventory->hasItem(kBottle))
				toolbarAt = t;
		}
		out += Common::String::format("; fetched at tick %d: %s; in the toolbar at tick %d, bought %d, scene '%s' held %d", fetchAt, atFetch.c_str(), toolbarAt,
		                              c->isBought() ? 1 : 0, _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
		debugC(3, kDebugScript, "souvenir check bottle: %s", out.c_str());

		// Taken: the next visit's bottle.
		_script->skip();
		showRoom(kTown);
		showRoom(kShop);
		debugC(3, kDebugScript, "souvenir check taken: bottle %s", sprite(find(kBottle)).c_str());
	}

	// Left while bought: the bottle still goes in the toolbar.
	{
		visit(true, false, nullptr);
		_inventory->addItem("OBJ_INV_TOKENS");
		_script->sendEvent(kBottle, true);
		const bool before = _inventory->hasItem(kBottle);
		showRoom(kTown);
		debugC(3, kDebugScript, "souvenir check left: before %d, after %d", before ? 1 : 0, _inventory->hasItem(kBottle) ? 1 : 0);
	}

	// The hotspot, clicked three times, each played out.
	{
		visit(true, false, nullptr);
		const int h = shop()->getHotspot();
		Common::String out;
		for (uint k = 0; k < 3; k++) {
			_script->clickClickable(h);
			tick1();
			out += Common::String::format("%splays %s, next %s: scene '%s'", k ? "; " : "", _currentRoom->getAnim(h).c_str(), _script->getClickableState(h).c_str(),
			                              _script->getScene().c_str());
			_script->skip();
			for (uint t = 0; t < 400 && _script->isClickablePlaying(h); t++)
				tick1();
		}
		debugC(3, kDebugScript, "souvenir check hotspot: %s", out.c_str());
	}

	// The profile.
	{
		Common::INIFile ini;
		SouvenirShopRoom *c = shop();
		c->setIntroDone(true);
		c->saveKeys(ini);
		Common::String v;
		ini.getKey("IntroDone", kShop, v);
		c->reset();
		const bool reset = c->isIntroDone();
		c->loadKeys(ini);
		debugC(3, kDebugScript, "souvenir check profile: IntroDone=%s; reset %d; loaded %d", v.c_str(), reset ? 1 : 0, c->isIntroDone() ? 1 : 0);
	}

	// -----------------------------------------------------------------------
	// The room played through the engine's mouse and tick (WP-115).
	{
		const char *const kHotspot1 = "OBJ_P03_SOUVENIR_STORE_HOTSPOT1";
		const char *const kHotspot3 = "OBJ_P03_SOUVENIR_STORE_HOTSPOT3";
		const char *const kExit = "OBJ_P03_TO_P04";
		const char *const kTokens = "OBJ_INV_TOKENS";
		auto shown = [&](const char *name) {
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == name && !_currentRoom->isHidden(s))
					return (int)s;
			return -1;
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
		auto clickSprite = [&](int target) {
			const Common::Point at = pointOn(target);
			if (at.x < 0)
				return false;
			handleMouse(false, at);
			handleMouse(true, at);
			return true;
		};
		auto clickOn = [&](const char *name) { return clickSprite(shown(name)); };
		// The cursor drawn with the mouse on @p name.
		auto hoverOn = [&](const char *name) {
			const Common::Point at = pointOn(shown(name));
			if (at.x < 0)
				return Common::String("none");
			handleMouse(false, at);
			return _currentRoom->getCursorAnim().empty() ? Common::String("-") : _currentRoom->getCursorAnim();
		};
		auto game = [&]() {
			newGameForCheck();
			shop()->reset();
			_sound->stop();
			_mouseDown = false;
		};
		auto fromTown = [&]() {
			showRoom(kTown);
			_sound->stop();
			showRoom(kShop);
		};
		auto scene = [&]() { return _script->getScene().empty() ? Common::String("none") : _script->getScene(); };
		auto pastScene = [&]() {
			for (int t = 0; t < 400 && _script->isBusy(); t++) {
				tick1();
				if (_script->isScenePlaying())
					_script->skip();
			}
		};
		auto lineAfterClick = [&]() {
			for (int t = 0; t < 3 && _script->getScene().empty(); t++)
				tick1();
			const Common::String s = _script->getScene();
			return s.empty() ? Common::String("none") : s;
		};
		auto kindOf = [&](const char *name) {
			const int s = find(name);
			if (s < 0)
				return Common::String("none");
			return Common::String::format("%s depth %d hit %d", _currentRoom->isRequiresObject(s) ? "requires" : _currentRoom->isClickable(s) ? "clickable" : !_currentRoom->getDestination(s).empty() ? "exit" : "other",
			                              _currentRoom->getDepth(s), _currentRoom->getHitType(s));
		};
		auto inSlot = [&](const char *item) {
			for (uint i = 0; i < Inventory::kSlotCount; i++)
				if (_inventory->getSlot(i) == item)
					return (int)i;
			return -1;
		};
		auto fredState = [&]() {
			Character *f = _script->getCharacter("FRED");
			return f ? f->getState() : -1;
		};

		// Entry from the town, a new game; again; with Jane screaming.
		game();
		fromTown();
		auto opening = [&]() { return _script->getOpening().empty() ? Common::String("none") : _script->getOpening(); };
		Common::String res = Common::String::format("from the town: Fred state %d, opening %s held %d, hover on the bottle %s; bottle %s, hotspot 1 %s, hotspot 3 %s, exit %s",
		                                            fredState(), opening().c_str(), _script->isBusy() ? 1 : 0, hoverOn(kBottle).c_str(), kindOf(kBottle).c_str(),
		                                            kindOf(kHotspot1).c_str(), kindOf(kHotspot3).c_str(), kindOf(kExit).c_str());
		pastScene();
		res += Common::String::format("; after it, hover on the bottle %s, hotspot 1 %s, hotspot 3 %s, exit %s", hoverOn(kBottle).c_str(), hoverOn(kHotspot1).c_str(),
		                              hoverOn(kHotspot3).c_str(), hoverOn(kExit).c_str());
		fromTown();
		res += Common::String::format("; again: opening %s held %d", opening().c_str(), _script->isBusy() ? 1 : 0);
		game();
		setGameFlag("Screaming", true);
		fromTown();
		res += Common::String::format("; screaming: Fred state %d, opening %s held %d, scream %s, IntroDone %d", fredState(), opening().c_str(), _script->isBusy() ? 1 : 0,
		                              shop()->getScream().empty() ? "none" : "one", shop()->isIntroDone() ? 1 : 0);
		setGameFlag("Screaming", false);
		debugC(3, kDebugScript, "souvenir check play entry: %s", res.c_str());

		// The bottle with the arrow, then the tokens from the toolbar.
		{
			game();
			shop()->setIntroDone(true);
			_inventory->addItem(kTokens, "ANIM_TOOLBARTOKENS", "ANIM_CURSORTOKENS");
			fromTown();
			SouvenirShopRoom *c = shop();
			clickOn(kBottle);
			const Common::String arrowLine = lineAfterClick();
			res = Common::String::format("the arrow: %s held %d", arrowLine.c_str(), _script->isBusy() ? 1 : 0);
			pastScene();
			// The van, then the tokens' slot.
			const Common::Point van = pointOn(_inventory->getVanSprite());
			clickSprite(_inventory->getVanSprite());
			int t = 0;
			for (; t < 200 && _inventory->getState() != Inventory::kStateOpen; t++)
				tick1();
			const int slot = inSlot(kTokens);
			const Common::Point slotAt = slot >= 0 ? pointOn(_inventory->getItemSprite(slot)) : Common::Point(-1, -1);
			const Common::Point bottleAt = pointOn(shown(kBottle)), spot1 = pointOn(shown(kHotspot1)), spot3 = pointOn(shown(kHotspot3));
			debugC(3, kDebugScript, "souvenir check play points: the van parked %d,%d, the tokens' slot open %d,%d, the bottle %d,%d, hotspot 1 %d,%d, hotspot 3 %d,%d",
			       van.x, van.y, slotAt.x, slotAt.y, bottleAt.x, bottleAt.y, spot1.x, spot1.y, spot3.x, spot3.y);
			res += Common::String::format("; the van: open %d after %d ticks", _inventory->getState() == Inventory::kStateOpen ? 1 : 0, t);
			if (slot >= 0)
				clickSprite(_inventory->getItemSprite(slot));
			tick1();
			res += Common::String::format("; the tokens' slot %d: cursor %s, hover on the bottle %s", slot, _inventory->getCursor().c_str(), hoverOn(kBottle).c_str());
			clickOn(kBottle);
			tick1();
			res += Common::String::format("; on the bottle: tokens in a slot %d, cursor %s, bought %d, busy %d, hover on the bottle %s", inSlot(kTokens) >= 0 ? 1 : 0,
			                              _inventory->getCursor().c_str(), c->isBought() ? 1 : 0, c->isBusy() ? 1 : 0, hoverOn(kBottle).c_str());
			clickOn(kHotspot1);
			tick1();
			res += Common::String::format("; hotspot 1 clicked meanwhile: scene %s", scene().c_str());
			Character *fred = _script->getCharacter("FRED");
			const int bottle = c->getBottle();
			Common::String fetch;
			bool exitTried = false;
			Common::String exitResult = "-";
			int done = -1;
			for (int k = 1; k <= 600 && done < 0; k++) {
				if (fetch.empty() && c->isFetching())
					fetch = Common::String::format("Fred state %d %s, Fred_Takes_Bottle %d, the shelf %s", fred->getState(), _currentRoom->getAnim(fred->getSprite()).c_str(),
					                               _sound->isClipPlaying("Souvenir_Shop.Fred_Takes_Bottle") ? 1 : 0, bottle >= 0 ? _currentRoom->getAnim(bottle).c_str() : "-");
				if (!exitTried && !fetch.empty()) {
					exitTried = true;
					const bool hit = clickOn(kExit);
					if (tick1())
						exitResult = Common::String::format("-> %s", next.c_str());
					else
						exitResult = Common::String::format("point %d, still here %d", hit ? 1 : 0, _currentRoom->getName() == kShop ? 1 : 0);
				}
				if (tick1() && next != kShop)
					exitResult += Common::String::format(", then -> %s", next.c_str());
				if (!fetch.empty() && !c->isBusy())
					done = k;
			}
			res += Common::String::format("; fetch (%s); the exit clicked meanwhile: %s; done: the bottle in slot %d, scene %s held %d, busy %d", fetch.c_str(),
			                              exitResult.c_str(), inSlot(kBottle), scene().c_str(), _script->isBusy() ? 1 : 0, c->isBusy() ? 1 : 0);
			debugC(3, kDebugScript, "souvenir check play bottle: %s", res.c_str());

			// The next visit: the bottle had.
			pastScene();
			fromTown();
			pastScene();
			const Common::String hover = hoverOn(kBottle);
			clickOn(kBottle);
			const Common::String hadLine = lineAfterClick();
			debugC(3, kDebugScript, "souvenir check play had: bottle %s %s, hover %s, a click: %s", kindOf(kBottle).c_str(),
			       find(kBottle) >= 0 ? _currentRoom->getAnim(find(kBottle)).c_str() : "-", hover.c_str(), hadLine.c_str());
		}

		// The hotspots: 1 five times, 3 twice, each let rest.
		game();
		shop()->setIntroDone(true);
		fromTown();
		res.clear();
		static const char *const kSpots[] = { "OBJ_P03_SOUVENIR_STORE_HOTSPOT1", "OBJ_P03_SOUVENIR_STORE_HOTSPOT3" };
		for (uint h = 0; h < ARRAYSIZE(kSpots); h++) {
			res += Common::String::format("%shotspot %d:", h ? "; " : "", h ? 3 : 1);
			const int spot = find(kSpots[h]);
			for (int k = 0; k < (h ? 2 : 5); k++) {
				clickOn(kSpots[h]);
				res += Common::String::format(" %s", lineAfterClick().c_str());
				if (spot >= 0)
					res += Common::String::format(" (%s)", _currentRoom->getAnim(spot).c_str());
				pastScene();
				// A clickable takes no click until its animation rests.
				for (int t = 0; t < 120; t++)
					tick1();
			}
		}
		debugC(3, kDebugScript, "souvenir check play hotspots: %s", res.c_str());

		// The way out.
		game();
		shop()->setIntroDone(true);
		fromTown();
		const Common::Point out = pointOn(shown(kExit));
		clickOn(kExit);
		Common::String went = "-";
		for (int t = 0; t < 400 && went == "-"; t++) {
			if (tick1())
				went = Common::String::format("%s movie %d", next.c_str(), movie);
			else if (_script->isScenePlaying())
				_script->skip();
		}
		debugC(3, kDebugScript, "souvenir check play exit: a point on TO_P04 %d,%d; -> %s", out.x, out.y, went.c_str());
	}

	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
