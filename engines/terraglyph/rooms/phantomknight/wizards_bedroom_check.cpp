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

// The script-level check of Phantom's wizard's bedroom and veranda (WP-081)
// against an independent reference written from the trace. Showdown has neither
// room.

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
#include "terraglyph/rooms/phantomknight/wizards_bedroom.h"

namespace Terraglyph {

static const char *bedroomBuildName(Room::Claim::Build b) {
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

void TerraglyphEngine::checkWizardsBedroom() {
	const char *const kBedroom = "ROOM_P24_Wizards_Bedroom";
	const char *const kVeranda = "ROOM_P28_Veranda";

	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kBedroom;
	if (!found) {
		debugC(3, kDebugScript, "wizard's bedroom check: no wizard's bedroom");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	// The named scene lines ship with a speaker suffix, so they match by prefix
	// (reading exactly would say "found 0" of a name that is right — the WP-074
	// trap).
	auto pfx = [&](const char *name) { return _sound->hasClipPrefix(name) ? 1 : 0; };

	auto claimOf = [&](RoomClass *rc, const char *object) {
		Room::Claim claim;
		rc->claimPlacement(object, claim);
		return claim;
	};

	// The classes the factory builds.
	{
		RoomClass *a = createRoomClass(*this, kBedroom);
		RoomClass *b = createRoomClass(*this, kVeranda);
		debugC(3, kDebugScript, "wizard's bedroom check classes: Wizards_Bedroom %s; Veranda %s",
		       dynamic_cast<WizardsBedroomRoom *>(a) ? "bedroom" : a ? "other" : "-",
		       dynamic_cast<VerandaRoom *>(b) ? "veranda" : b ? "other" : "-");
		delete a;
		delete b;
	}

	// -----------------------------------------------------------------------
	// The wizard's bedroom: the scroll and the accusation lines, and the
	// maze-map scroll's claim.
	{
		RoomClass *rc = createRoomClass(*this, kBedroom);
		const Room::Claim mazeMap = claimOf(rc, "OBJ_INV_MAZE_MAP");
		// Global.Thank_You_ is a scene (the accusation the dining room and arenas
		// also use), not a sound clip, so it is named, not prefix-probed — a
		// prefix probe would read "0" of a name that is right (the WP-074 trap).
		debugC(3, kDebugScript, "wizard's bedroom check Wizards_Bedroom: scroll %s %d; accusation scene %s -> ROOM_Suspect_Chooser; MAZE_MAP %s (music \"1\", no opening)",
		       "Wizards_Bedroom.Scroll", pfx("Wizards_Bedroom.Scroll"),
		       "Global.Thank_You_",
		       bedroomBuildName(mazeMap.build));
		delete rc;
	}

	// -----------------------------------------------------------------------
	// The veranda: the first-entry and well lines (its Big Head background
	// BIG_HEAD_BG_P44P22 is an art asset the live draw verifies, not a clip).
	{
		RoomClass *rc = createRoomClass(*this, kVeranda);
		debugC(3, kDebugScript, "wizard's bedroom check Veranda clips: intro %s %d; well %s %d; well1 %s %d; well2 %s %d; well3 %s %d (music \"Princess_Bedroom.Music\", Big Head BIG_HEAD_BG_P44P22)",
		       "Veranda.270D_", pfx("Veranda.270D_"),
		       "Veranda.290_", pfx("Veranda.290_"),
		       "Veranda.290B_", pfx("Veranda.290B_"),
		       "Veranda.290X1_", pfx("Veranda.290X1_"),
		       "Veranda.290X2_", pfx("Veranda.290X2_"));
		delete rc;
	}

	// -----------------------------------------------------------------------
	// Played through the engine's mouse and tick (WP-101).
	{
		const char *const kLibrary = "ROOM_P25_Wizards_Library";
		const char *const kWFR = "ROOM_P30_WFR";
		const char *const kMap = "OBJ_INV_MAZE_MAP";
		Common::String next;
		int movie = -1;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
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
		// The room come from, then the room; any opening skipped.
		auto visit = [&](const char *from, const char *room) {
			_sound->stop();
			_mouseDown = false;
			showRoom(from);
			showRoom(room);
		};
		auto pastOpening = [&]() {
			for (int t = 0; t < 300 && _script->isBusy(); t++) {
				tick1();
				if (_script->isScenePlaying())
					_script->skip();
			}
		};
		auto bedroom = [&]() { return dynamic_cast<WizardsBedroomRoom *>(getRoomClass(kBedroom)); };
		auto wizard = [&]() { return _script->getCharacter("WIZARD"); };
		auto mapHidden = [&](WizardsBedroomRoom *b) {
			return b->getMazeMap() >= 0 && _currentRoom->isHidden(b->getMazeMap()) ? 1 : 0;
		};

		// From the library, the wizard's clue not yet owned.
		newGameForCheck();
		visit(kLibrary, kBedroom);
		pastOpening();
		WizardsBedroomRoom *b = bedroom();
		Common::String out = Common::String::format("from the library: met %d, map hidden %d, armed %d, busy %d",
		                                            _inventory->hasMetSuspect("WIZARD") ? 1 : 0, mapHidden(b), b->armed() ? 1 : 0,
		                                            b->isBusy() ? 1 : 0);
		clickOn(wizard() ? wizard()->getSprite() : -1);
		out += Common::String::format("; the wizard clicked -> %s", until(5).c_str());
		visit(kLibrary, kBedroom);
		pastOpening();
		_inventory->addItem("OBJ_INV_RUSTY_SHEARS", "ANIM_TOOLBARRUSTY_SHEARS", "ANIM_CURSORRUSTY_SHEARS");
		_inventory->setCursor("ANIM_CURSORRUSTY_SHEARS");
		clickOn(wizard() ? wizard()->getSprite() : -1);
		Common::String withItem = "-";
		for (int t = 0; t < 5; t++)
			if (tick1() && next == kWFR)
				withItem = next;
		_inventory->setCursor("ANIM_CURSORARROW");
		out += Common::String::format("; with another item: to the WFR %s", withItem.c_str());
		debugC(3, kDebugScript, "wizard's bedroom check play wizard: %s", out.c_str());

		// Up from the WFR, the clue not yet owned.
		newGameForCheck();
		visit(kWFR, kBedroom);
		b = bedroom();
		Character *w = wizard();
		out = Common::String::format("from the WFR: clue owned %d, wizard state %d, armed %d, busy %d, cursor hidden %d, map hidden %d, scroll playing %d",
		                             isClueOwner("WIZARD") ? 1 : 0, w ? w->getState() : -1, b->armed() ? 1 : 0, b->isBusy() ? 1 : 0,
		                             b->hidesCursor() ? 1 : 0, mapHidden(b), _sound->isClipPlaying("Wizards_Bedroom.Scroll") ? 1 : 0);
		out += Common::String::format("; then -> %s", until(1500).c_str());
		debugC(3, kDebugScript, "wizard's bedroom check play clue: %s", out.c_str());

		// The clue owned, no map: the scroll, and the map taken.
		visit(kLibrary, kBedroom);
		b = bedroom();
		out = Common::String::format("clue owned, no map: armed %d, map hidden %d, scroll playing %d", b->armed() ? 1 : 0, mapHidden(b),
		                             _sound->isClipPlaying("Wizards_Bedroom.Scroll") ? 1 : 0);
		pastOpening();
		clickOn(b->getMazeMap());
		for (int t = 0; t < 300 && !_inventory->hasItem(kMap); t++)
			tick1();
		out += Common::String::format("; the map clicked: held %d", _inventory->hasItem(kMap) ? 1 : 0);
		_sound->stop();
		visit(kLibrary, kBedroom);
		b = bedroom();
		out += Common::String::format("; entered again: map hidden %d, scroll playing %d", mapHidden(b),
		                              _sound->isClipPlaying("Wizards_Bedroom.Scroll") ? 1 : 0);
		debugC(3, kDebugScript, "wizard's bedroom check play map: %s", out.c_str());

		// The veranda.
		newGameForCheck();
		if (RoomClass *rc = getRoomClass(kVeranda))
			rc->reset();
		visit(kBedroom, kVeranda);
		VerandaRoom *v = dynamic_cast<VerandaRoom *>(getRoomClass(kVeranda));
		out = Common::String::format("fresh: opening %s", _script->getOpening().c_str());
		pastOpening();
		int well = -1;
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
			if (_currentRoom->getObjectName(s) == "OBJ_P28_VERANDA_HOTSPOT1")
				well = s;
		out += "; the well clicked:";
		for (int k = 0; k < 4; k++) {
			clickOn(well);
			const Common::String to = until(5);
			out += Common::String::format(" %s on %s back to %s (%s)", getBigHeadScene().c_str(), getBigHeadBackground().c_str(),
			                              getBigHeadNext().c_str(), to.c_str());
			// To Big Head and back, as the request does in play.
			visit("ROOM_Big_Head", kVeranda);
			pastOpening();
			for (uint s = 0; s < _currentRoom->getSpriteCount(); s++)
				if (_currentRoom->getObjectName(s) == "OBJ_P28_VERANDA_HOTSPOT1")
					well = s;
		}
		out += Common::String::format("; WellClicks %d", v->wellClicks());
		visit(kBedroom, kVeranda);
		out += Common::String::format("; entered again: opening %s", _script->getOpening().c_str());
		Common::INIFile keys;
		keys.setKey("Entrances", kVeranda, "1");
		keys.setKey("WellClicks", kVeranda, "0");
		v->loadKeys(keys);
		visit(kBedroom, kVeranda);
		out += Common::String::format("; Entrances 1 WellClicks 0: opening %s", _script->getOpening().c_str());
		v->loadKeys(keys);
		visit("ROOM_Big_Head", kVeranda);
		out += Common::String::format("; from Big Head: opening %s", _script->getOpening().empty() ? "-" : _script->getOpening().c_str());
		debugC(3, kDebugScript, "wizard's bedroom check play veranda: %s", out.c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
