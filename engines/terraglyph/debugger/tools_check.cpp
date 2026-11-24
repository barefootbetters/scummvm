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

// The check of the debug tools (WP-130): each operation read back through
// the engine's own getter, and the hit overlay at an exit, a clickable and a
// point with nothing.

#include "common/algorithm.h"
#include "common/debug.h"

#include "terraglyph/debugger/tools.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

void TerraglyphEngine::checkDebugTools() {
	const bool showdown = getGameId() == "showdown";
	const Common::String story = showdown ? "ROOM_P01_Town_Center" : "ROOM_P04_Town";
	if (!isRoomName(story)) {
		debugC(3, kDebugScript, "debug tools check: no %s", story.c_str());
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	newGameForCheck();

	{
		const bool to = debugGotoRoom(story);
		const Common::String now = _currentRoom->getName();
		const bool nowhere = debugGotoRoom("ROOM_Nowhere");
		debugC(3, kDebugScript, "debug tools check room: %s %d, now %s; ROOM_Nowhere %d, now %s", story.c_str(), to ? 1 : 0,
		       now.c_str(), nowhere ? 1 : 0, _currentRoom->getName().c_str());
	}

	{
		debugSetGameValue("DebugCheck", "Yes");
		const bool yes = getGameFlag("DebugCheck");
		debugSetGameValue("DebugCheck", "No");
		const bool no = getGameFlag("DebugCheck");
		debugSetGameValue("DebugCheck", "7");
		const int seven = getGameInt("DebugCheck");
		const bool empty = debugSetGameValue("", "Yes");
		debugC(3, kDebugScript, "debug tools check game: Yes flag %d, No flag %d, 7 int %d, empty key %d", yes ? 1 : 0, no ? 1 : 0,
		       seven, empty ? 1 : 0);
	}

	{
		const char *villain = showdown ? "ARTIE" : "JESTER";
		const char *giver = showdown ? "GUMMY" : "EWAN";
		setGameString("Whodunit", villain);
		auto slots = [&]() {
			uint n = 0;
			for (uint i = 0; i < 5; i++)
				n += getGameString(Common::String::format("CluesFound%u", i)).empty() ? 0 : 1;
			return n;
		};
		const bool given = debugGiveClue(giver);
		const bool owner = isClueOwner(giver);
		const bool found = isClueFound(getGameString("CluesFound0"));
		const uint first = slots();
		const bool again = debugGiveClue(giver);
		const uint second = slots();
		const bool nobody = debugGiveClue("NOBODY");
		debugC(3, kDebugScript, "debug tools check clue: villain %s; %s %d, owner %d, found %d, slots %u; %s again %d, slots %u; NOBODY %d, slots %u",
		       villain, giver, given ? 1 : 0, owner ? 1 : 0, found ? 1 : 0, first, giver, again ? 1 : 0, second, nobody ? 1 : 0, slots());
	}

	{
		// The first inventory object by name, as the profile check picks its items.
		Common::Array<Common::String> items;
		const Common::INIFile::SectionList &sections = _objectIni.getSections();
		for (Common::INIFile::SectionList::const_iterator it = sections.begin(); it != sections.end(); ++it) {
			if (isInventoryObject(it->name))
				items.push_back(it->name);
		}
		Common::sort(items.begin(), items.end());
		const Common::String item = items.empty() ? Common::String("-") : items[0];
		_inventory->reset();
		const bool added = debugAddItem(item);
		const Common::String slot = _inventory->getSlot(0);
		const bool removed = debugRemoveItem(item);
		const Common::String after = _inventory->getSlot(0);
		const bool again = debugRemoveItem(item);
		const bool notItem = debugAddItem("NOT_AN_ITEM");
		debugC(3, kDebugScript, "debug tools check items: %s add %d, slot 0 %s; remove %d, slot 0 %s; remove again %d; NOT_AN_ITEM add %d",
		       item.c_str(), added ? 1 : 0, slot.empty() ? "-" : slot.c_str(), removed ? 1 : 0, after.empty() ? "-" : after.c_str(),
		       again ? 1 : 0, notItem ? 1 : 0);
	}

	{
		debugGotoRoom(story);
		_currentRoom->draw(_room);
		Graphics::Surface overlay;
		buildHitOverlay(_room, overlay);
		const int w = overlay.w, h = overlay.h, step = _hitStep;
		// A point on the overlay's grid whose four neighbours on the grid hit
		// the same sprite, so it is tinted, not on a line.
		auto find = [&](int want, Common::Point &at) {
			for (int y = step; y + step < h; y += step) {
				for (int x = step; x + step < w; x += step) {
					const int s = getHitOverlaySprite(x, y);
					const bool match = want == -1 ? s < 0 : (s >= 0 && (int)_currentRoom->getKind(s) == want);
					if (match && getHitOverlaySprite(x - step, y) == s && getHitOverlaySprite(x + step, y) == s &&
					    getHitOverlaySprite(x, y - step) == s && getHitOverlaySprite(x, y + step) == s) {
						at = Common::Point(x, y);
						return true;
					}
				}
			}
			return false;
		};
		// A layer is left untinted, as nothing is.
		const int kWanted[] = { Room::kKindExit, Room::kKindClickable, Room::kKindLayer, -1 };
		const char *const kNames[] = { "exit", "clickable", "layer", "nothing" };
		Common::String out;
		for (uint i = 0; i < ARRAYSIZE(kWanted); i++) {
			Common::Point p;
			if (!find(kWanted[i], p)) {
				out += Common::String::format("%s%s none", i ? "; " : "", kNames[i]);
				continue;
			}
			// hitTest() asked again here, not read from the overlay's map.
			const int s = _currentRoom->hitTest(p.x, p.y);
			const uint16 room = *(const uint16 *)_room.getBasePtr(p.x, p.y);
			const uint16 shown = *(const uint16 *)overlay.getBasePtr(p.x, p.y);
			const bool untinted = s < 0 || _currentRoom->getKind(s) == Room::kKindLayer;
			const uint16 expected = untinted ? room : blendHitColor(room, getHitKindColor(_currentRoom->getKind(s)));
			out += Common::String::format("%s%s at (%d,%d) %s kind %s, overlay %s", i ? "; " : "", kNames[i], p.x, p.y,
			                              s < 0 || _currentRoom->getObjectName(s).empty() ? "-" : _currentRoom->getObjectName(s).c_str(),
			                              s < 0 ? "-" : getHitKindName(_currentRoom->getKind(s)),
			                              shown == expected ? "ok" : Common::String::format("%04x not %04x", shown, expected).c_str());
		}
		// How much of the screen each kind covers, and how much nothing does.
		uint counts[Room::kKindEngine + 2] = { 0 };
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				const int s = getHitOverlaySprite(x, y);
				counts[s < 0 ? Room::kKindEngine + 1 : (int)_currentRoom->getKind(s)]++;
			}
		}
		Common::String pixels;
		for (int k = 0; k <= Room::kKindEngine + 1; k++) {
			if (counts[k])
				pixels += Common::String::format("%s%s %u", pixels.empty() ? "" : ", ",
				                                 k > Room::kKindEngine ? "nothing" : getHitKindName((Room::Kind)k), counts[k]);
		}
		overlay.free();
		debugC(3, kDebugScript, "debug tools check hits: %s; step %d, %u ms; pixels: %s", out.c_str(), step, _hitOverlayMillis,
		       pixels.c_str());
	}

	newGameForCheck();
	_checking = false;
}

} // End of namespace Terraglyph
