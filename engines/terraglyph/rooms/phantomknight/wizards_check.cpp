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

// The script-level check of Phantom's wizard's skull and library (WP-077)
// against an independent reference written from the trace. Showdown has neither
// room.

#include "common/debug.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/rooms/phantomknight/wizards.h"

namespace Terraglyph {

static const char *wizBuildName(Room::Claim::Build b) {
	switch (b) {
	case Room::Claim::kDefault: return "default";
	case Room::Claim::kSkip: return "skip";
	case Room::Claim::kRequires: return "requires";
	case Room::Claim::kClickable: return "clickable";
	case Room::Claim::kSprite: return "sprite";
	case Room::Claim::kInventory: return "inventory";
	case Room::Claim::kExit: return "exit";
	}
	return "?";
}

void TerraglyphEngine::checkWizards() {
	const char *const kSkull = "ROOM_Wizards_Skull";
	const char *const kLibrary = "ROOM_P25_Wizards_Library";

	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kSkull;
	if (!found) {
		debugC(3, kDebugScript, "wizards check: no wizard's skull");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	// Every clip here is a dotted voice line (it ships with a speaker suffix), so
	// they match by prefix; reading exactly would say "found 0" of a name that is
	// right — the WP-074 trap.
	auto pfx = [&](const char *name) { return _sound->hasClipPrefix(name) ? 1 : 0; };

	auto claimOf = [&](RoomClass *rc, const char *object) {
		Room::Claim claim;
		rc->claimPlacement(object, claim);
		return claim;
	};

	// The classes the factory builds.
	{
		RoomClass *a = createRoomClass(*this, kSkull);
		RoomClass *b = createRoomClass(*this, kLibrary);
		debugC(3, kDebugScript, "wizards check classes: Wizards_Skull %s, Wizards_Library %s",
		       dynamic_cast<WizardsSkullRoom *>(a) ? "skull" : a ? "other" : "-",
		       dynamic_cast<WizardsLibraryRoom *>(b) ? "library" : b ? "other" : "-");
		delete a;
		delete b;
	}

	// -----------------------------------------------------------------------
	// The wizard's skull.
	{
		RoomClass *rc = createRoomClass(*this, kSkull);
		WizardsSkullRoom *sk = dynamic_cast<WizardsSkullRoom *>(rc);

		debugC(3, kDebugScript, "wizards check Skull clips: intro %s %d; demo %s %d; slide %s %d",
		       WizardsSkullRoom::kIntro, pfx(WizardsSkullRoom::kIntro), WizardsSkullRoom::kDemo, pfx(WizardsSkullRoom::kDemo),
		       WizardsSkullRoom::kSlide, pfx(WizardsSkullRoom::kSlide));

		newGameForCheck();
		// Fresh: every skull sits on face A (rotation 0).
		const Room::Claim s1 = claimOf(rc, "OBJ_SKULL1");
		const Room::Claim hand = claimOf(rc, "OBJ_SKULL_HAND");
		const Room::Claim exit = claimOf(rc, "OBJ_SKULL_EXIT");
		debugC(3, kDebugScript, "wizards check Skull claims: SKULL1 %s anim '%s'; HAND %s; EXIT %s",
		       wizBuildName(s1.build), s1.anim.c_str(), wizBuildName(hand.build), wizBuildName(exit.build));

		// The saved rotations drive the skull faces: a loaded Skull1=2 shows face C.
		Common::INIFile saved;
		saved.setKey("Skull1", kSkull, "2");
		saved.setKey("Skull2", kSkull, "0");
		saved.setKey("Skull3", kSkull, "3");
		saved.setKey("Skull4", kSkull, "1");
		saved.setKey("IntroDone", kSkull, "Yes");
		sk->loadKeys(saved);
		const int r0 = sk->getState(0), r1 = sk->getState(1), r2 = sk->getState(2), r3 = sk->getState(3);
		const bool introRead = sk->introDone();
		const Room::Claim s1c = claimOf(rc, "OBJ_SKULL1");
		sk->reset();
		Common::INIFile none;
		sk->loadKeys(none); // missing keys read as the reset defaults
		debugC(3, kDebugScript, "wizards check Skull state: rotations read %d,%d,%d,%d reset %d,%d,%d,%d; IntroDone read %d reset %d; SKULL1 at %d -> anim '%s'",
		       r0, r1, r2, r3, sk->getState(0), sk->getState(1), sk->getState(2), sk->getState(3),
		       introRead ? 1 : 0, sk->introDone() ? 1 : 0, 2, s1c.anim.c_str());

		debugC(3, kDebugScript, "wizards check Skull flow: attempt flag SkullPuzzleAttempted; demo flag SkullMovie; solved -> %s movie 6 + SkullPuzzle; demo done -> %s movie 31; combo keys SkullCombo0-3",
		       "ROOM_P24_Wizards_Bedroom", "ROOM_P08_Magic_Mirror_Room");
		delete rc;
	}

	// The puzzle played through the engine's tick (WP-095): the combination
	// pinned to 1,0,3,2, the saved rotations 2,0,3,1, and the save file's
	// Clickables section holding another face for skull 1.
	{
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto skull = [&]() { return dynamic_cast<WizardsSkullRoom *>(getRoomClass(kSkull)); };
		auto begin = [&](const char *from, const char *saved, bool introDone) {
			newGameForCheck();
			_sound->stop();
			static const int kCombo[4] = { 1, 0, 3, 2 };
			for (int i = 0; i < 4; i++)
				setGameInt(Common::String::format("SkullCombo%d", i), kCombo[i]);
			WizardsSkullRoom *sk = skull();
			Common::INIFile keys;
			for (int i = 0; i < 4; i++)
				keys.setKey(Common::String::format("Skull%d", i + 1), kSkull, Common::String(saved[i]));
			keys.setKey("IntroDone", kSkull, introDone ? "Yes" : "No");
			sk->loadKeys(keys);
			_script->setClickableState("OBJ_SKULL1", "ANIM_SKULL1D");
			showRoom(from);
			showRoom(kSkull);
			return sk;
		};
		auto faces = [&](WizardsSkullRoom *sk, bool clickables) {
			Common::String s;
			for (int i = 0; i < 4; i++) {
				const Common::String a = clickables ? _script->getClickableState(sk->getSkull(i)) : _currentRoom->getAnim(sk->getSkull(i));
				s += Common::String(i ? " " : "") + (a.empty() ? '-' : a.lastChar());
			}
			return s;
		};
		auto rotations = [&](WizardsSkullRoom *sk) {
			return Common::String::format("%d,%d,%d,%d", sk->getState(0), sk->getState(1), sk->getState(2), sk->getState(3));
		};
		auto exitName = [&](WizardsSkullRoom *sk) {
			return sk->getExit() >= 0 ? _currentRoom->getObjectName(sk->getExit()) : Common::String("-");
		};
		// A click on a skull, then the ticks until it rests on its next face.
		auto click = [&](WizardsSkullRoom *sk, int i) {
			_script->clickClickable(sk->getSkull(i));
			bool moved = false;
			for (int t = 0; t < 400; t++) {
				if (tick1())
					moved = true;
				if (!_script->isClickablePlaying(sk->getSkull(i)) && _currentRoom->isStopped(sk->getSkull(i)) && t > 0)
					break;
			}
			// The puzzle reads the faces on the tick after the rest.
			if (!moved && tick1())
				moved = true;
			return moved;
		};

		// An attempt, from the library, the intro not yet heard.
		{
			WizardsSkullRoom *sk = begin("ROOM_P25_Wizards_Library", "2031", false);
			debugC(3, kDebugScript, "wizards check Skull attempt: faces %s, clickables %s; exit %s, hand %s; SkullPuzzleAttempted %d, SkullMovie %d; intro playing %d, IntroDone %d, busy %d",
			       faces(sk, false).c_str(), faces(sk, true).c_str(), exitName(sk).c_str(), sk->getHand() >= 0 ? "built" : "-",
			       getGameFlag("SkullPuzzleAttempted") ? 1 : 0, getGameFlag("SkullMovie") ? 1 : 0, _script->isBusy() ? 1 : 0,
			       sk->introDone() ? 1 : 0, sk->isBusy() ? 1 : 0);
			_script->skip();
			const bool moved = tick1();
			debugC(3, kDebugScript, "wizards check Skull attempt first tick: rotations %s, room %s", rotations(sk).c_str(),
			       moved ? next.c_str() : "-");

			Common::String out;
			Common::String room3 = "-", room4 = "-";
			int movie4 = -1;
			for (int c = 0; c < 3; c++) {
				if (click(sk, 0))
					room3 = next;
				out += Common::String(c ? " " : "") + _script->getClickableState(sk->getSkull(0)).lastChar();
			}
			if (click(sk, 3)) {
				room4 = next;
				movie4 = movie;
			}
			debugC(3, kDebugScript, "wizards check Skull solve: SKULL1 %s, SKULL4 %c; after 3 clicks %s; after the 4th %s movie %d; SkullPuzzle %d; rotations %s",
			       out.c_str(), _script->getClickableState(sk->getSkull(3)).lastChar(), room3.c_str(), room4.c_str(), movie4,
			       getGameFlag("SkullPuzzle") ? 1 : 0, rotations(sk).c_str());
		}

		// The faces already at the combination: read on the first tick.
		{
			WizardsSkullRoom *sk = begin("ROOM_P25_Wizards_Library", "1032", true);
			(void)sk;
			int at = -1;
			Common::String to = "-";
			for (int t = 1; t <= 5 && at < 0; t++) {
				if (tick1()) {
					at = t;
					to = next;
				}
			}
			debugC(3, kDebugScript, "wizards check Skull at the combination: %s movie %d on tick %d", to.c_str(), movie, at);
		}

		// The hand's demonstration, from the magic mirror room.
		{
			WizardsSkullRoom *sk = begin("ROOM_P08_Magic_Mirror_Room", "2031", true);
			const int hand = sk->getHand();
			Common::String handText = "-";
			if (hand >= 0)
				handText = Common::String::format("built, depth %d, dx %d dy %d from its placement, %s on %s, %s", _currentRoom->getDepth(hand),
				                                  _currentRoom->getOffsetX(hand) - sk->getHandPlacedX(), _currentRoom->getOffsetY(hand) - sk->getHandPlacedY(),
				                                  _currentRoom->getAnim(hand).c_str(),
				                                  _currentRoom->getStep(hand) + 1 == _currentRoom->getStepCount(hand) ? "its last step" : "another step",
				                                  _currentRoom->isStopped(hand) ? "stopped" : "playing");
			debugC(3, kDebugScript, "wizards check Skull demo: faces %s, clickables %s; hand %s; exit %s; SkullMovie %d, SkullPuzzleAttempted %d; busy %d, cursor hidden %d",
			       faces(sk, false).c_str(), faces(sk, true).c_str(), handText.c_str(), exitName(sk).c_str(),
			       getGameFlag("SkullMovie") ? 1 : 0, getGameFlag("SkullPuzzleAttempted") ? 1 : 0, sk->isBusy() ? 1 : 0,
			       sk->hidesCursor() ? 1 : 0);

			const int relX = sk->getHandPlacedX() - _currentRoom->getOffsetX(sk->getSkull(0));
			const int relY = sk->getHandPlacedY() - _currentRoom->getOffsetY(sk->getSkull(0));
			Common::String trace;
			bool onSpot = true, busy = true, moved = false;
			int mode = sk->handMode();
			for (int t = 0; t < 6000 && !moved; t++) {
				moved = tick1();
				const int now = sk->handMode();
				if (now != mode && hand >= 0) {
					const char *what = nullptr;
					Common::String where;
					if (now == 2) {
						const int step = sk->handStep();
						const int at = step < 4 ? step : 3;
						where = step < 4 ? Common::String::format("lower %d", step + 1) : Common::String("lower rest");
						onSpot = onSpot && _currentRoom->getOffsetX(hand) == _currentRoom->getOffsetX(sk->getSkull(at)) + relX &&
						         _currentRoom->getOffsetY(hand) == _currentRoom->getOffsetY(sk->getSkull(at)) + relY + (step < 4 ? 0 : 480);
					} else if (now == 3) {
						what = "turn";
					} else if (now == 4) {
						what = "return";
					} else if (now == 5) {
						what = "lift";
					} else if (now == 6) {
						what = "done";
					}
					if (what)
						where = what;
					if (!where.empty())
						trace += (trace.empty() ? "" : ", ") + where;
					mode = now;
				}
				if (!moved)
					busy = busy && sk->isBusy();
			}
			debugC(3, kDebugScript, "wizards check Skull demo trace: %s; each lowering on its spot %d; busy all through %d",
			       trace.c_str(), onSpot ? 1 : 0, busy ? 1 : 0);
			debugC(3, kDebugScript, "wizards check Skull demo end: %s movie %d; faces %s; rotations %s",
			       moved ? next.c_str() : "-", movie, faces(sk, true).c_str(), rotations(sk).c_str());
		}
	}

	// -----------------------------------------------------------------------
	// The wizard's library.
	{
		RoomClass *rc = createRoomClass(*this, kLibrary);

		debugC(3, kDebugScript, "wizards check Library clips: reveal %s %d; taunt %s %d / %s %d; hint %s %d / %s %d / %s %d; hotspot1 %s %d; hotspot3 %s %d",
		       WizardsLibraryRoom::kRevealVoice, pfx(WizardsLibraryRoom::kRevealVoice),
		       WizardsLibraryRoom::kTaunt[0], pfx(WizardsLibraryRoom::kTaunt[0]), WizardsLibraryRoom::kTaunt[1], pfx(WizardsLibraryRoom::kTaunt[1]),
		       WizardsLibraryRoom::kShelfHint[0], pfx(WizardsLibraryRoom::kShelfHint[0]), WizardsLibraryRoom::kShelfHint[1], pfx(WizardsLibraryRoom::kShelfHint[1]),
		       WizardsLibraryRoom::kShelfHint[2], pfx(WizardsLibraryRoom::kShelfHint[2]),
		       WizardsLibraryRoom::kHotspot1, pfx(WizardsLibraryRoom::kHotspot1), WizardsLibraryRoom::kHotspot3, pfx(WizardsLibraryRoom::kHotspot3));

		newGameForCheck();
		const Room::Claim underHidden = claimOf(rc, "OBJ_P25_WIZARDS_LIBRARY_UNDERLAY");
		const Room::Claim shelfOpen = claimOf(rc, "OBJ_P25_WIZARDS_LIBRARY_SHELF");
		const Room::Claim p24Hidden = claimOf(rc, "OBJ_P25_TO_P24");
		setGameFlag("SkullPuzzle", true);
		const Room::Claim underSolved = claimOf(rc, "OBJ_P25_WIZARDS_LIBRARY_UNDERLAY");
		const Room::Claim shelfSolved = claimOf(rc, "OBJ_P25_WIZARDS_LIBRARY_SHELF");
		const Room::Claim p24Solved = claimOf(rc, "OBJ_P25_TO_P24");
		debugC(3, kDebugScript, "wizards check Library claims: UNDERLAY unsolved %s solved %s (depth %d); SHELF unsolved %s solved %s; TO_P24 unsolved %s solved %s",
		       wizBuildName(underHidden.build), wizBuildName(underSolved.build), underSolved.depth,
		       wizBuildName(shelfOpen.build), wizBuildName(shelfSolved.build),
		       wizBuildName(p24Hidden.build), wizBuildName(p24Solved.build));

		debugC(3, kDebugScript, "wizards check Library reveal: first (SkullMovie clear) -> Big Head %s on %s; after -> %s; movie 61",
		       WizardsLibraryRoom::kRevealVoice, WizardsLibraryRoom::kRevealBg, WizardsLibraryRoom::kSkullRoom);
		delete rc;
	}

	// -----------------------------------------------------------------------
	// The library played through the engine's mouse and tick (WP-102).
	{
		const char *const kBook = "OBJ_INV_SPELL_BOOK";
		const char *const kShelfObj = "OBJ_P25_WIZARDS_LIBRARY_SHELF";
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto findObj = [&](const char *object) {
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == object && !_currentRoom->isHidden(s))
					return (int)s;
			return -1;
		};
		auto pointOn = [&](int sprite) {
			for (int y = 0; y < 480; y += 3)
				for (int x = 0; x < 640; x += 3)
					if (_currentRoom->hitTest(x, y) == sprite)
						return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto clickOn = [&](const char *object) {
			const int sprite = findObj(object);
			const Common::Point p = sprite >= 0 ? pointOn(sprite) : Common::Point(-1, -1);
			if (p.x < 0)
				return false;
			handleMouse(false, p);
			handleMouse(true, p);
			return true;
		};
		// The room come from, then the library, past its opening.
		auto visit = [&](const char *from) {
			_sound->stop();
			_mouseDown = false;
			showRoom(from);
			showRoom(kLibrary);
			for (int t = 0; t < 300 && _script->isBusy(); t++) {
				tick1();
				if (_script->isScenePlaying())
					_script->skip();
			}
		};
		// The scene a click starts, skipped; or the room it asks for.
		auto after = [&](const char *object) {
			if (!clickOn(object))
				return Common::String("not hit");
			for (int t = 0; t < 5; t++) {
				if (tick1())
					return Common::String::format("-> %s movie %d", next.c_str(), movie);
				if (!_script->getScene().empty()) {
					const Common::String s = _script->getScene();
					_script->skip();
					tick1();
					return s;
				}
			}
			return Common::String("nothing");
		};
		auto inSlot = [&](const char *item) {
			int n = 0;
			for (uint i = 0; i < Inventory::kSlotCount; i++)
				n += _inventory->getSlot(i) == item ? 1 : 0;
			return n;
		};
		Common::String required;
		_objectIni.getKey("requiredanim", kShelfObj, required);

		// Fresh: the claims as built, the hints, the hotspots.
		newGameForCheck();
		if (RoomClass *rc = getRoomClass(kLibrary))
			rc->reset();
		visit("ROOM_P24_Wizards_Bedroom");
		const int shelf = findObj(kShelfObj);
		Common::String out = Common::String::format("fresh: shelf %s, underlay %d, way to P24 %d; hints",
		                                            shelf < 0 ? "-" : _currentRoom->isRequiresObject(shelf) ? "requires" : _currentRoom->isClickable(shelf) ? "clickable" : "other",
		                                            findObj("OBJ_P25_WIZARDS_LIBRARY_UNDERLAY") >= 0 ? 1 : 0, findObj("OBJ_P25_TO_P24") >= 0 ? 1 : 0);
		for (int k = 0; k < 4; k++)
			out += " " + after(kShelfObj);
		out += Common::String::format("; hotspots %s %s", after("OBJ_P25_WIZARDS_LIBRARY_HOTSPOT1").c_str(),
		                              after("OBJ_P25_WIZARDS_LIBRARY_HOTSPOT3").c_str());
		debugC(3, kDebugScript, "wizards check Library play fresh: %s", out.c_str());

		// The spell book on the shelf, SkullMovie clear.
		_inventory->addItem(kBook, "ANIM_TOOLBARSPELL_BOOK", required);
		_inventory->setCursor(required);
		const Common::String used = after(kShelfObj);
		out = Common::String::format("the book (%s) on the shelf: %s, Big Head %s on %s back to %s; in a slot %d, held %d, cursor %s", required.c_str(),
		                             used.c_str(), getBigHeadScene().c_str(), getBigHeadBackground().c_str(), getBigHeadNext().c_str(),
		                             inSlot(kBook), _inventory->hasItem(kBook) ? 1 : 0, _inventory->getCursor().c_str());
		_inventory->setCursor("ANIM_CURSORARROW");
		visit("ROOM_Big_Head");
		out += Common::String::format("; then a plain click: %s", after(kShelfObj).c_str());
		setGameFlag("SkullMovie", true);
		visit("ROOM_Big_Head");
		out += Common::String::format("; SkullMovie set: %s", after(kShelfObj).c_str());
		debugC(3, kDebugScript, "wizards check Library play book: %s", out.c_str());

		// SkullMovie set, the book still in a slot.
		newGameForCheck();
		setGameFlag("SkullMovie", true);
		visit("ROOM_P24_Wizards_Bedroom");
		_inventory->addItem(kBook, "ANIM_TOOLBARSPELL_BOOK", required);
		_inventory->setCursor(required);
		out = Common::String::format("SkullMovie set, the book on the shelf: %s", after(kShelfObj).c_str());
		_inventory->setCursor("ANIM_CURSORARROW");

		// The taunts, back from the skull room.
		newGameForCheck();
		setGameFlag("SkullPuzzleAttempted", true);
		_sound->stop();
		showRoom("ROOM_Wizards_Skull");
		_script->skip();
		showRoom(kLibrary);
		Common::String taunt = "-";
		for (int t = 0; t < 300 && taunt == "-"; t++) {
			tick1();
			if (_script->getScene().hasPrefix("Wizards_Library.300C"))
				taunt = _script->getScene();
			else if (_script->isScenePlaying())
				_script->skip();
		}
		out += Common::String::format("; from the skull room, attempted: %s", taunt.c_str());
		_script->skip();
		setGameFlag("SkullPuzzle", true);
		showRoom("ROOM_Wizards_Skull");
		_script->skip();
		showRoom(kLibrary);
		taunt = "-";
		for (int t = 0; t < 300; t++) {
			tick1();
			if (_script->getScene().hasPrefix("Wizards_Library.300C"))
				taunt = _script->getScene();
			else if (_script->isScenePlaying())
				_script->skip();
		}
		out += Common::String::format("; solved: %s", taunt.c_str());
		const int under = findObj("OBJ_P25_WIZARDS_LIBRARY_UNDERLAY");
		out += Common::String::format("; solved: underlay %d depth %d, shelf %d, way to P24 %d", under >= 0 ? 1 : 0,
		                              under >= 0 ? _currentRoom->getDepth(under) : 0, findObj(kShelfObj) >= 0 ? 1 : 0,
		                              findObj("OBJ_P25_TO_P24") >= 0 ? 1 : 0);
		debugC(3, kDebugScript, "wizards check Library play after: %s", out.c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
