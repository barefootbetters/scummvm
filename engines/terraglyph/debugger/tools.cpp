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

// The debug tools (WP-130): one set of operations over the engine's own
// setters, for the console, the test_script driver and a debug panel. Each
// writes state only through the setter real play uses, so it can't build a
// state the game's own code couldn't, and each logs one line that starts
// "Debug:". The hit overlay shows what Room::hitTest() returns at each point
// of the screen, tinted by the sprite's placement kind.

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/system.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/debugger/tools.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

const char *getHitKindName(Room::Kind kind) {
	switch (kind) {
	case Room::kKindLayer:
		return "layer";
	case Room::kKindSimple:
		return "simple";
	case Room::kKindCharacter:
		return "character";
	case Room::kKindGhost:
		return "ghost";
	case Room::kKindExit:
		return "exit";
	case Room::kKindRequires:
		return "requires";
	case Room::kKindInventory:
		return "inventory";
	case Room::kKindClickable:
		return "clickable";
	case Room::kKindEngine:
		return "engine";
	default:
		return "?";
	}
}

uint16 getHitKindColor(Room::Kind kind) {
	switch (kind) {
	case Room::kKindExit:
		return 0x07E0; // green
	case Room::kKindClickable:
		return 0xFFE0; // yellow
	case Room::kKindInventory:
		return 0x07FF; // cyan
	case Room::kKindRequires:
		return 0xF81F; // magenta
	case Room::kKindCharacter:
		return 0xFC00; // orange
	case Room::kKindGhost:
		return 0xFFFF; // white
	case Room::kKindEngine:
		return 0x001F; // blue
	default:
		return 0x8410; // grey: layers and simple sprites that take a hit
	}
}

uint16 blendHitColor(uint16 pixel, uint16 color) {
	// Half of each channel, without carries between them.
	return (uint16)(((pixel & 0xF7DE) >> 1) + ((color & 0xF7DE) >> 1));
}

bool TerraglyphEngine::isRoomName(const Common::String &name) const {
	uint32 id;
	return _art && _art->findName(name, id) && (ArtNameType)(id >> 28) == kArtRoom;
}

bool TerraglyphEngine::isInventoryObject(const Common::String &name) const {
	Common::String id;
	if (!_objectIni.getKey("ID", name, id))
		return false;
	id.trim();
	return id.equalsIgnoreCase("inventoryobject");
}

bool TerraglyphEngine::debugGotoRoom(const Common::String &name) {
	if (!_currentRoom || !isRoomName(name))
		return false;
	// As the run loop changes rooms: back to the room left if the new one
	// can't be shown.
	const Common::String from = _currentRoom->getName();
	if (!showRoom(name)) {
		if (!from.empty())
			showRoom(from);
		return false;
	}
	updateHover(_mousePos.x, _mousePos.y);
	debugC(1, kDebugScript, "Debug: room %s", name.c_str());
	return true;
}

bool TerraglyphEngine::debugSetGameValue(const Common::String &key, const Common::String &value) {
	// Flags are the strings "Yes" and "No", and numbers are read with atoi,
	// so one string setter covers every kind of value the section holds.
	if (key.empty() || !_profile.isValidName(key))
		return false;
	setGameString(key, value);
	debugC(1, kDebugScript, "Debug: Game %s = %s", key.c_str(), value.c_str());
	return true;
}

bool TerraglyphEngine::debugGiveClue(const Common::String &suspect) {
	// The game's own giveClue() would hand anyone else a red herring.
	if (!isSuspect(suspect))
		return false;
	giveClue(suspect);
	const bool owner = isClueOwner(suspect);
	debugC(1, kDebugScript, "Debug: clue from %s%s", suspect.c_str(), owner ? "" : ", no slot free");
	return owner;
}

bool TerraglyphEngine::debugAddItem(const Common::String &name) {
	// Inventory::addItem() takes any name; only an inventory object is one
	// the game could put in a slot.
	if (!_inventory || !isInventoryObject(name) || !_inventory->addItem(name))
		return false;
	debugC(1, kDebugScript, "Debug: item %s added", name.c_str());
	return true;
}

bool TerraglyphEngine::debugRemoveItem(const Common::String &name) {
	if (!_inventory || !_inventory->removeItem(name))
		return false;
	debugC(1, kDebugScript, "Debug: item %s removed", name.c_str());
	return true;
}

Common::Array<Common::String> TerraglyphEngine::getInventoryObjectNames() const {
	Common::Array<Common::String> out;
	const Common::INIFile::SectionList &sections = _objectIni.getSections();
	for (Common::INIFile::SectionList::const_iterator it = sections.begin(); it != sections.end(); ++it) {
		if (isInventoryObject(it->name))
			out.push_back(it->name);
	}
	Common::sort(out.begin(), out.end());
	return out;
}

bool TerraglyphEngine::runDebugCommand(const Common::String &line, bool &known) {
	// The verb, then the rest of the line: one name, or a key and a value.
	Common::String verb = line, rest, key, value;
	verb.trim();
	const Common::String::size_type space = verb.findFirstOf(' ');
	if (space != Common::String::npos) {
		rest = Common::String(verb.c_str() + space + 1);
		verb = Common::String(verb.c_str(), space);
		rest.trim();
	}
	key = rest;
	const Common::String::size_type split = rest.findFirstOf(' ');
	if (split != Common::String::npos) {
		key = Common::String(rest.c_str(), split);
		value = Common::String(rest.c_str() + split + 1);
		value.trim();
	}

	known = true;
	if (verb == "room")
		return debugGotoRoom(rest);
	if (verb == "game")
		return debugSetGameValue(key, value);
	if (verb == "give")
		return debugAddItem(rest);
	if (verb == "take")
		return debugRemoveItem(rest);
	if (verb == "clue")
		return debugGiveClue(rest);
	if (verb == "hits") {
		setHitOverlay(rest != "off");
		return true;
	}
	// Playing, not state: as the console's sound_play, sound_stop and movie.
	if (verb == "sound")
		return _sound && _sound->play(rest);
	if (verb == "sound_stop") {
		if (_sound)
			_sound->stop();
		return true;
	}
	if (verb == "movie") {
		const bool played = !rest.empty() && playMovie(atoi(rest.c_str()));
		if (_currentRoom && _room.w)
			drawRoom();
		return played;
	}
	known = false;
	return false;
}

bool TerraglyphEngine::runDebugRequests() {
	if (_debugRequests.empty())
		return false;
	// Taken as a batch: a command that queues another runs it next frame.
	Common::Array<Common::String> requests;
	requests.swap(_debugRequests);
	for (uint i = 0; i < requests.size(); i++) {
		bool known = false;
		if (!runDebugCommand(requests[i], known))
			warning("debug panel: %s %s", requests[i].c_str(), known ? "refused" : "is not a command");
	}
	return true;
}

void TerraglyphEngine::setHitOverlay(bool on) {
	_hitOverlay = on;
	debugC(1, kDebugScript, "Debug: hits %s", on ? "on" : "off");
	if (_currentRoom && _room.w)
		drawRoom();
	if (on)
		debugC(1, kDebugScript, "Debug: hits pass %u ms", _hitOverlayMillis);
}

void TerraglyphEngine::buildHitOverlay(const Graphics::Surface &room, Graphics::Surface &out) {
	// The visible part of the room: rooms wider than the screen show their
	// left edge, as drawRoom() does.
	const int w = MIN<int>(room.w, 640);
	const int h = MIN<int>(room.h, 480);
	const uint32 start = _system->getMillis();
	if (out.w != w || out.h != h) {
		out.free();
		out.create(w, h, room.format);
	}
	out.copyRectToSurface(room, 0, 0, Common::Rect(w, h));

	// The sprite hitTest() returns at each point, sampled every _hitStep
	// pixels and held over the block it starts.
	_hitMap.resize(w * h);
	for (int y = 0; y < h; y += _hitStep) {
		for (int x = 0; x < w; x += _hitStep) {
			const int16 s = (int16)_currentRoom->hitTest(x, y);
			for (int by = y; by < y + _hitStep && by < h; by++)
				for (int bx = x; bx < x + _hitStep && bx < w; bx++)
					_hitMap[by * w + bx] = s;
		}
	}

	// Tinted by kind, with a solid line where the sprite changes to the right
	// or below. Layers are left as they are: a room's background layer can
	// take a hit everywhere (Phantom's town: two thirds of the screen), and
	// does nothing with it.
	for (int y = 0; y < h; y++) {
		uint16 *row = (uint16 *)out.getBasePtr(0, y);
		for (int x = 0; x < w; x++) {
			const int16 s = _hitMap[y * w + x];
			if (s < 0 || _currentRoom->getKind(s) == Room::kKindLayer)
				continue;
			const uint16 color = getHitKindColor(_currentRoom->getKind(s));
			const bool edge = (x + 1 < w && _hitMap[y * w + x + 1] != s) || (y + 1 < h && _hitMap[(y + 1) * w + x] != s);
			row[x] = edge ? color : blendHitColor(row[x], color);
		}
	}
	_hitOverlayMillis = _system->getMillis() - start;
}

int TerraglyphEngine::getHitOverlaySprite(int x, int y) const {
	const int w = MIN<int>(_room.w, 640);
	const int h = MIN<int>(_room.h, 480);
	if (x < 0 || y < 0 || x >= w || y >= h || _hitMap.size() != (uint)(w * h))
		return -1;
	return _hitMap[y * w + x];
}

} // End of namespace Terraglyph
