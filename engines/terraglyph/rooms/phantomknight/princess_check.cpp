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

// The script-level check of Phantom's Princess's bedroom and Mermaid's cavern
// (WP-078) against an independent reference written from the trace. Showdown has
// neither room.

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "graphics/surface.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/character.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/rooms/phantomknight/princess.h"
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

void TerraglyphEngine::checkPrincess() {
	const char *const kBedroom = "ROOM_P29_Princess_Bedroom";
	const char *const kCavern = "ROOM_P21_Mermaids_Cavern";

	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kBedroom;
	if (!found) {
		debugC(3, kDebugScript, "princess check: no princess bedroom");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	// The named scene lines ship with a speaker suffix, so they match by prefix
	// (reading exactly would say "found 0" of a name that is right — the WP-074
	// trap). The spell book's toolbar/cursor ids are animations, not clips, so
	// the live draw verifies them, not the sound index.
	auto pfx = [&](const char *name) { return _sound->hasClipPrefix(name) ? 1 : 0; };

	auto claimOf = [&](RoomClass *rc, const char *object) {
		Room::Claim claim;
		rc->claimPlacement(object, claim);
		return claim;
	};

	// The classes the factory builds, and which room echoes.
	{
		RoomClass *a = createRoomClass(*this, kBedroom);
		RoomClass *b = createRoomClass(*this, kCavern);
		debugC(3, kDebugScript, "princess check classes: Princess_Bedroom %s echo %d; Mermaids_Cavern %s echo %d",
		       dynamic_cast<PrincessBedroomRoom *>(a) ? "bedroom" : a ? "other" : "-", a && a->isEcho() ? 1 : 0,
		       dynamic_cast<MermaidsCavernRoom *>(b) ? "cavern" : b ? "other" : "-", b && b->isEcho() ? 1 : 0);
		delete a;
		delete b;
	}

	// -----------------------------------------------------------------------
	// The Princess's bedroom.
	{
		RoomClass *rc = createRoomClass(*this, kBedroom);
		debugC(3, kDebugScript, "princess check Princess_Bedroom clips: opening %s %d; hotspot %s %d; book-got %s %d; take %s %d (toolbar/cursor anims ANIM_TOOLBARSPELL_BOOK / ANIM_CURSORSPELL_BOOK drawn, not clips)",
		       "Princess_Bedroom.280_", pfx("Princess_Bedroom.280_"),
		       PrincessBedroomRoom::kHotspotLine, pfx(PrincessBedroomRoom::kHotspotLine),
		       PrincessBedroomRoom::kBookGot, pfx(PrincessBedroomRoom::kBookGot),
		       PrincessBedroomRoom::kTakeScene, pfx(PrincessBedroomRoom::kTakeScene));

		newGameForCheck();
		const Room::Claim hotspot = claimOf(rc, "OBJ_P29_PRINCESS_BEDROOM_HOTSPOT1");
		const Room::Claim bookFresh = claimOf(rc, "OBJ_INV_SPELL_BOOK");
		_inventory->addItem("OBJ_INV_SPELL_BOOK", "ANIM_TOOLBARSPELL_BOOK", "ANIM_CURSORSPELL_BOOK");
		const Room::Claim bookHad = claimOf(rc, "OBJ_INV_SPELL_BOOK");
		debugC(3, kDebugScript, "princess check Princess_Bedroom claims: HOTSPOT1 %s depth %d; SPELL_BOOK fresh %s had %s",
		       buildName(hotspot.build), hotspot.depth, buildName(bookFresh.build), buildName(bookHad.build));
		delete rc;
	}

	// -----------------------------------------------------------------------
	// The Mermaid's cavern: the opening, the hotspot, and the echo lines its
	// room feeds the wrong-item selector.
	{
		RoomClass *rc = createRoomClass(*this, kCavern);
		debugC(3, kDebugScript, "princess check Mermaids_Cavern clips: opening %s %d; hotspot %s; wrongs dry %d; echo WRONGS %d WRONGV %d WRONGSC %d",
		       "Mermaids_Cavern.340_", pfx("Mermaids_Cavern.340_"), MermaidsCavernRoom::kHotspot,
		       pfx("Global.WRONGS_"), pfx("Global.WRONGS_Echo_"), pfx("Global.WRONGV_Echo_"), pfx("Global.WRONGSC_Echo_"));
		delete rc;
	}

	// -----------------------------------------------------------------------
	// Played through the engine's mouse and tick (WP-100).
	{
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto bedroom = [&]() { return dynamic_cast<PrincessBedroomRoom *>(getRoomClass(kBedroom)); };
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
		auto clickOn = [&](int sprite) {
			const Common::Point p = sprite >= 0 ? pointOn(sprite) : Common::Point(-1, -1);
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
			if (RoomClass *rc = getRoomClass(room))
				rc->reset();
			showRoom(room);
		};
		auto inSlot = [&](const char *item) {
			int n = 0;
			for (uint i = 0; i < Inventory::kSlotCount; i++)
				n += _inventory->getSlot(i) == item ? 1 : 0;
			return n;
		};

		// The opening holds input from entry (0x40C7B0): it starts at tick 100
		// and is skipped. Returns the tick it started.
		auto pastOpening = [&]() {
			int at = -1;
			for (int t = 1; t <= 300 && _script->isBusy(); t++) {
				tick1();
				if (at < 0 && !_script->getScene().empty()) {
					at = t;
					_script->skip();
				}
			}
			tick1();
			return at;
		};

		// The spell book, once the opening is over.
		fresh(kBedroom);
		PrincessBedroomRoom *b = bedroom();
		const int book = b->getSpellBook();
		const int opening = pastOpening();
		const bool clicked = clickOn(book);
		Common::String out = Common::String::format("the opening at tick %d, skipped; clicked %d: pending %d, busy %d, cursor hidden %d", opening,
		                                            clicked ? 1 : 0, b->takePending() ? 1 : 0, b->isBusy() ? 1 : 0, b->hidesCursor() ? 1 : 0);
		tick1();
		out = Common::String::format("the opening at tick %d, skipped; clicked %d: pending %d, busy %d, cursor hidden %d", opening,
		                             clicked ? 1 : 0, b->takePending() ? 1 : 0, b->isBusy() ? 1 : 0, b->hidesCursor() ? 1 : 0);
		int take = b->isTaking() ? 0 : -1, done = -1;
		Character *daphne = _script->getCharacter("DAPHNE");
		Common::String takeState;
		auto noteTake = [&]() {
			takeState = Common::String::format("Daphne state %d, book hidden %d, the take's sound %d", daphne ? daphne->getState() : -1,
			                                   book >= 0 && _currentRoom->isHidden(book) ? 1 : 0,
			                                   _sound->isClipPlaying(PrincessBedroomRoom::kTakeScene) ? 1 : 0);
		};
		if (take == 0)
			noteTake();
		for (int t = 1; t <= 3000 && done < 0; t++) {
			tick1();
			if (take < 0 && b->isTaking()) {
				take = t;
				noteTake();
			}
			if (take >= 0 && !b->takePending())
				done = t;
		}
		out += Common::String::format("; the take %d ticks after the click: %s", take, takeState.c_str());
		out += Common::String::format("; done after %d: held %d, in a slot %d, scene %s, pending %d, cursor hidden %d", done,
		                              _inventory->hasItem("OBJ_INV_SPELL_BOOK") ? 1 : 0, inSlot("OBJ_INV_SPELL_BOOK"),
		                              _script->getScene().c_str(), b->takePending() ? 1 : 0, b->hidesCursor() ? 1 : 0);
		_script->skip();
		showRoom(kBedroom);
		out += Common::String::format("; entered again: book %d", findObj("OBJ_INV_SPELL_BOOK") >= 0 ? 1 : 0);
		debugC(3, kDebugScript, "princess check play take: %s", out.c_str());
		// The hotspot.
		fresh(kBedroom);
		pastOpening();
		clickOn(findObj("OBJ_P29_PRINCESS_BEDROOM_HOTSPOT1"));
		for (int t = 0; t < 3 && _script->getScene().empty(); t++)
			tick1();
		out = Common::String::format("hotspot: %s", _script->getScene().c_str());
		_script->skip();

		// Left mid-take.
		fresh(kBedroom);
		b = bedroom();
		pastOpening();
		clickOn(b->getSpellBook());
		for (int t = 0; t < 50 && !b->isTaking(); t++)
			tick1();
		const bool taking = b->isTaking();
		showRoom(kCavern);
		out += Common::String::format("; left mid-take (taking %d): held %d", taking ? 1 : 0, _inventory->hasItem("OBJ_INV_SPELL_BOOK") ? 1 : 0);

		// Another item on the book.
		fresh(kBedroom);
		b = bedroom();
		_inventory->addItem("OBJ_INV_RUSTY_SHEARS", "ANIM_TOOLBARRUSTY_SHEARS", "ANIM_CURSORRUSTY_SHEARS");
		pastOpening();
		_inventory->setCursor("ANIM_CURSORRUSTY_SHEARS");
		clickOn(b->getSpellBook());
		tick1();
		out += Common::String::format("; another item on the book: pending %d", b->takePending() ? 1 : 0);
		_inventory->setCursor("ANIM_CURSORARROW");
		debugC(3, kDebugScript, "princess check play bedroom: %s", out.c_str());

		// The cavern's hotspot.
		fresh(kCavern);
		_script->skip();
		clickOn(findObj(MermaidsCavernRoom::kHotspot));
		tick1();
		out.clear();
		static const char *const kGang[] = { "DAPHNE", "SHAGGY", "SCOOBY" };
		for (int i = 0; i < 3; i++) {
			Character *c = _script->getCharacter(kGang[i]);
			out += Common::String::format("%s%s %d", i ? ", " : "", kGang[i], c ? c->getState() : -1);
		}
		debugC(3, kDebugScript, "princess check play cavern: the hotspot: %s", out.c_str());

		// HOTSPOT2's three states, drawn (WP-142): the real cavern, with its
		// class and characters, through Room::draw() after every tick. Every
		// cel of its states lies in rows 26-143 (but a few pixels of cels 6
		// and 23 at the bottom left), and nothing else in the room moves
		// there, so the distinct frames of rows 0-149 count what the animation
		// put on the room's pixels. An animation that never reached them reads
		// 1 distinct frame and the rest 0. Entering the room draws its idle
		// delay from the game's random source, so the source is put back
		// afterwards and the later checks draw what they drew without it.
		{
			const int kBandRows = 150;
			const uint32 seed = _randomSource.getSeed();
			fresh(kCavern);
			pastOpening();
			Graphics::Surface frame;
			auto band = [&]() {
				_currentRoom->draw(frame);
				Common::MemoryReadStream in((const byte *)frame.getPixels(), frame.pitch * MIN<int>(kBandRows, frame.h));
				return Common::computeStreamMD5AsString(in);
			};
			const int hotspot = findObj("OBJ_P21_MERMAID_HOTSPOT2");
			out = Common::String::format("from %s", hotspot >= 0 ? _currentRoom->getAnim(hotspot).c_str() : "-");
			static const char *const kStates[] = { "A", "B", "C" };
			for (int s = 0; s < 3 && hotspot >= 0; s++) {
				const Common::String before = band();
				Common::Array<Common::String> seen;
				seen.push_back(before);
				Common::String last = before;
				const bool took = clickOn(hotspot);
				// The pointer off the band, as a player's hand moves away.
				handleMouse(false, Common::Point(320, 300));
				int start = -1, rest = -1;
				uint32 steps = 0;
				for (int t = 1; t <= 300 && rest < 0; t++) {
					tick1();
					last = band();
					if (Common::find(seen.begin(), seen.end(), last) == seen.end())
						seen.push_back(last);
					if (start < 0 && _currentRoom->getMode(hotspot) != 0) {
						start = t;
						steps = _currentRoom->getStepCount(hotspot);
					}
					if (start >= 0 && _currentRoom->isStopped(hotspot))
						rest = t - start;
				}
				out += Common::String::format("; %s%s %u steps, rests after %d ticks on %s, %u distinct frames of rows 0-%d, the rest %d", kStates[s],
				                              took ? "" : " (not clicked)", steps, rest, _currentRoom->getAnim(hotspot).c_str(), seen.size(),
				                              kBandRows - 1, last != before ? 1 : 0);
			}
			frame.free();
			_randomSource.setSeed(seed);
			debugC(3, kDebugScript, "princess check play cavern hotspot2: %s", out.c_str());
		}
	}

	_checking = false;
}

} // End of namespace Terraglyph
