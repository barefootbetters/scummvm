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
#include "terraglyph/rooms/phantomknight/garden.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkGarden() {
	// Phantom's gardener's house, garden and garden plaque (WP-060).
	const char *const kHouse = "ROOM_P05_Gardeners_House";
	const char *const kGarden = "ROOM_P06_Garden";
	const char *const kPlaque = "ROOM_Garden_Plaque";
	const char *const kTown = "ROOM_P04_Town";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kHouse;
	if (!found) {
		debugC(3, kDebugScript, "garden check: no gardener's house");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *a = createRoomClass(*this, kHouse);
		RoomClass *b = createRoomClass(*this, kGarden);
		RoomClass *c = createRoomClass(*this, kPlaque);
		debugC(3, kDebugScript, "garden check classes: Gardener's House %s; Garden %s; Plaque %s", dynamic_cast<GardenersHouseRoom *>(a) ? "house" : "-",
		       dynamic_cast<GardenRoom *>(b) ? "garden" : "-", dynamic_cast<GardenPlaqueRoom *>(c) ? "plaque" : "-");
		delete a;
		delete b;
		delete c;
	}
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto find = [&](const char *object) {
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == object)
				return (int)s;
		}
		return -1;
	};
	auto sprite = [&](int s) {
		if (s < 0)
			return Common::String("none");
		Room &r = *_currentRoom;
		const int p = r.getParent(s);
		return Common::String::format("%s %s mode %d step %u depth %d hit %d under %s%s%s%s", r.getObjectName(s).c_str(), r.getAnim(s).c_str(), r.getMode(s),
		                              r.getStep(s), r.getDepth(s), r.getHitType(s), p == 0 ? "root" : r.getLabel(p).c_str(),
		                              r.isRequiresObject(s) ? " requires" : "", r.isClickable(s) ? " clickable" : "",
		                              r.getDestination(s).empty() ? "" : " exit");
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
	auto playing = [&](const char *const *names, uint n) {
		Common::String out;
		for (uint i = 0; i < n; i++) {
			if (_sound->isClipPlaying(names[i]))
				out += Common::String::format("%s%s", out.empty() ? "" : " ", names[i]);
		}
		return out.empty() ? Common::String("none") : out;
	};
	static const char *const kHouseSounds[] = { "Gardeners_House.Puzzle_Right", "Gardeners_House.Door", "Gardeners_House.Puzzle_Wrong" };
	// A fresh story with these flags.
	auto story = [&](bool crest, bool screaming) {
		newGameForCheck();
		setGameFlag("CrestPuzzle", crest);
		setGameFlag("Screaming", screaming);
		_sound->stop();
	};
	auto entry = [&]() {
		return Common::String::format("opening '%s' held %d; walks in: %s", _script->getOpening().c_str(), _script->isBusy() ? 1 : 0, walker().c_str());
	};

	// The house: its placements, without and with CrestPuzzle; the entries.
	{
		story(false, false);
		showRoom(kTown);
		showRoom(kHouse);
		GardenersHouseRoom *h = dynamic_cast<GardenersHouseRoom *>(getRoomClass(kHouse));
		Common::String out = Common::String::format("unsolved: plaque %s; way to the garden %s; door %s; from the town: %s; scream %s",
		                                            sprite(find("OBJ_P05_GARDENERS_HOUSE_PLACQUE")).c_str(), sprite(find("OBJ_P05_TO_P06")).c_str(),
		                                            sprite(h->getDoor()).c_str(), entry().c_str(), h->getScream().empty() ? "none" : "one");
		story(true, false);
		showRoom(kGarden);
		showRoom(kHouse);
		out += Common::String::format("; solved: plaque %s; way to the garden %s; door %s; from the garden: %s", sprite(find("OBJ_P05_GARDENERS_HOUSE_PLACQUE")).c_str(),
		                              sprite(find("OBJ_P05_TO_P06")).c_str(), sprite(h->getDoor()).c_str(), entry().c_str());
		uint intros = 0, screams = 0;
		for (uint k = 0; k < 100; k++) {
			story(false, true);
			showRoom(kTown);
			showRoom(kHouse);
			const Common::String &o = _script->getOpening();
			if (o == "Gardeners_House.Intro_")
				intros |= 1;
			else if (o == "Gardeners_House.Intro2_")
				intros |= 2;
			const Common::String &s = h->getScream();
			if (s.hasPrefix("Gardeners_House.Jane_Screaming") && s.size() == 31)
				screams |= 1 << (s[30] - '0');
		}
		Common::String sc;
		for (int v = 0; v < 10; v++) {
			if (screams & (1 << v))
				sc += Common::String::format(" %d", v);
		}
		out += Common::String::format("; screaming, over 100 visits: Intro_ %d, Intro2_ %d, screams%s", intros & 1 ? 1 : 0, intros & 2 ? 1 : 0, sc.c_str());
		debugC(3, kDebugScript, "garden check house: %s", out.c_str());
	}

	// Back from the plaque: untried, tried and wrong four times, solved.
	{
		Common::String out;
		story(false, false);
		showRoom(kPlaque);
		showRoom(kHouse);
		out = Common::String::format("untried: %s, sounds %s", entry().c_str(), playing(kHouseSounds, 3).c_str());
		for (uint k = 0; k < 4; k++) {
			showRoom(kPlaque);
			_script->sendEvent("OBJ_GARDEN_PLAQUE_LION", false);
			_sound->stop();
			showRoom(kHouse);
			out += Common::String::format("; tried %u: opening '%s', sounds %s", k + 1, _script->getOpening().c_str(), playing(kHouseSounds, 3).c_str());
			_script->skip();
		}
		story(true, false);
		showRoom(kPlaque);
		showRoom(kHouse);
		GardenersHouseRoom *h = dynamic_cast<GardenersHouseRoom *>(getRoomClass(kHouse));
		out += Common::String::format("; solved: opening '%s', sounds %s, door %s", _script->getOpening().c_str(), playing(kHouseSounds, 3).c_str(),
		                              sprite(h->getDoor()).c_str());
		debugC(3, kDebugScript, "garden check return: %s", out.c_str());
	}

	// The house's plaque: Big Head's lines in turn, then, with a ball, the
	// puzzle.
	{
		story(false, false);
		showRoom(kHouse);
		Common::String out;
		for (uint k = 0; k < 4; k++) {
			_script->sendEvent("OBJ_P05_GARDENERS_HOUSE_PLACQUE", false);
			tick1();
			out += Common::String::format("%s%s '%s' on %s back to %s", k ? ", " : "", next.c_str(), getBigHeadScene().c_str(), getBigHeadBackground().c_str(),
			                              getBigHeadNext().c_str());
		}
		out += Common::String::format("; PlaqueSeen %s", getGameString("PlaqueSeen").c_str());
		static const char *const kBalls[] = { "RedBallFound", "YellowBallFound", "BlueBallFound" };
		for (uint b = 0; b < 3; b++) {
			story(false, false);
			setGameFlag(kBalls[b], true);
			showRoom(kHouse);
			_script->sendEvent("OBJ_P05_GARDENERS_HOUSE_PLACQUE", false);
			tick1();
			out += Common::String::format("; %s: to %s", kBalls[b], next.c_str());
		}
		debugC(3, kDebugScript, "garden check plaque: %s", out.c_str());
	}

	// The garden: the tracks without and with MazeEntered, and their lines.
	{
		story(false, false);
		showRoom(kHouse);
		showRoom(kGarden);
		Common::String out = Common::String::format("tracks %s; from the house: %s", sprite(find("OBJ_P06_GARDEN_TRACKS")).c_str(), walker().c_str());
		story(false, false);
		setGameFlag("MazeEntered", true);
		showRoom(kGarden);
		out += Common::String::format("; maze entered: tracks %s; lines", sprite(find("OBJ_P06_GARDEN_TRACKS")).c_str());
		_script->skip();
		for (uint k = 0; k < 4; k++) {
			_script->sendEvent("OBJ_P06_GARDEN_TRACKS", true);
			out += Common::String::format(" '%s' held %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
			_script->skip();
		}
		debugC(3, kDebugScript, "garden check garden: %s", out.c_str());
	}

	// The garden plaque: its buttons, the mouse over one, the crest pressed
	// right, a button pressed twice, and a wrong order.
	{
		auto plaque = [&]() { return dynamic_cast<GardenPlaqueRoom *>(getRoomClass(kPlaque)); };
		static const int kCrest[4] = { 2, 4, 1, 3 };
		auto setCrest = [&](const int crest[4]) {
			for (uint i = 0; i < 4; i++)
				setGameInt(Common::String::format("CrestSequence%u", i), crest[i]);
		};
		story(false, false);
		setCrest(kCrest);
		showRoom(kPlaque);
		GardenPlaqueRoom *p = plaque();
		Common::String out;
		for (uint i = 0; i < GardenPlaqueRoom::kButtons; i++)
			out += Common::String::format("%s%s", i ? "; " : "", sprite(p->getButton(i)).c_str());
		_hover = p->getButton(2);
		tick1();
		out += Common::String::format("; the mouse on the deer: steps %u %u %u %u", _currentRoom->getStep(p->getButton(0)), _currentRoom->getStep(p->getButton(1)),
		                              _currentRoom->getStep(p->getButton(2)), _currentRoom->getStep(p->getButton(3)));
		_hover = -1;
		tick1();
		debugC(3, kDebugScript, "garden check buttons: %s", out.c_str());

		// Right: deer (2), dragon (4), bush (1), lion (3), the deer twice.
		static const uint kOrder[] = { 2, 3, 3, 1, 0 };
		out.clear();
		for (uint k = 0; k < ARRAYSIZE(kOrder); k++) {
			_script->sendEvent(GardenPlaqueRoom::getButtonObject(kOrder[k]), true);
			tick1();
			out += Common::String::format("%s%s: step %u, presses %d, right %d", k ? "; " : "", GardenPlaqueRoom::getButtonObject(kOrder[k]) + 18,
			                              _currentRoom->getStep(p->getButton(kOrder[k])), p->getPresses(), p->isAllRight() ? 1 : 0);
			if (!next.empty())
				break;
		}
		out += Common::String::format("; then to %s, busy %d, CrestPuzzle %s, tried %d, Button_Click playing %d", next.c_str(), p->isBusy() ? 1 : 0,
		                              getGameString("CrestPuzzle").c_str(), GardenPlaqueRoom::wasTried() ? 1 : 0,
		                              _sound->isClipPlaying("Gardeners_House.Button_Click") ? 1 : 0);
		// Wrong: lion first.
		story(false, false);
		setCrest(kCrest);
		showRoom(kPlaque);
		p = plaque();
		static const uint kWrong[] = { 0, 1, 2, 3 };
		for (uint k = 0; k < ARRAYSIZE(kWrong); k++) {
			_script->sendEvent(GardenPlaqueRoom::getButtonObject(kWrong[k]), true);
			tick1();
		}
		out += Common::String::format("; lion, bush, deer, dragon: right %d, to %s, CrestPuzzle %s", p->isAllRight() ? 1 : 0, next.c_str(),
		                              getGameString("CrestPuzzle").c_str());
		newGameForCheck();
		out += Common::String::format("; a new game: tried %d", GardenPlaqueRoom::wasTried() ? 1 : 0);
		debugC(3, kDebugScript, "garden check crest: %s", out.c_str());
	}

	// -----------------------------------------------------------------------
	// The three rooms played through the engine's mouse and tick (WP-112).
	{
		auto shown = [&](const char *name) {
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == name && !_currentRoom->isHidden(s))
					return (int)s;
			return -1;
		};
		auto pointOn = [&](int target) {
			for (int y = 0; y < 480; y += 3)
				for (int x = 0; x < 640; x += 3)
					if (_currentRoom->hitTest(x, y) == target)
						return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto clickOn = [&](const char *name) {
			const int target = shown(name);
			const Common::Point at = target >= 0 ? pointOn(target) : Common::Point(-1, -1);
			if (at.x < 0)
				return false;
			handleMouse(false, at);
			handleMouse(true, at);
			return true;
		};
		auto house = [&]() { return dynamic_cast<GardenersHouseRoom *>(getRoomClass(kHouse)); };
		auto plaque = [&]() { return dynamic_cast<GardenPlaqueRoom *>(getRoomClass(kPlaque)); };
		auto game = [&]() {
			newGameForCheck();
			house()->reset();
			plaque()->reset();
			_sound->stop();
			_mouseDown = false;
		};
		auto visit = [&](const char *from, const char *room) {
			showRoom(from);
			_sound->stop();
			showRoom(room);
		};
		auto pastOpening = [&]() {
			for (int t = 0; t < 400 && _script->isBusy(); t++) {
				tick1();
				if (_script->isScenePlaying())
					_script->skip();
			}
		};
		Common::String firstScene;
		auto until = [&](int limit) {
			firstScene.clear();
			for (int t = 0; t < limit; t++) {
				if (firstScene.empty() && !_script->getScene().empty())
					firstScene = _script->getScene();
				if (tick1())
					return Common::String::format("%s movie %d", next.c_str(), movie);
				if (firstScene.empty() && !_script->getScene().empty())
					firstScene = _script->getScene();
				if (_script->isScenePlaying())
					_script->skip();
			}
			return Common::String("-");
		};
		auto lineAfterClick = [&]() {
			for (int t = 0; t < 3 && _script->getScene().empty(); t++)
				tick1();
			const Common::String s = _script->getScene();
			return s.empty() ? Common::String("none") : s;
		};
		auto opening = [&]() { return _script->getOpening().empty() ? Common::String("none") : _script->getOpening(); };
		auto walking = [&](const char *who) {
			Character *ch = _script->getCharacter(who);
			return ch && ch->getState() == Character::kStateEndWalk ? 1 : 0;
		};
		auto kindOf = [&](const char *name) {
			const int s = find(name);
			if (s < 0)
				return Common::String("none");
			return Common::String::format("%s hit %d step %d hidden %d", _currentRoom->isRequiresObject(s) ? "requires" : "other",
			                              _currentRoom->getHitType(s), _currentRoom->getStep(s), _currentRoom->isHidden(s) ? 1 : 0);
		};

		// The house, fresh, from the town.
		game();
		visit(kTown, kHouse);
		Common::String res = Common::String::format("opening %s; Daphne walking in %d; door %s mode %d; plaque %s; TO_P06 %s", opening().c_str(),
		                                            walking("DAPHNE"), kindOf("OBJ_P05_GARDENERS_HOUSE_DOOR").c_str(),
		                                            find("OBJ_P05_GARDENERS_HOUSE_DOOR") >= 0 ? _currentRoom->getMode(find("OBJ_P05_GARDENERS_HOUSE_DOOR")) : -1,
		                                            kindOf("OBJ_P05_GARDENERS_HOUSE_PLACQUE").c_str(), kindOf("OBJ_P05_TO_P06").c_str());
		debugC(3, kDebugScript, "garden check play house entry: %s", res.c_str());

		// Jane screaming.
		game();
		setGameFlag("Screaming", true);
		res.clear();
		for (int k = 0; k < 3; k++) {
			visit(kTown, kHouse);
			const GardenersHouseRoom *h = house();
			res += Common::String::format("%s%s, %s (playing %d)", k ? "; " : "", opening().c_str(), h->getScream().c_str(),
			                              _sound->isClipPlaying(h->getScream()) ? 1 : 0);
			pastOpening();
		}
		debugC(3, kDebugScript, "garden check play house screaming: %s", res.c_str());

		// The plaque with no ball found: Big Head, his three lines in turn.
		game();
		visit(kTown, kHouse);
		pastOpening();
		res.clear();
		for (int k = 0; k < 4; k++) {
			clickOn("OBJ_P05_GARDENERS_HOUSE_PLACQUE");
			const Common::String to = until(20);
			res += Common::String::format("%s-> %s, %s on %s, then %s", k ? "; " : "", to.c_str(), _bigHeadScene.c_str(), _bigHeadBackground.c_str(),
			                              _bigHeadNext.c_str());
			visit(kTown, kHouse);
			pastOpening();
		}
		res += Common::String::format("; PlaqueSeen %d", getGameFlag("PlaqueSeen") ? 1 : 0);
		debugC(3, kDebugScript, "garden check play plaque big head: %s", res.c_str());

		// A ball found: the plaque's puzzle; its room, the buttons, the hover.
		game();
		setGameFlag("RedBallFound", true);
		visit(kTown, kHouse);
		pastOpening();
		clickOn("OBJ_P05_GARDENERS_HOUSE_PLACQUE");
		Common::String to = until(20);
		res = Common::String::format("-> %s", to.c_str());
		showRoom(kPlaque);
		GardenPlaqueRoom *pr = plaque();
		res += Common::String::format("; entry: opening %s, toolbar x %d, tried %d, lion %s", opening().c_str(), _inventory->getVanX(),
		                              GardenPlaqueRoom::wasTried() ? 1 : 0, kindOf(GardenPlaqueRoom::getButtonObject(0)).c_str());
		pastOpening();
		const int bush = pr->getButton(1);
		handleMouse(false, pointOn(bush));
		tick1();
		res += Common::String::format("; over the bush: bush step %d, lion step %d", _currentRoom->getStep(bush), _currentRoom->getStep(pr->getButton(0)));
		debugC(3, kDebugScript, "garden check play plaque room: %s", res.c_str());

		// The crest: right, then wrong twice.
		auto tryCrest = [&](const uint order[4]) {
			Common::String r;
			for (int k = 0; k < 4; k++) {
				const int b = pr->getButton(order[k]);
				clickOn(GardenPlaqueRoom::getButtonObject(order[k]));
				tick1();
				r += Common::String::format("%s%s step %d click %d", k ? ", " : "", GardenPlaqueRoom::getButtonObject(order[k]) + 18, _currentRoom->getStep(b),
				                            _sound->isClipPlaying("Gardeners_House.Button_Click") ? 1 : 0);
				if (k == 3)
					r += Common::String::format("; busy %d, that tick -> %s movie %d", pr->isBusy() ? 1 : 0, next.empty() ? "-" : next.c_str(), movie);
			}
			return r;
		};
		static const uint kRight[4] = { 0, 1, 2, 3 }; // lion 3, bush 1, deer 2, dragon 4
		static const uint kWrong[4] = { 1, 0, 2, 3 };
		game();
		setGameFlag("RedBallFound", true);
		setGameInt("CrestSequence0", 3);
		setGameInt("CrestSequence1", 1);
		setGameInt("CrestSequence2", 2);
		setGameInt("CrestSequence3", 4);
		visit(kHouse, kPlaque);
		pastOpening();
		pr = plaque();
		res = "right: " + tryCrest(kRight);
		res += Common::String::format(", CrestPuzzle %d", getGameFlag("CrestPuzzle") ? 1 : 0);
		showRoom(kHouse);
		const int door = find("OBJ_P05_GARDENERS_HOUSE_DOOR");
		res += Common::String::format("; the house: right %d door %d, door mode %d step %d, opening %s, plaque %s, TO_P06 %s",
		                              _sound->isClipPlaying("Gardeners_House.Puzzle_Right") ? 1 : 0, _sound->isClipPlaying("Gardeners_House.Door") ? 1 : 0,
		                              door >= 0 ? _currentRoom->getMode(door) : -1, door >= 0 ? _currentRoom->getStep(door) : -1, opening().c_str(),
		                              kindOf("OBJ_P05_GARDENERS_HOUSE_PLACQUE").c_str(), kindOf("OBJ_P05_TO_P06").c_str());
		debugC(3, kDebugScript, "garden check play crest right: %s", res.c_str());

		game();
		setGameFlag("RedBallFound", true);
		setGameInt("CrestSequence0", 3);
		setGameInt("CrestSequence1", 1);
		setGameInt("CrestSequence2", 2);
		setGameInt("CrestSequence3", 4);
		res.clear();
		for (int k = 0; k < 2; k++) {
			visit(kHouse, kPlaque);
			pastOpening();
			pr = plaque();
			res += Common::String::format("%swrong: %s", k ? "; " : "", tryCrest(kWrong).c_str());
			showRoom(kHouse);
			res += Common::String::format(", CrestPuzzle %d; the house: wrong %d, opening %s", getGameFlag("CrestPuzzle") ? 1 : 0,
			                              _sound->isClipPlaying("Gardeners_House.Puzzle_Wrong") ? 1 : 0, opening().c_str());
			pastOpening();
		}
		// Left untried by its exit.
		visit(kHouse, kPlaque);
		pastOpening();
		clickOn("OBJ_GARDEN_PLAQUE_EXIT");
		to = until(1500);
		showRoom(kHouse);
		res += Common::String::format("; left untried -> %s; the house: wrong %d, opening %s", to.c_str(),
		                              _sound->isClipPlaying("Gardeners_House.Puzzle_Wrong") ? 1 : 0, opening().c_str());
		debugC(3, kDebugScript, "garden check play crest wrong: %s", res.c_str());

		// The garden.
		game();
		visit(kHouse, kGarden);
		res = Common::String::format("from the house: Velma walking in %d; tracks %s", walking("VELMA"), kindOf("OBJ_P06_GARDEN_TRACKS").c_str());
		game();
		setGameFlag("MazeEntered", true);
		visit(kHouse, kGarden);
		pastOpening();
		res += Common::String::format("; MazeEntered: tracks %s:", kindOf("OBJ_P06_GARDEN_TRACKS").c_str());
		for (int k = 0; k < 4; k++) {
			for (int t = 0; t < 300 && _script->isBusy(); t++)
				tick1();
			const int tr = shown("OBJ_P06_GARDEN_TRACKS");
			for (int t = 0; t < 200 && tr >= 0 && _script->isClickablePlaying(tr); t++)
				tick1();
			clickOn("OBJ_P06_GARDEN_TRACKS");
			res += " " + lineAfterClick();
			_script->skip();
		}
		static const char *const kWays[] = { "OBJ_P06_TO_P05", "OBJ_P06_TO_HEDGE_MAZE" };
		for (int k = 0; k < 2; k++) {
			game();
			visit(kHouse, kGarden);
			pastOpening();
			clickOn(kWays[k]);
			to = until(1500);
			res += Common::String::format("; %s -> %s, scene %s", kWays[k], to.c_str(), firstScene.empty() ? "none" : firstScene.c_str());
		}
		debugC(3, kDebugScript, "garden check play garden: %s", res.c_str());
	}

	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
