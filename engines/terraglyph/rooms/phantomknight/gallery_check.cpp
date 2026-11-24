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

// The script-level check of Phantom's royal gallery and magic mirror room
// (WP-072), against an independent reference written from the trace.

#include "common/debug.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/rooms/phantomknight/gallery.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkGallery() {
	const char *const kGallery = "ROOM_P07_Royal_Gallery";
	const char *const kMirrorRoom = "ROOM_P08_Magic_Mirror_Room";
	const char *const kMirror = "OBJ_P07_ROYAL_GALLERY_MIRROR";
	const char *const kToP08 = "OBJ_P07_TO_P08";
	const char *const kInvMirror = "OBJ_INV_MIRROR";
	const char *const kBallRed = "OBJ_INV_BALL_RED";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kGallery;
	if (!found) {
		debugC(3, kDebugScript, "gallery check: no gallery");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto find = [&](const char *name) {
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == name)
				return (int)s;
		}
		return -1;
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
	auto story = [&](int level) {
		newGameForCheck();
		setGameString("Whodunit", "JESTER");
		setDifficulty(level);
		_sound->stop();
	};
	auto settle = [&]() {
		for (int t = 0; t < 3000 && (!_script->isOpeningDone() || _script->isScenePlaying() || _script->isBusy()); t++) {
			if (_script->isScenePlaying())
				_script->skip();
			tick1();
		}
	};
	auto quietScene = [&]() {
		for (int t = 0; t < 2000 && _script->isScenePlaying(); t++) {
			_script->skip();
			tick1();
		}
	};

	// The classes.
	{
		RoomClass *a = createRoomClass(*this, kGallery);
		RoomClass *b = createRoomClass(*this, kMirrorRoom);
		debugC(3, kDebugScript, "gallery check classes: Royal Gallery %s; Magic Mirror Room %s",
		       dynamic_cast<RoyalGalleryRoom *>(a) ? "royal gallery" : "-", dynamic_cast<MagicMirrorRoom *>(b) ? "magic mirror room" : "-");
		delete a;
		delete b;
	}

	// The walk-ins, and the snacks the way on needs by level.
	{
		Common::String out;
		story(0);
		showRoom("ROOM_P12_Dining_Room");
		showRoom(kGallery);
		out += Common::String::format("from P12_Dining_Room %s", walker().c_str());
		story(0);
		showRoom(kMirrorRoom);
		showRoom(kGallery);
		out += Common::String::format("; from P08_Magic_Mirror_Room %s", walker().c_str());
		out += "; snacks needed by level";
		for (int l = 0; l < 3; l++) {
			story(l);
			showRoom(kGallery);
			out += Common::String::format(" %u", _script->getSnacksNeeded());
		}
		debugC(3, kDebugScript, "gallery check enter: %s", out.c_str());
	}

	// The mirror: bare it is stopped and the way on hidden; clicked it cycles
	// its lines; the found mirror used on it, Shaggy hangs it, it loops, the
	// way on opens, a line by level and the snack box; placed, it is hung on
	// return.
	{
		Common::String out;
		story(0);
		showRoom(kGallery);
		settle();
		int m = find(kMirror), ex = find(kToP08);
		out += Common::String::format("bare, mode %d step %u, the way out hidden %d", _currentRoom->getMode(m), _currentRoom->getStep(m), ex >= 0 && _currentRoom->isHidden(ex) ? 1 : 0);
		out += "; clicked:";
		for (int k = 0; k < 3; k++) {
			_script->sendEvent(kMirror, false);
			out += Common::String::format(" '%s'", _script->getScene().c_str());
			quietScene();
		}

		story(0);
		_inventory->addItem(kInvMirror);
		showRoom(kGallery);
		settle();
		m = find(kMirror);
		ex = find(kToP08);
		out += Common::String::format("; in the toolbar: placed %d", RoyalGalleryRoom::isMirrorPlaced(*this) ? 1 : 0);
		_script->sendEvent(kMirror, true);
		bool puts = false, sound = false, flash = false;
		Common::String line;
		for (int t = 0; t < 4000; t++) {
			Character *shaggy = _script->getCharacter("SHAGGY");
			if (shaggy && _currentRoom->getAnim(shaggy->getSprite()).contains("PUT_MIRROR"))
				puts = true;
			if (_sound->isClipPlaying("Royal_Gallery.Shaggy_Puts_Mirror"))
				sound = true;
			if (_script->getScene().hasPrefix("Royal_Gallery.210B"))
				line = _script->getScene();
			if (_inventory->isSnackFlashing())
				flash = true;
			if (m >= 0 && _currentRoom->getMode(m) == 1 && ex >= 0 && !_currentRoom->isHidden(ex) && !_script->isScenePlaying())
				break;
			if (_script->isScenePlaying())
				_script->skip();
			tick1();
		}
		out += Common::String::format("; hung: Shaggy_Puts_Mirror %d (%d), looping %d, the way out hidden %d, '%s', the snack box %d", sound ? 1 : 0, puts ? 1 : 0,
		                              m >= 0 && _currentRoom->getMode(m) == 1 ? 1 : 0, ex >= 0 && _currentRoom->isHidden(ex) ? 1 : 0, line.c_str(), flash ? 1 : 0);

		showRoom(kGallery);
		m = find(kMirror);
		ex = find(kToP08);
		out += Common::String::format("; on return: placed %d, looping %d, the way out hidden %d", RoyalGalleryRoom::isMirrorPlaced(*this) ? 1 : 0,
		                              m >= 0 && _currentRoom->getMode(m) == 1 ? 1 : 0, ex >= 0 && _currentRoom->isHidden(ex) ? 1 : 0);
		debugC(3, kDebugScript, "gallery check mirror: %s", out.c_str());
	}

	// The red ball shown to the Jester: found, and the gallery re-entered.
	{
		story(0);
		showRoom(kGallery);
		settle();
		_requestedRoom.clear();
		_requestedMovie = -1;
		_script->sendEvent(kBallRed, true);
		debugC(3, kDebugScript, "gallery check ball: RedBallFound %d, to %s movie %d", getGameFlag("RedBallFound") ? 1 : 0,
		       _requestedRoom.empty() ? "-" : _requestedRoom.c_str(), _requestedMovie);
	}

	// The way to the magic mirror room, snack-gated by level.
	{
		Common::String out = "to P08 with none:";
		for (int l = 0; l < 3; l++) {
			story(l);
			showRoom(kGallery);
			settle();
			RoomClass *gallery = getRoomClass(kGallery);
			const bool blocked = gallery->leaveBy(kToP08);
			out += Common::String::format(" '%s' held %d snack box %d blocked %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0,
			                              _inventory->isSnackFlashing() ? 1 : 0, blocked ? 1 : 0);
			quietScene();
		}
		story(2);
		showRoom(kGallery);
		settle();
		_script->getMemory(kGallery).snacksGiven = 4;
		out += Common::String::format("; with enough: blocked %d", getRoomClass(kGallery)->leaveBy(kToP08) ? 1 : 0);
		debugC(3, kDebugScript, "gallery check gate: %s", out.c_str());
	}

	// The magic mirror room: its hum, its hotspots, its placements.
	{
		Common::String out;
		story(0);
		showRoom(kMirrorRoom);
		out += Common::String::format("enter Magic_Mirror_Room.Mirror %d", _sound->isClipPlaying("Magic_Mirror_Room.Mirror") ? 1 : 0);
		settle();
		out += "; HOTSPOT2";
		for (int k = 0; k < 2; k++) {
			_script->sendEvent("OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT2", false);
			out += Common::String::format(" '%s'", _script->getScene().c_str());
			quietScene();
		}
		_script->sendEvent("OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT3", false);
		out += Common::String::format("; HOTSPOT3 '%s' held %d", _script->getScene().c_str(), _script->isBusy() ? 1 : 0);
		quietScene();
		out += "; HOTSPOT4";
		for (int k = 0; k < 3; k++) {
			_script->sendEvent("OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT4", false);
			out += Common::String::format(" '%s'", _script->getScene().c_str());
			quietScene();
		}
		auto kind = [&](int s) {
			if (s < 0)
				return Common::String("none");
			return Common::String::format("depth %d hidden %d", _currentRoom->getDepth(s), _currentRoom->isHidden(s) ? 1 : 0);
		};
		out += Common::String::format("; HOTSPOT5 %s, the skull %s, CAM1 %s", kind(find("OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT5")).c_str(),
		                              kind(find("OBJ_P08_TO_WIZARDS_SKULL")).c_str(), kind(find("OBJ_P08_MAGIC_MIRROR_CAM1")).c_str());
		debugC(3, kDebugScript, "gallery check mirror room: %s", out.c_str());
	}

	// -----------------------------------------------------------------------
	// Both rooms played through the engine's mouse and tick (WP-110).
	{
		auto shown = [&](const char *name) {
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == name && !_currentRoom->isHidden(s))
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
		auto clickAt = [&](const Common::Point &p) {
			handleMouse(false, p);
			handleMouse(true, p);
		};
		auto clickOn = [&](const char *name) {
			const int sprite = shown(name);
			const Common::Point p = sprite >= 0 ? pointOn(sprite) : Common::Point(-1, -1);
			if (p.x < 0)
				return false;
			clickAt(p);
			return true;
		};
		auto gallery = [&]() { return dynamic_cast<RoyalGalleryRoom *>(getRoomClass(kGallery)); };
		auto mirrorRoom = [&]() { return dynamic_cast<MagicMirrorRoom *>(getRoomClass(kMirrorRoom)); };
		auto game = [&]() {
			newGameForCheck();
			gallery()->reset();
			mirrorRoom()->reset();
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
		auto until = [&](int limit) {
			for (int t = 0; t < limit; t++) {
				if (tick1())
					return Common::String::format("%s movie %d", next.c_str(), movie);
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
		auto jester = [&]() { return _script->getCharacter("JESTER"); };
		auto hit = [&](int s) { return s >= 0 ? _currentRoom->getHitType(s) : -1; };
		auto inSlot = [&](const char *item) {
			int n = 0;
			for (uint i = 0; i < Inventory::kSlotCount; i++)
				n += _inventory->getSlot(i) == item ? 1 : 0;
			return n;
		};
		const char *const kDining = "ROOM_P12_Dining_Room";

		// The entry, fresh, the Jester not met.
		game();
		visit(kDining, kGallery);
		int m = shown(kMirror);
		Common::String out = Common::String::format("opening %s; red ball %d; Jester present %d; mirror requires %d depth %d hit %d step %d mode %d; "
		                                            "TO_P08 hidden %d",
		                                            _script->getOpening().c_str(), shown(kBallRed) >= 0 ? 1 : 0, jester() ? 1 : 0,
		                                            m >= 0 && _currentRoom->isRequiresObject(m) ? 1 : 0, m >= 0 ? _currentRoom->getDepth(m) : 0, hit(m),
		                                            m >= 0 ? _currentRoom->getStep(m) : -1, m >= 0 ? _currentRoom->getMode(m) : -1,
		                                            find(kToP08) >= 0 && _currentRoom->isHidden(find(kToP08)) ? 1 : 0);
		debugC(3, kDebugScript, "gallery check play entry: %s", out.c_str());

		// The Jester met: the red ball, clicked, its movie, and his take.
		game();
		_inventory->meetSuspect("JESTER");
		visit(kDining, kGallery);
		out = Common::String::format("red ball %d; Jester present %d", shown(kBallRed) >= 0 ? 1 : 0, jester() ? 1 : 0);
		pastOpening();
		clickOn(kBallRed);
		Common::String to = until(20);
		out += Common::String::format("; clicked -> %s, RedBallFound %d", to.c_str(), getGameFlag("RedBallFound") ? 1 : 0);
		showRoom(kGallery);
		Common::String takes;
		if (jester() && _currentRoom->getAnim(jester()->getSprite()).contains("TAKES"))
			takes = _currentRoom->getAnim(jester()->getSprite());
		for (int t = 0; t < 1500 && !getGameFlag("RedBallTaken"); t++) {
			tick1();
			if (takes.empty() && jester() && _currentRoom->getAnim(jester()->getSprite()).contains("TAKES"))
				takes = _currentRoom->getAnim(jester()->getSprite());
			if (_script->isScenePlaying())
				_script->skip();
		}
		out += Common::String::format("; entered again: ball %d, Jester present %d, %s, RedBallTaken %d", shown(kBallRed) >= 0 ? 1 : 0,
		                              jester() ? 1 : 0, takes.empty() ? "no take" : takes.c_str(), getGameFlag("RedBallTaken") ? 1 : 0);
		debugC(3, kDebugScript, "gallery check play red ball: %s", out.c_str());

		// The bare mirror clicked: its three lines in turn.
		game();
		visit(kDining, kGallery);
		pastOpening();
		out.clear();
		for (int k = 0; k < 4; k++) {
			for (int t = 0; t < 300 && _script->isBusy(); t++)
				tick1();
			// It plays a step after a click; let it come to rest first.
			for (int t = 0; t < 300 && shown(kMirror) >= 0 && _currentRoom->getStep(shown(kMirror)) != 0; t++)
				tick1();
			clickOn(kMirror);
			out += (k ? " " : "") + lineAfterClick();
			_script->skip();
		}
		debugC(3, kDebugScript, "gallery check play mirror clicks: %s", out.c_str());

		// The found mirror used on it: Shaggy hangs it, 210B_, and the snack
		// box flashes once that is over.
		game();
		_inventory->addItem(kInvMirror);
		visit(kDining, kGallery);
		pastOpening();
		m = shown(kMirror);
		const Common::Point mirrorAt = pointOn(m);
		_inventory->setCursor("ANIM_CURSORHAND_MIRROR");
		clickAt(mirrorAt);
		tick1();
		RoyalGalleryRoom *g = gallery();
		out = Common::String::format("the next tick: mirror in a slot %d held %d, cursor %s, busy %d, cursor hidden %d", inSlot(kInvMirror),
		                             _inventory->hasItem(kInvMirror) ? 1 : 0, _inventory->getCursor().c_str(), g->isBusy() ? 1 : 0,
		                             g->hidesCursor() ? 1 : 0);
		int hung = -1, lineEnd = -1, flash = -1;
		bool putSound = false;
		Character *shaggy = _script->getCharacter("SHAGGY");
		Common::String shaggyAnim;
		for (int t = 1; t <= 3000 && (flash < 0 || lineEnd < 0); t++) {
			tick1();
			putSound = putSound || _sound->isClipPlaying("Royal_Gallery.Shaggy_Puts_Mirror");
			if (shaggyAnim.empty() && shaggy && _currentRoom->getAnim(shaggy->getSprite()).contains("PUT_MIRROR"))
				shaggyAnim = Common::String::format("%s at tick %d", _currentRoom->getAnim(shaggy->getSprite()).c_str(), t);
			if (hung < 0 && _script->getScene() == "Royal_Gallery.210B_") {
				hung = t;
				out += Common::String::format("; Shaggy %s; hung at tick %d (Shaggy's sound %d): mirror mode %d hit %d, TO_P08 hidden %d, "
				                              "busy %d, flash %d",
				                              shaggyAnim.empty() ? "no put" : shaggyAnim.c_str(), t, putSound ? 1 : 0, _currentRoom->getMode(m),
				                              hit(m), _currentRoom->isHidden(find(kToP08)) ? 1 : 0, g->isBusy() ? 1 : 0,
				                              _inventory->isSnackFlashing() ? 1 : 0);
				// A line runs on the clock; skip it to its end.
				for (int k = 0; k < 20 && _script->getScene() == "Royal_Gallery.210B_"; k++) {
					tick1();
					flash = flash < 0 && _inventory->isSnackFlashing() ? -2 : flash; // a flash while it still plays
				}
				_script->skip();
			}
			if (hung > 0 && lineEnd < 0 && _script->getScene() != "Royal_Gallery.210B_")
				lineEnd = t;
			if (flash == -1 && _inventory->isSnackFlashing())
				flash = t;
		}
		out += Common::String::format("; 210B_ skipped, over at tick %d; the flash %s", lineEnd,
		                              flash == -2 ? "while it played" : (flash < 0 ? "never" : Common::String::format("at tick %d", flash).c_str()));
		debugC(3, kDebugScript, "gallery check play mirror hung: %s", out.c_str());

		// The hung mirror clicked where it was: nothing hit there is the mirror.
		for (int t = 0; t < 300 && _script->isBusy(); t++)
			tick1();
		const int under = _currentRoom->hitTest(mirrorAt.x, mirrorAt.y);
		clickAt(mirrorAt);
		out = Common::String::format("under the old point %s; -> %s", under < 0 ? "nothing" : _currentRoom->getObjectName(under).c_str(),
		                             lineAfterClick().c_str());
		_script->skip();
		debugC(3, kDebugScript, "gallery check play hung mirror clicked: %s", out.c_str());

		// The way on, with too few snacks given and then with enough.
		for (int t = 0; t < 300 && _script->isBusy(); t++)
			tick1();
		clickOn(kToP08);
		for (int t = 0; t < 3 && _script->getScene().empty(); t++)
			tick1();
		out = Common::String::format("0 given: %s, flash %d", _script->getScene().empty() ? "none" : _script->getScene().c_str(),
		                             _inventory->isSnackFlashing() ? 1 : 0);
		to = until(30);
		out += Common::String::format(", then %s", to.c_str());
		_script->getMemory(kGallery).snacksGiven = 2;
		for (int t = 0; t < 300 && _script->isBusy(); t++)
			tick1();
		clickOn(kToP08);
		to = until(1500);
		out += Common::String::format("; 2 given: -> %s", to.c_str());
		debugC(3, kDebugScript, "gallery check play way on: %s", out.c_str());

		// The magic mirror room.
		game();
		visit(kGallery, kMirrorRoom);
		out = Common::String::format("opening %s; HOTSPOT5 hit %d, the skull hit %d; mirror hum %d", _script->getOpening().c_str(),
		                             hit(find("OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT5")), hit(find("OBJ_P08_TO_WIZARDS_SKULL")),
		                             _sound->isClipPlaying("Magic_Mirror_Room.Mirror") ? 1 : 0);
		debugC(3, kDebugScript, "gallery check play mirror room entry: %s", out.c_str());
		pastOpening();
		out.clear();
		static const char *const kSpots[] = { "OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT2", "OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT3",
		                                      "OBJ_P08_MAGIC_MIRROR_ROOM_HOTSPOT4" };
		static const int kTimes[] = { 3, 1, 4 };
		for (int h = 0; h < 3; h++) {
			out += Common::String::format("%sHOTSPOT%d", h ? "; " : "", h + 2);
			for (int k = 0; k < kTimes[h]; k++) {
				for (int t = 0; t < 300 && (_script->isBusy() || _script->isScenePlaying()); t++) {
					tick1();
					if (_script->isScenePlaying())
						_script->skip();
				}
				const int s = shown(kSpots[h]);
				for (int t = 0; t < 200 && s >= 0 && _script->isClickablePlaying(s); t++)
					tick1();
				clickOn(kSpots[h]);
				const Common::String line = lineAfterClick();
				out += Common::String::format(" %s%s", line.c_str(), _script->isBusy() ? " (held)" : "");
				_script->skip();
			}
		}
		debugC(3, kDebugScript, "gallery check play mirror room hotspots: %s", out.c_str());
		out.clear();
		static const char *const kCams[] = { "OBJ_P08_MAGIC_MIRROR_CAM1", "OBJ_P08_MAGIC_MIRROR_CAM4" };
		for (int k = 0; k < 2; k++) {
			game();
			visit(kGallery, kMirrorRoom);
			pastOpening();
			clickOn(kCams[k]);
			to = until(1500);
			out += Common::String::format("%s%s -> %s", k ? "; " : "", kCams[k], to.c_str());
		}
		debugC(3, kDebugScript, "gallery check play mirror room cams: %s", out.c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
