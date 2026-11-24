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

// Phantom of the Knight's wizard's skull and library (WP-077), the first of the
// audit's group-8 (Upstairs) rooms. The addresses are Phantom's.

#include <math.h>

#include "common/debug.h"

#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/rooms/phantomknight/wizards.h"

namespace Terraglyph {

static const char *const kSkull = "ROOM_Wizards_Skull";
static const char *const kLibrary = "ROOM_P25_Wizards_Library";
static const char *const kMirrorRoom = "ROOM_P08_Magic_Mirror_Room";
static const char *const kBedroom = "ROOM_P24_Wizards_Bedroom";

static const char *const kSkullHand = "OBJ_SKULL_HAND";
static const char *const kSkullExit = "OBJ_SKULL_EXIT";
static const char *const kSpellBook = "OBJ_INV_SPELL_BOOK";

static const char *const kShelf = "OBJ_P25_WIZARDS_LIBRARY_SHELF";
static const char *const kUnderlay = "OBJ_P25_WIZARDS_LIBRARY_UNDERLAY";
static const char *const kToP24 = "OBJ_P25_TO_P24";
static const char *const kLibHotspot1 = "OBJ_P25_WIZARDS_LIBRARY_HOTSPOT1";
static const char *const kLibHotspot3 = "OBJ_P25_WIZARDS_LIBRARY_HOTSPOT3";

// 0x4070C0 pair (the gallery's isMirrorPlaced idiom): the item is held but no
// longer in a toolbar slot, i.e. it has been used.
static bool used(TerraglyphEngine &engine, const char *item) {
	if (!engine.getInventory()->hasItem(item))
		return false;
	for (uint i = 0; i < Inventory::kSlotCount; i++)
		if (engine.getInventory()->getSlot(i) == item)
			return false;
	return true;
}

// ---------------------------------------------------------------------------
// The wizard's skull (the Skull Puzzle room)

const char *WizardsSkullRoom::kIntro = "Wizards_Library.300D_";
const char *WizardsSkullRoom::kDemo = "Magic_Mirror_Room.Wizard_";
const char *WizardsSkullRoom::kSlide = "Wizards_Skull.Skull_Slide";
const char *WizardsSkullRoom::kHandLift = "ANIM_SKULL_HANDLIFT";
const char *WizardsSkullRoom::kHandTurn = "ANIM_SKULL_HANDTURN";
const char *WizardsSkullRoom::kHandReturn = "ANIM_SKULL_HANDRETURN";

int WizardsSkullRoom::findSprite(const Common::String &object) const {
	const Room &room = *_engine.getRoom();
	for (uint s = 0; s < room.getSpriteCount(); s++)
		if (room.getObjectName(s) == object)
			return s;
	return -1;
}

// The demo's hand starts this far below its rest and parks this far below
// the last skull (0x45F504); it moves at most 5 px a tick (0x45EDA0).
static const float kHandDrop = 480.0f;
static const float kHandSpeed = 5.0f;

static Common::String skullFace(int skull, int state) {
	return Common::String::format("ANIM_SKULL%d", skull + 1) + (char)('A' + state);
}

void WizardsSkullRoom::reset() {
	// 0x42D8B0, after the base reset: the four rotations, the skulls, the
	// re-read and IntroDone (and the Skull_Slide clip, preloaded).
	for (int i = 0; i < 4; i++) {
		_state[i] = 0;
		_skull[i] = -1;
	}
	_introDone = false;
	_recheck = false;
	_handMode = 0;
	_handStep = 0;
	_turnCount = 0;
	_hand = -1;
	_exit = -1;
}

void WizardsSkullRoom::claimPlacement(const Common::String &object, Room::Claim &claim) {
	// 0x42DBF0: the four skulls are clickables (0x408DC0 with 0, -1: under
	// layer 0, at the depth priority= gives, -1 as they have none), each
	// started stopped on the face its saved rotation names (ANIM_SKULL{n} +
	// 'A' + state) and given that state (0x401780). The hand and the exit are
	// claimed and not built: the claim keeps the hand's position and the
	// exit's names, and the entry builds them.
	for (int i = 0; i < 4; i++) {
		if (object == Common::String::format("OBJ_SKULL%d", i + 1)) {
			claim.build = Room::Claim::kClickable;
			claim.depth = -1;
			claim.anim = skullFace(i, _state[i]);
			return;
		}
	}
	if (object == kSkullHand) {
		claim.build = Room::Claim::kSkip;
		_handPlacedX = claim.x;
		_handPlacedY = claim.y;
	} else if (object == kSkullExit) {
		claim.build = Room::Claim::kSkip;
		_exitAnim = claim.placedAnim;
	}
}

void WizardsSkullRoom::enter(const Common::String &from) {
	// 0x42D910, after the base entry (the toolbar hidden, 0x407CC0, is the
	// fork's toolbar list). The four skulls must be in the scene. The faces
	// are read again on the first tick that allows it (+0xF4).
	Room &room = *_engine.getRoom();
	RoomScript &script = *_engine.getScript();

	for (int i = 0; i < 4; i++)
		_skull[i] = findSprite(Common::String::format("OBJ_SKULL%d", i + 1));
	if (_skull[0] < 0 || _skull[1] < 0 || _skull[2] < 0 || _skull[3] < 0) {
		warning("4 Skulls must be placed in the skull room!");
		return;
	}
	// The claim's state (0x401780) wins over the one the save file's
	// Clickables section gave the clickable: the faces are Skull1..4.
	for (int i = 0; i < 4; i++) {
		script.setClickable(_skull[i], skullFace(i, _state[i]));
		room.startAnim(_skull[i], script.getClickableState(_skull[i]), 0, -1);
		int w, h;
		room.getSize(_skull[i], w, h);
		debugC(2, kDebugScript, "wizard's skull: skull %d at (%d, %d), %dx%d", i + 1, room.getX(_skull[i]), room.getY(_skull[i]), w, h);
	}
	_recheck = true;
	_hand = -1;
	_exit = -1;
	_handRelX = (float)(_handPlacedX - room.getOffsetX(_skull[0]));
	_handRelY = (float)(_handPlacedY - room.getOffsetY(_skull[0]));

	if (from != kMirrorRoom) {
		// The gang attempts the puzzle: the exit back to the mirror room is
		// built (0x401850, at the root, depth 0), and the first time the
		// wizard's 300D_ intro plays, input held.
		_engine.setGameFlag("SkullPuzzleAttempted", true);
		_handMode = 0;
		_exit = room.addExitSprite(-1, kSkullExit, _exitAnim, 0);
		if (!_introDone) {
			script.startScene(kIntro, true);
			_introDone = true;
			debugC(1, kDebugScript, "wizard's skull: the intro");
		}
		debugC(1, kDebugScript, "wizard's skull: an attempt (from %s), faces %d %d %d %d", from.c_str(), _state[0], _state[1],
		       _state[2], _state[3]);
		return;
	}

	// From the magic mirror room the wizard's hand demonstrates the
	// combination. The hand (0x4314C0: HANDLIFT, at the root, depth 1, mode 5,
	// its last step stopped) starts 480 px below its rest by skull 1; the four
	// skulls go back to face A, stopped; input is held and the cursor hidden;
	// the wizard's lines play.
	_engine.setGameFlag("SkullMovie", true);
	_handX = (float)room.getOffsetX(_skull[0]) + _handRelX;
	_handY = (float)room.getOffsetY(_skull[0]) + _handRelY + kHandDrop;
	_hand = room.addEngineSprite(-1, kSkullHand, kHandLift, 1, (int)_handX, (int)_handY, 0, "skull hand");
	room.setPlayer(_hand, 5, 0, 3);
	_handMode = 1;
	_handStep = 0;
	for (int i = 0; i < 4; i++) {
		room.startAnim(_skull[i], skullFace(i, 0), 0, -1);
		script.setClickable(_skull[i], skullFace(i, 0));
	}
	script.startScene(kDemo, true);
	debugC(1, kDebugScript, "wizard's skull: the hand demo (from %s), combination %d %d %d %d", from.c_str(),
	       _engine.getGameInt("SkullCombo0"), _engine.getGameInt("SkullCombo1"), _engine.getGameInt("SkullCombo2"),
	       _engine.getGameInt("SkullCombo3"));
}

void WizardsSkullRoom::roomLeft() {
	// 0x42DBD0, after the base leave: drop the skull-sprite handles. (The
	// fork drops the hand's and the exit's too: its sprite indices are the
	// room's.)
	for (int i = 0; i < 4; i++)
		_skull[i] = -1;
	_hand = -1;
	_exit = -1;
}

void WizardsSkullRoom::event(const Common::String &object, bool success) {
	// 0x42E060: a click on a skull (the first nine characters "OBJ_SKULL")
	// stops and plays Skull_Slide; any event has the faces read again. The
	// clickable has already moved on to its next face.
	(void)success;
	if (object.hasPrefix("OBJ_SKULL")) {
		_engine.getSound()->stopClip(kSlide);
		_engine.getSound()->play(kSlide);
		debugC(1, kDebugScript, "wizard's skull: %s slid", object.c_str());
	}
	_recheck = true;
}

void WizardsSkullRoom::tick() {
	// 0x42E100, after the base tick: the hand demo (0x42E3F0), then the
	// faces and the ways out (0x42E280).
	Room &room = *_engine.getRoom();
	RoomScript &script = *_engine.getScript();
	if (_skull[0] < 0 || _skull[1] < 0 || _skull[2] < 0 || _skull[3] < 0)
		return;

	// --- the wizard's hand (0x42E3F0) ---
	// To each skull the combination turns (SkullCombo{n} != 0), lowered on
	// it (HANDLIFT backwards), turning it that many times (HANDTURN, a click
	// queued on the skull each time, HANDRETURN between), lifted (HANDLIFT);
	// then 480 px below the last skull, lowered, and done.
	auto handIdle = [&]() { return room.getMode(_hand) == 0; };
	auto combo = [&](int i) { return _engine.getGameInt(Common::String::format("SkullCombo%d", i)); };
	switch (_handMode) {
	case 1: {
		_turnCount = 0;
		while (_handStep < 4 && combo(_handStep) == 0)
			_handStep++;
		const int at = _handStep < 4 ? _handStep : 3;
		const float tx = (float)room.getOffsetX(_skull[at]) + _handRelX;
		const float ty = (float)room.getOffsetY(_skull[at]) + _handRelY + (_handStep < 4 ? 0.0f : kHandDrop);
		float dx = tx - _handX, dy = ty - _handY;
		const float dist = sqrtf(dx * dx + dy * dy);
		if (dist > kHandSpeed) {
			dx = kHandSpeed / dist * dx;
			dy = kHandSpeed / dist * dy;
		}
		_handX += dx;
		_handY += dy;
		room.setOffset(_hand, (int)_handX, (int)_handY);
		if (dist == 0.0f) {
			room.startAnim(_hand, kHandLift, 4, -1);
			_handMode = 2;
			debugC(2, kDebugScript, "wizard's skull: the hand lowered at %s", _handStep < 4 ? Common::String::format("skull %d", _handStep + 1).c_str() : "its rest");
		}
		break;
	}
	case 2:
		if (_handStep == 4) {
			_handMode = 6;
			break;
		}
		if (handIdle()) {
			_turnCount = 0;
			room.startAnim(_hand, kHandTurn, 3, -1);
			_handMode = 3;
			script.queueClickable(_skull[_handStep]);
		}
		break;
	case 3:
		if (handIdle()) {
			_turnCount++;
			if (_turnCount == combo(_handStep)) {
				room.startAnim(_hand, kHandLift, 3, -1);
				_handMode = 5;
			} else {
				room.startAnim(_hand, kHandReturn, 3, -1);
				_handMode = 4;
			}
			debugC(2, kDebugScript, "wizard's skull: skull %d turned %d of %d", _handStep + 1, _turnCount, combo(_handStep));
		}
		break;
	case 4:
		if (handIdle()) {
			room.startAnim(_hand, kHandTurn, 3, -1);
			script.queueClickable(_skull[_handStep]);
			_handMode = 3;
		}
		break;
	case 5:
		if (handIdle()) {
			_handMode = 1;
			_handStep++;
		}
		break;
	default:
		break;
	}

	// --- the faces and the ways out (0x42E280) ---
	if (_handMode == 6) {
		// The demo is done: back to the magic mirror room (movie 31), asked
		// every tick until the room changes.
		_engine.requestRoom(kMirrorRoom, 31);
		return;
	}
	if (_handMode != 0 || !_recheck)
		return;
	for (int i = 0; i < 4; i++)
		if (room.getMode(_skull[i]) != 0)
			return;
	_recheck = false;
	for (int i = 0; i < 4; i++) {
		const Common::String st = script.getClickableState(_skull[i]);
		_state[i] = st.empty() ? 0 : (st.lastChar() - 'A');
	}
	if (_state[0] == combo(0) && _state[1] == combo(1) && _state[2] == combo(2) && _state[3] == combo(3)) {
		_engine.requestRoom(kBedroom, 6);
		_engine.setGameFlag("SkullPuzzle", true);
		debugC(1, kDebugScript, "wizard's skull: solved -> the wizard's bedroom");
	}
}

void WizardsSkullRoom::saveKeys(Common::INIFile &profile) {
	// 0x42E120, after the base keys: the four rotations and IntroDone.
	for (int i = 0; i < 4; i++)
		profile.setKey(Common::String::format("Skull%d", i + 1), kSkull, Common::String::format("%d", _state[i]));
	profile.setKey("IntroDone", kSkull, _introDone ? "Yes" : "No");
}

void WizardsSkullRoom::loadKeys(const Common::INIFile &profile) {
	// 0x42E1D0 -> 0x40C560/0x40C670: a missing key reads as its reset default.
	Common::String v;
	for (int i = 0; i < 4; i++)
		_state[i] = profile.getKey(Common::String::format("Skull%d", i + 1), kSkull, v) ? atoi(v.c_str()) : 0;
	_introDone = profile.getKey("IntroDone", kSkull, v) && v == "Yes";
}

// ---------------------------------------------------------------------------
// The wizard's library

const char *WizardsLibraryRoom::kRevealVoice = "Wizards_Library.300C_";
const char *WizardsLibraryRoom::kRevealBg = "BIG_HEAD_BG_SKULLS";
const char *WizardsLibraryRoom::kTaunt[2] = { "Wizards_Library.300C1_", "Wizards_Library.300C2_" };
const char *WizardsLibraryRoom::kShelfHint[3] = { "Wizards_Library.300F_", "Wizards_Library.300F1_", "Wizards_Library.300F2_" };
const char *WizardsLibraryRoom::kHotspot1 = "Wizards_Library.HOTSPOT1_";
const char *WizardsLibraryRoom::kHotspot3 = "Wizards_Library.HOTSPOT3_";
const char *WizardsLibraryRoom::kSkullRoom = "ROOM_Wizards_Skull";

void WizardsLibraryRoom::reset() {
	// 0x42D250, after the base reset: the shelf-hint cycle.
	_hint = 0;
}

void WizardsLibraryRoom::claimPlacement(const Common::String &object, Room::Claim &claim) {
	// 0x42D600: before the puzzle is solved the shelf is a requires object
	// (0x408C80), which the spell book is used on, and the way to the wizard's
	// bedroom is suppressed; once solved the shelf gives way to a settled
	// underlay sprite (layer 0, depth -1001) and the way on opens (the default
	// path builds it). WP-077 had the shelf a clickable, which takes no item:
	// the spell book could never be used on it (WP-102).
	const bool solved = _engine.getGameFlag("SkullPuzzle");
	if (object == kUnderlay) {
		claim.build = solved ? Room::Claim::kSprite : Room::Claim::kSkip;
		claim.layer = 0;
		claim.depth = -1001;
	} else if (object == kShelf) {
		claim.build = solved ? Room::Claim::kSkip : Room::Claim::kRequires;
	} else if (object == kToP24) {
		if (!solved)
			claim.build = Room::Claim::kSkip;
		// else the default path builds the exit to the wizard's bedroom.
	}
}

void WizardsLibraryRoom::enter(const Common::String &from) {
	// 0x42D580, after the base entry: back from the skull room with the puzzle
	// attempted but not solved, the wizard taunts (300C1_ or 300C2_, at random).
	if (from == kSkullRoom && !_engine.getGameFlag("SkullPuzzle") && _engine.getGameFlag("SkullPuzzleAttempted")) {
		const int which = _engine.getRandomNumber(1);
		_engine.getScript()->startScene(kTaunt[which], true);
		debugC(1, kDebugScript, "wizard's library: taunt %d", which);
	}
}

void WizardsLibraryRoom::revealOrEnterSkull(int movie) {
	// The first time (SkullMovie clear) the wizard's big head reveals the skull
	// combination (300C_ on BIG_HEAD_BG_SKULLS, returning to the library); after
	// that, straight to the skull room. @p movie is -1 for a plain goto.
	if (!_engine.getGameFlag("SkullMovie"))
		_engine.startBigHead(kRevealVoice, kRevealBg, kLibrary, movie);
	else
		_engine.requestRoom(kSkullRoom, movie);
}

void WizardsLibraryRoom::event(const Common::String &object, bool success) {
	// 0x42D270: the spell book used on the shelf reveals the combination (Big
	// Head the first time, else the skull room) and is spent; a plain click on
	// the shelf with the spell book already used routes there too, otherwise it
	// cycles the shelf's hint lines. The two hotspots give their lines.
	RoomScript &script = *_engine.getScript();
	if (object == kShelf) {
		if (success) {
			// The spell book used: reveal through movie 61, and spend the book.
			revealOrEnterSkull(61);
			_engine.getInventory()->removeItem(kSpellBook);
			debugC(1, kDebugScript, "wizard's library: the spell book reveals the combo");
			return;
		}
		if (used(_engine, kSpellBook)) {
			// Already used: route again, with no movie.
			revealOrEnterSkull(-1);
			return;
		}
		// No spell book yet: cycle the shelf's hint lines.
		script.startScene(kShelfHint[_hint], true);
		_hint = _hint == 2 ? 0 : _hint + 1;
		return;
	}
	if (object == kLibHotspot1)
		script.startScene(kHotspot1, true);
	else if (object == kLibHotspot3)
		script.startScene(kHotspot3, true);
}

// ---------------------------------------------------------------------------

RoomClass *createWizardsRoom(TerraglyphEngine &engine, const Common::String &room) {
	if (room == kSkull)
		return new WizardsSkullRoom(engine);
	if (room == kLibrary)
		return new WizardsLibraryRoom(engine);
	return nullptr;
}

} // End of namespace Terraglyph
