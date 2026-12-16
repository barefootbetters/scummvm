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

// The script-level check of Phantom's below-the-balcony and its door (WP-076)
// against an independent reference written from the trace. Showdown has neither
// room.

#include "common/debug.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/rooms/phantomknight/below_balcony.h"
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

static const char *buildName(Room::Claim::Build b) {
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

void TerraglyphEngine::checkBelowBalcony() {
	const char *const kBalcony = "ROOM_P27_Below_Balcony";
	const char *const kDoor = "ROOM_P27A_Below_Balcony_Door";

	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kBalcony;
	if (!found) {
		debugC(3, kDebugScript, "below balcony check: no below balcony");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	// sfx ships under its exact name; the numbered scene lines ship with a
	// speaker suffix, so they match by prefix (reading exactly would say
	// "found 0" of a name that is right — the WP-074 trap).
	auto has = [&](const char *name) { return _sound->findClip(name) != nullptr ? 1 : 0; };
	auto pfx = [&](const char *name) { return _sound->hasClipPrefix(name) ? 1 : 0; };

	auto claimOf = [&](RoomClass *rc, const char *object) {
		Room::Claim claim;
		rc->claimPlacement(object, claim);
		return claim;
	};

	// The classes the factory builds.
	{
		RoomClass *a = createRoomClass(*this, kBalcony);
		RoomClass *b = createRoomClass(*this, kDoor);
		debugC(3, kDebugScript, "below balcony check classes: Below_Balcony %s, Door %s",
		       dynamic_cast<BelowBalconyRoom *>(a) ? "balcony" : a ? "other" : "-",
		       dynamic_cast<BelowBalconyDoorRoom *>(b) ? "door" : b ? "other" : "-");
		delete a;
		delete b;
	}

	// -----------------------------------------------------------------------
	// Below the balcony.
	{
		RoomClass *rc = createRoomClass(*this, kBalcony);
		debugC(3, kDebugScript, "below balcony check Below_Balcony clips: vine %s %d; reveal %s %d; wrong-tool %s %d; ball-line %s %d; ball-sfx %s %d",
		       BelowBalconyRoom::kVineLine, pfx(BelowBalconyRoom::kVineLine), BelowBalconyRoom::kVineReveal, pfx(BelowBalconyRoom::kVineReveal),
		       BelowBalconyRoom::kWrongTool, pfx(BelowBalconyRoom::kWrongTool), BelowBalconyRoom::kBallLine, pfx(BelowBalconyRoom::kBallLine),
		       BelowBalconyRoom::kBallSfx, has(BelowBalconyRoom::kBallSfx));

		newGameForCheck();
		const Room::Claim overlayFresh = claimOf(rc, "OBJ_P27_BELOW_BALCONY_OVERLAY");
		const Room::Claim p26Fresh = claimOf(rc, "OBJ_P27_TO_P26");
		const Room::Claim ball = claimOf(rc, "OBJ_P27_BELOW_BALCONY_BALL");
		_inventory->addItem("OBJ_INV_SHARP_SHEARS", "ANIM_TOOLBARSHARP_SHEARS", "ANIM_CURSORSHARP_SHEARS");
		_inventory->removeItem("OBJ_INV_SHARP_SHEARS"); // used: in the history, out of the slots
		const Room::Claim overlayCut = claimOf(rc, "OBJ_P27_BELOW_BALCONY_OVERLAY");
		const Room::Claim p26Cut = claimOf(rc, "OBJ_P27_TO_P26");
		debugC(3, kDebugScript, "below balcony check Below_Balcony claims: OVERLAY fresh %s shears-used %s; TO_P26 fresh %s shears-used %s; BALL %s (layer %d, depth %d, hidden %d)",
		       buildName(overlayFresh.build), buildName(overlayCut.build), buildName(p26Fresh.build), buildName(p26Cut.build), buildName(ball.build),
		       ball.layer, ball.depth, ball.hidden ? 1 : 0);

		// The room's own save keys round-trip, and their reset defaults.
		BelowBalconyRoom *bb = dynamic_cast<BelowBalconyRoom *>(rc);
		Common::INIFile saved;
		saved.setKey("ShowBall", kBalcony, "Yes");
		saved.setKey("VineClicks", kBalcony, "3");
		saved.setKey("PlayBallScene", kBalcony, "No");
		bb->loadKeys(saved);
		const bool showRead = bb->showBallPending();
		const int vineRead = bb->getVineClicks();
		const bool playRead = bb->playBallScene();
		bb->reset();
		Common::INIFile none;
		bb->loadKeys(none); // missing keys read as the reset defaults
		debugC(3, kDebugScript, "below balcony check Below_Balcony state: ShowBall read %d reset %d; VineClicks read %d reset %d; PlayBallScene read %d reset %d",
		       showRead ? 1 : 0, bb->showBallPending() ? 1 : 0, vineRead, bb->getVineClicks(), playRead ? 1 : 0, bb->playBallScene() ? 1 : 0);
		delete rc;
	}

	// -----------------------------------------------------------------------
	// Below the balcony's door.
	{
		RoomClass *rc = createRoomClass(*this, kDoor);

		newGameForCheck();
		const Room::Claim blueFresh = claimOf(rc, "OBJ_INV_BALL_BLUE");
		const Room::Claim jesterFresh = claimOf(rc, "OBJ_JESTER");
		setGameFlag("BlueBallFound", true);
		const Room::Claim blueFound = claimOf(rc, "OBJ_INV_BALL_BLUE");
		const Room::Claim jesterFound = claimOf(rc, "OBJ_JESTER");
		debugC(3, kDebugScript, "below balcony check Door claims: BALL_BLUE fresh %s found %s; JESTER fresh %s found %s",
		       buildName(blueFresh.build), buildName(blueFound.build), buildName(jesterFresh.build), buildName(jesterFound.build));
		debugC(3, kDebugScript, "below balcony check Door movies: blue first %d again %d; return gallery %d other %d; exit %s",
		       (int)BelowBalconyDoorRoom::kMovieBlueFirst, (int)BelowBalconyDoorRoom::kMovieBlueAgain,
		       (int)BelowBalconyDoorRoom::kMovieReturnGallery, (int)BelowBalconyDoorRoom::kMovieReturnOther, BelowBalconyDoorRoom::kGallery);
		delete rc;
	}

	// -----------------------------------------------------------------------
	// Played through the engine's mouse and tick (WP-099).
	{
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto until = [&](int limit) {
			for (int t = 0; t < limit; t++)
				if (tick1())
					return Common::String::format("%s movie %d", next.c_str(), movie);
			return Common::String("-");
		};
		auto balcony = [&]() { return dynamic_cast<BelowBalconyRoom *>(getRoomClass(kBalcony)); };
		auto findObj = [&](const char *object) {
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == object)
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
		auto clickOn = [&](int sprite) {
			const Common::Point p = pointOn(sprite);
			if (p.x < 0)
				return false;
			handleMouse(false, p);
			handleMouse(true, p);
			return true;
		};
		auto fresh = [&](const char *room) {
			newGameForCheck();
			_sound->stop();
			_mouseDown = false;
			RoomClass *rc = getRoomClass(room);
			if (rc)
				rc->reset();
			showRoom(room);
			_script->skip();
		};
		// The scene a click starts, then skipped to its end.
		auto sceneAfter = [&](int sprite) {
			if (!clickOn(sprite))
				return Common::String("not hit");
			for (int t = 0; t < 3 && _script->getScene().empty(); t++)
				tick1();
			const Common::String s = _script->getScene();
			_script->skip();
			tick1();
			return s.empty() ? Common::String("-") : s;
		};

		// The ball's reveal.
		fresh(kBalcony);
		BelowBalconyRoom *b = balcony();
		Room &room = *_currentRoom;
		const int ball = b->getBall(), vines = b->getOverlay();
		Common::String out = Common::String::format("entry: ball hidden %d mode %d step %u; vines requires %d; way to P26 %d",
		                                            ball >= 0 && room.isHidden(ball) ? 1 : 0, ball >= 0 ? room.getMode(ball) : -1,
		                                            ball >= 0 ? room.getStep(ball) : 0, vines >= 0 && room.isRequiresObject(vines) ? 1 : 0,
		                                            findObj("OBJ_P27_TO_P26") >= 0 ? 1 : 0);
		const Common::String first = sceneAfter(vines);
		out += Common::String::format("; 1st %s, clicks %d", first.c_str(), b->getVineClicks());
		clickOn(vines);
		for (int t = 0; t < 3 && _script->getScene().empty(); t++)
			tick1();
		out += Common::String::format("; 2nd %s, clicks %d", _script->getScene().c_str(), b->getVineClicks());
		_script->skip();
		tick1(); // the scene's end: ShowBall
		tick1(); // the reveal
		out += Common::String::format("; then ball hidden %d mode %d step %u, sfx %d, busy %d, cursor hidden %d, ShowBall %d",
		                              room.isHidden(ball) ? 1 : 0, room.getMode(ball), room.getStep(ball),
		                              _sound->isClipPlaying(BelowBalconyRoom::kBallSfx) ? 1 : 0, b->isBusy() ? 1 : 0,
		                              b->hidesCursor() ? 1 : 0, b->showBallPending() ? 1 : 0);
		int played = -1;
		for (int t = 1; t <= 400 && played < 0; t++) {
			tick1();
			if (!b->isBusy())
				played = t;
		}
		out += Common::String::format("; played after %d ticks: busy %d, cursor hidden %d, scene %s, PlayBallScene %d", played,
		                              b->isBusy() ? 1 : 0, b->hidesCursor() ? 1 : 0, _script->getScene().c_str(), b->playBallScene() ? 1 : 0);
		_script->skip();
		tick1();
		out += Common::String::format("; 3rd %s", sceneAfter(vines).c_str());
		debugC(3, kDebugScript, "below balcony check play reveal: %s", out.c_str());

		// The blue ball seen: no reveal.
		fresh(kBalcony);
		setGameFlag("BlueBallSeen", true);
		b = balcony();
		sceneAfter(b->getOverlay());
		const Common::String seen = sceneAfter(b->getOverlay());
		debugC(3, kDebugScript, "below balcony check play seen: 2nd %s, ShowBall %d", seen.c_str(), b->showBallPending() ? 1 : 0);

		// The shears.
		fresh(kBalcony);
		b = balcony();
		Common::String required;
		_objectIni.getKey("requiredanim", "OBJ_P27_BELOW_BALCONY_OVERLAY", required);
		_inventory->addItem("OBJ_INV_RUSTY_SHEARS", "ANIM_TOOLBARRUSTY_SHEARS", BelowBalconyRoom::kRustyCursor);
		_inventory->setCursor(BelowBalconyRoom::kRustyCursor);
		clickOn(b->getOverlay());
		for (int t = 0; t < 3 && _script->getScene().empty(); t++)
			tick1();
		out = Common::String::format("rusty: cursor %s, scene %s", _inventory->getCursor().c_str(), _script->getScene().c_str());
		_script->skip();
		tick1();
		_inventory->addItem("OBJ_INV_SHARP_SHEARS", "ANIM_TOOLBARSHARP_SHEARS", required);
		_inventory->setCursor(required);
		clickOn(b->getOverlay());
		const Common::String cut = until(5);
		int inSlot = 0;
		for (uint i = 0; i < Inventory::kSlotCount; i++)
			inSlot += _inventory->getSlot(i) == "OBJ_INV_SHARP_SHEARS" ? 1 : 0;
		out += Common::String::format("; sharp (%s): %s, in a slot %d, held %d, cursor %s", required.c_str(), cut.c_str(), inSlot,
		                              _inventory->hasItem("OBJ_INV_SHARP_SHEARS") ? 1 : 0, _inventory->getCursor().c_str());
		showRoom(kBalcony);
		out += Common::String::format("; again: vines %d, way to P26 %d", findObj("OBJ_P27_BELOW_BALCONY_OVERLAY") >= 0 ? 1 : 0,
		                              findObj("OBJ_P27_TO_P26") >= 0 ? 1 : 0);
		debugC(3, kDebugScript, "below balcony check play shears: %s", out.c_str());

		// The door: the blue ball, the movies, the Jester.
		auto door = [&](bool yellow, bool bottleUsed) {
			fresh(kDoor);
			if (yellow)
				setGameFlag("YellowBallFound", true);
			if (bottleUsed) {
				_inventory->addItem("OBJ_INV_BOTTLE_FULL");
				_inventory->removeItem("OBJ_INV_BOTTLE_FULL");
			}
			Common::String o = Common::String::format("ball %d, Jester %d", findObj("OBJ_INV_BALL_BLUE") >= 0 ? 1 : 0,
			                                          _script->getCharacter("JESTER") ? 1 : 0);
			const int blue = findObj("OBJ_INV_BALL_BLUE");
			if (blue < 0 || !clickOn(blue))
				return o + "; the ball not clicked";
			const Common::String movieTo = until(300); // before the flag is read
			o += Common::String::format("; clicked -> %s, BlueBallFound %d", movieTo.c_str(), getGameFlag("BlueBallFound") ? 1 : 0);
			for (int k = 0; k < 2 && next == kDoor; k++) {
				showRoom(kDoor);
				const Common::String to = until(3);
				if (to == "-")
					break;
				o += Common::String::format("; entered again -> %s", to.c_str());
			}
			Character *jester = _script->getCharacter("JESTER");
			o += Common::String::format("; entered again: Jester %d %s, BlueBallTaken %d, BlueBallSeen %d, ball %d", jester ? 1 : 0,
			                            jester && jester->getSprite() >= 0 ? _currentRoom->getAnim(jester->getSprite()).c_str() : "-",
			                            getGameFlag("BlueBallTaken") ? 1 : 0, getGameFlag("BlueBallSeen") ? 1 : 0,
			                            findObj("OBJ_INV_BALL_BLUE") >= 0 ? 1 : 0);
			return o;
		};
		debugC(3, kDebugScript, "below balcony check play door: %s", door(false, false).c_str());
		debugC(3, kDebugScript, "below balcony check play door yellow: %s", door(true, false).c_str());
		debugC(3, kDebugScript, "below balcony check play door bottle used: %s", door(false, true).c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
