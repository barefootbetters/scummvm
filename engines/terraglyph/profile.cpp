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

// The Gen 1 player profile. The original keeps no save slots: the Sign In
// room picks a player, whose <name>.sav (an INI file) the game reads on
// entry (game vtable +0x58, 0x42F640) and writes as it plays (+0x54,
// 0x42F3A0). A ScummVM save here holds that profile's text, so it carries
// the original's sections and keys, and keeps the keys this engine doesn't
// model yet (the story's) as it found them.

#include "common/algorithm.h"
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/fs.h"
#include "common/memstream.h"
#include "common/savefile.h"
#include "common/textconsole.h"
#include "common/translation.h"
#include "engines/metaengine.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/class.h"
#include "terraglyph/rooms/script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/rooms/common/signin.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

static const uint32 kSaveMagic = MKTAG('S', 'C', 'B', 'Y');
static const uint32 kSaveVersion = 1;
// MovieHistory0-74 (0x42DE10's ids).
static const int kMovieIds = 75;

// The rooms that don't become StartRoom (0x40B920 skips game +0x48 for them).
static const char *const kMenuRooms[] = {
	"ROOM_Main_Menu", "ROOM_Options", "ROOM_Suspect_Chooser", "ROOM_Sign_In",
	"ROOM_Difficulty", "ROOM_Quit", "ROOM_Big_Head"
};

bool TerraglyphEngine::isMenuRoom(const Common::String &room) {
	for (uint i = 0; i < ARRAYSIZE(kMenuRooms); i++) {
		if (room == kMenuRooms[i])
			return true;
	}
	return false;
}

void TerraglyphEngine::buildProfile(Common::INIFile &profile) {
	// 0x42F3A0 and 0x40A270 write the Game section; 0x402130 writes an
	// exit's Exits key when it is taken, 0x401350 a clickable's state when
	// its room is left, and 0x407780 the Inventory section.
	if (!_startRoom.empty())
		profile.setKey("StartRoom", "Game", _startRoom);
	profile.setKey("Difficulty", "Game", Common::String::format("%d", _difficulty));
	for (int id = 0; id < kMovieIds; id++)
		profile.setKey(Common::String::format("MovieHistory%d", id), "Game", _seenMovies.contains(id) ? "Yes" : "No");
	// Each room's section (setup.cpp).
	saveRoomKeys(profile);
	for (Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>::const_iterator it = _takenExits.begin();
	     it != _takenExits.end(); ++it)
		profile.setKey(it->_key, "Exits", "1");
	const RoomScript::StateMap &states = _script->getClickableStates();
	for (RoomScript::StateMap::const_iterator it = states.begin(); it != states.end(); ++it)
		profile.setKey(it->_key, "Clickables", it->_value);
	// Each room class's own keys (room vtable +0x1C).
	Common::Array<RoomClass *> classes = getAllRoomClasses();
	for (uint i = 0; i < classes.size(); i++)
		classes[i]->saveKeys(profile);
	_inventory->saveProfile(profile);
}

bool TerraglyphEngine::applyProfile(const Common::INIFile &profile) {
	// 0x42F640: the Game section, then each room's keys, then the
	// inventory (0x407430), then StartRoom.
	_profile = profile;
	Common::String v;
	if (profile.getKey("StartRoom", "Game", v) && !v.empty())
		_startRoom = v;
	// 0x40A540: atoi.
	if (profile.getKey("Difficulty", "Game", v) && !v.empty())
		_difficulty = atoi(v.c_str());
	_seenMovies.clear();
	for (int id = 0; id < kMovieIds; id++) {
		// 0x40A170: only "Yes" is true.
		if (profile.getKey(Common::String::format("MovieHistory%d", id), "Game", v) && v == "Yes")
			_seenMovies[id] = true;
	}
	// Each room's keys (setup.cpp).
	loadRoomKeys(profile);
	_takenExits.clear();
	_script->resetClickableStates();
	const Common::INIFile::SectionList &sections = profile.getSections();
	for (Common::INIFile::SectionList::const_iterator s = sections.begin(); s != sections.end(); ++s) {
		const bool exits = s->name.equalsIgnoreCase("Exits");
		const bool clickables = s->name.equalsIgnoreCase("Clickables");
		if (!exits && !clickables)
			continue;
		for (Common::INIFile::SectionKeyList::const_iterator k = s->keys.begin(); k != s->keys.end(); ++k) {
			Common::String value = k->value;
			value.trim();
			// 0x401850 counts an exit as taken for 1, on, On, ON or TRUE.
			if (exits && (value == "1" || value == "on" || value == "On" || value == "ON" || value == "TRUE"))
				_takenExits[k->key] = true;
			else if (clickables && !value.empty())
				_script->setClickableState(k->key, value);
		}
	}
	// Each room class's own keys (room vtable +0x20).
	Common::Array<RoomClass *> classes = getAllRoomClasses();
	for (uint i = 0; i < classes.size(); i++)
		classes[i]->loadKeys(profile);
	_inventory->loadProfile(profile);
	debugC(1, kDebugScript, "profile read: StartRoom %s, %u movies seen, %u exits taken, %u clickable states", _startRoom.c_str(),
	       _seenMovies.size(), _takenExits.size(), _script->getClickableStates().size());
	return !_startRoom.empty();
}

Common::String TerraglyphEngine::getProfileText() {
	Common::INIFile profile = _profile;
	buildProfile(profile);
	Common::MemoryWriteStreamDynamic out(DisposeAfterUse::YES);
	profile.saveToStream(out);
	return Common::String((const char *)out.getData(), out.size());
}

bool TerraglyphEngine::readProfileText(const Common::String &text, Common::INIFile &profile) {
	Common::MemoryReadStream in((const byte *)text.c_str(), text.size());
	return profile.loadFromStream(in);
}

bool TerraglyphEngine::canSaveGameStateCurrently(Common::U32String *msg) {
	// Not while a scene or an exit plays, nor before a room is up.
	if (!_currentRoom || !_script || !_inventory || _startRoom.empty())
		return false;
	if (_script->isBusy() || _inventory->isInputBlocked()) {
		if (msg)
			*msg = _("The game can't be saved while a scene is playing");
		return false;
	}
	return true;
}

bool TerraglyphEngine::canSaveAutosaveCurrently() {
	// ScummVM autosaves before every load; from Sign In that would put a
	// blank new game over the last autosave.
	return canSaveGameStateCurrently() && !isMenuRoom(_currentRoom->getName());
}

bool TerraglyphEngine::canLoadGameStateCurrently(Common::U32String *msg) {
	if (!_currentRoom || !_script || !_inventory)
		return false;
	if (_script->isBusy() || _inventory->isInputBlocked()) {
		if (msg)
			*msg = _("The game can't be loaded while a scene is playing");
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Gen 2 players (WP-155 D1): a save holds the game state as Jinx's <name>.sav
// does, behind the save's magic and version.

static const uint32 kStateVersion = 6;        // 0x4311F0's first u32 (DAT_477D74)
static const uint32 kStateEnd = 0xDEADDEAD;   // after the base's lists (DAT_477D78)

void MmfwGameState::reset() {
	// 0x430BE0, then 0x401130: slot 0 is 1, the scene to resume at 12 and
	// the volumes 921, 1024 and 1024; the subclass's five values -1.
	name.clear();
	memset(flags, 0, sizeof(flags));
	memset(slots, 0, sizeof(slots));
	memset(marks, 0, sizeof(marks));
	set.clear();
	list.clear();
	slots[0] = 1;
	slots[kSlotScene] = 12;
	slots[kSlotMusic] = 921;
	slots[kSlotMusic + 1] = 1024;
	slots[kSlotMusic + 2] = 1024;
	extra.clear();
	for (uint k = 0; k < kMaxExtra; k++)
		extra.push_back(0xFFFFFFFF);
}

void MmfwGameState::write(Common::WriteStream &out) const {
	out.writeUint32LE(kStateVersion);
	out.writeUint32LE(name.size());
	for (uint16 id : name)
		out.writeUint16LE(id);
	out.writeUint32LE(kFlags);
	out.write(flags, kFlags);
	out.writeUint32LE(kSlots);
	for (uint k = 0; k < kSlots; k++)
		out.writeUint32LE(slots[k]);
	out.writeUint32LE(set.size());
	for (uint32 v : set)
		out.writeUint32LE(v);
	out.writeUint32LE(kMarks);
	out.write(marks, kMarks);
	out.writeUint32LE(list.size());
	for (uint32 v : list)
		out.writeUint32LE(v);
	out.writeUint32LE(kStateEnd);
	out.writeUint32LE(extra.size());
	for (uint32 v : extra)
		out.writeUint32LE(v);
}

Common::String MmfwGameState::read(Common::SeekableReadStream &in) {
	reset();
	const auto count = [&in](uint most, const char *what, uint32 &n) {
		n = in.readUint32LE();
		return n > most ? Common::String::format("%u %s, more than %u", n, what, most) : Common::String();
	};
	if (in.readUint32LE() != kStateVersion)
		return "not version 6";
	uint32 n;
	Common::String fault = count(kMaxName, "letters", n);
	if (!fault.empty())
		return fault;
	name.clear();
	for (uint32 k = 0; k < n; k++)
		name.push_back(in.readUint16LE());
	if (!(fault = count(kFlags, "flags", n)).empty())
		return fault;
	in.read(flags, n);
	if (!(fault = count(kSlots, "slots", n)).empty())
		return fault;
	for (uint32 k = 0; k < n; k++)
		slots[k] = in.readUint32LE();
	if (!(fault = count(kMaxSet, "values in the set", n)).empty())
		return fault;
	set.clear();
	for (uint32 k = 0; k < n; k++)
		set.push_back(in.readUint32LE());
	if (!(fault = count(kMarks, "marks", n)).empty())
		return fault;
	in.read(marks, n);
	if (!(fault = count(kMaxList, "values in the list", n)).empty())
		return fault;
	list.clear();
	for (uint32 k = 0; k < n; k++)
		list.push_back(in.readUint32LE());
	if (in.readUint32LE() != kStateEnd)
		return "no 0xDEADDEAD after the lists";
	if (!(fault = count(kMaxExtra, "values after it", n)).empty())
		return fault;
	extra.clear();
	for (uint32 k = 0; k < n; k++)
		extra.push_back(in.readUint32LE());
	return in.err() || in.eos() ? Common::String("it ends early") : Common::String();
}

Common::String TerraglyphEngine::readGen2Save(int slot, MmfwGameState &state) {
	Common::InSaveFile *in = _saveFileMan->openForLoading(getSaveStateName(slot));
	if (!in)
		return "it can't be opened";
	Common::String fault;
	if (in->readUint32BE() != kSaveMagic || in->readUint32LE() > kSaveVersion)
		fault = "not a TerraGlyph save";
	else
		fault = state.read(*in);
	delete in;
	return fault;
}

void TerraglyphEngine::listGen2Players(Common::Array<Gen2Player> &players) {
	// 0x43D420 loads each <name>.sav in the folder and lists those that load,
	// in the order the folder gives them: by name, ignoring case, on NTFS
	// (Inferred). Here each save but the autosave.
	players.clear();
	if (!getMetaEngine())
		return;
	SaveStateList saves = getMetaEngine()->listSaves(_targetName.c_str());
	for (const SaveStateDescriptor &d : saves) {
		if (d.getSaveSlot() == getAutosaveSlot())
			continue;
		Gen2Player p;
		p.slot = d.getSaveSlot();
		p.name = d.getDescription();
		const Common::String fault = readGen2Save(p.slot, p.state);
		if (!fault.empty()) {
			debugC(1, kDebugScript, "save %d %s isn't a player: %s", p.slot, p.name.c_str(), fault.c_str());
			continue;
		}
		players.push_back(p);
	}
	Common::sort(players.begin(), players.end(), [](const Gen2Player &a, const Gen2Player &b) {
		const int c = a.name.compareToIgnoreCase(b.name);
		return c < 0 || (c == 0 && a.slot < b.slot);
	});
}

Common::Error TerraglyphEngine::createGen2Player(const Common::String &name, const Common::Array<uint32> &ids) {
	signIn(name, -1);
	if (_playerSlot < 0)
		return Common::Error(Common::kWritingFailed, "no free save slot");
	_gameState.reset();
	for (uint32 id : ids)
		_gameState.name.push_back(id);
	return saveGameState(_playerSlot, _playerName);
}

void TerraglyphEngine::signInGen2(const Gen2Player &player) {
	_gameState = player.state;
	_playerName = player.name;
	_playerSlot = player.slot;
	debugC(1, kDebugScript, "signed in as %s, slot %d", _playerName.c_str(), _playerSlot);
}

void TerraglyphEngine::saveGen2Player() {
	if (_playerSlot < 0 || _playerName.empty())
		return;
	const Common::Error err = saveGameState(_playerSlot, _playerName);
	debugC(1, kDebugScript, "player %s saved in slot %d: %s", _playerName.c_str(), _playerSlot, err.getDesc().c_str());
}

Common::Error TerraglyphEngine::saveGameStream(Common::WriteStream *stream, bool isAutosave) {
	if (getGeneration() == kGen2) {
		stream->writeUint32BE(kSaveMagic);
		stream->writeUint32LE(kSaveVersion);
		_gameState.write(*stream);
		return stream->err() ? Common::kWritingFailed : Common::kNoError;
	}
	const Common::String text = getProfileText();
	stream->writeUint32BE(kSaveMagic);
	stream->writeUint32LE(kSaveVersion);
	stream->writeUint32LE(text.size());
	stream->write(text.c_str(), text.size());
	debugC(1, kDebugScript, "profile saved: %u bytes, StartRoom %s", text.size(), _startRoom.c_str());
	return stream->err() ? Common::kWritingFailed : Common::kNoError;
}

Common::Error TerraglyphEngine::loadGameStream(Common::SeekableReadStream *stream) {
	if (stream->readUint32BE() != kSaveMagic || stream->readUint32LE() > kSaveVersion)
		return Common::kUnknownError;
	if (getGeneration() == kGen2) {
		MmfwGameState state;
		const Common::String fault = state.read(*stream);
		if (!fault.empty())
			return Common::Error(Common::kReadingFailed, fault);
		_gameState = state;
		return Common::kNoError;
	}
	const uint32 size = stream->readUint32LE();
	if (size > (uint32)(stream->size() - stream->pos()))
		return Common::kReadingFailed;
	Common::String text;
	for (uint32 i = 0; i < size; i++)
		text += (char)stream->readByte();
	Common::INIFile profile;
	if (stream->err() || !readProfileText(text, profile))
		return Common::kReadingFailed;
	return loadProfile(profile) ? Common::kNoError : Common::kReadingFailed;
}

// ---------------------------------------------------------------------------
// Players and new games

void TerraglyphEngine::newGame() {
	// 0x4087B0, through Showdown's game vtable +0x4C (0x42DBC0): the level,
	// the speech lock, the suspects and the clues, the player, and StartRoom
	// ROOM_Difficulty. Then every room object's reset (vtable +0x08,
	// 0x435780) and the inventory's (+0x50). The rooms' exits and
	// clickables start again with them, and the movies seen (0x42DBC0).
	_difficulty = 0;
	_newClue = false;
	_playerName.clear();
	_playerSlot = -1;
	_startRoom = "ROOM_Difficulty";
	_profile = Common::INIFile();
	_seenMovies.clear();
	_takenExits.clear();
	_script->resetClickableStates();
	// The base room's reset (0x40CD20): no opening played, no snacks eaten.
	_script->resetMemories();
	Common::Array<RoomClass *> classes = getAllRoomClasses();
	for (uint i = 0; i < classes.size(); i++)
		classes[i]->reset();
	_inventory->reset();
	setStoryValues();
	debugC(1, kDebugScript, "new game");
}

void TerraglyphEngine::setStoryValues() {
	if (getGameId() != "showdown") {
		// Phantom's game vtable +0x4C (0x42E880), written as its 0x42FFE0
		// names them: every puzzle and ball flag off, Jane screaming, the
		// villain (rand() % 5), the crest's sequence 1-4 shuffled by five
		// swaps of two rand() & 3 places, and the skull's four digits
		// (rand() & 3 each).
		static const char *const kNo[] = {
			"EwanPuzzle", "MariaPuzzle", "BradPuzzle", "SkullPuzzle", "SkullMovie", "SkullPuzzleAttempted", "CrestPuzzle",
			"RedBallFound", "BlueBallFound", "BlueBallSeen", "YellowBallFound", "RedBallTaken", "BlueBallTaken",
			"YellowBallTaken", "WellVisited", "MazeEntered", "PlaqueSeen"
		};
		static const char *const kVillains[] = { "MARIA", "BRAD", "EWAN", "WIZARD", "JESTER" };
		for (uint i = 0; i < ARRAYSIZE(kNo); i++)
			_profile.setKey(kNo[i], "Game", "No");
		_profile.setKey("Screaming", "Game", "Yes");
		_profile.setKey("Whodunit", "Game", kVillains[_randomSource.getRandomNumber(4)]);
		int crest[4] = { 1, 2, 3, 4 };
		for (uint k = 0; k < 5; k++) {
			const uint a = _randomSource.getRandomNumber(3);
			const uint b = _randomSource.getRandomNumber(3);
			SWAP(crest[a], crest[b]);
		}
		for (uint i = 0; i < 4; i++)
			_profile.setKey(Common::String::format("CrestSequence%u", i), "Game", Common::String::format("%d", crest[i]));
		for (uint i = 0; i < 4; i++)
			_profile.setKey(Common::String::format("SkullCombo%u", i), "Game", Common::String::format("%u", _randomSource.getRandomNumber(3)));
		return;
	}
	// 0x42DBC0, written to the profile's Game section as 0x42F3A0 names
	// them: the puzzles' flags, the clock at 12:00, the grave (0-8), the
	// strong box (0-3), the four levers' aliases (0-3, each once), the
	// villain and the artifact.
	static const char *const kYes[] = { "MoaningActive", "SheriffWaiting" };
	static const char *const kNo[] = { "HotelHallDoor", "SheriffPuzzle", "GummyPuzzle", "TunnelLit", "VaultOpen", "BagsRandomized" };
	static const char *const kVillains[] = { "ARTIE", "ICDOUBLE", "JENNY", "SHERIFF", "GUMMY" };
	static const char *const kArtifacts[] = { "Bowl", "Deer", "Vase" };
	for (uint i = 0; i < ARRAYSIZE(kYes); i++)
		_profile.setKey(kYes[i], "Game", "Yes");
	for (uint i = 0; i < ARRAYSIZE(kNo); i++)
		_profile.setKey(kNo[i], "Game", "No");
	_profile.setKey("ClockHour", "Game", "12");
	_profile.setKey("ClockMinute", "Game", "0");
	_profile.setKey("GraveLocation", "Game", Common::String::format("%u", _randomSource.getRandomNumber(8)));
	_profile.setKey("StrongBox", "Game", Common::String::format("%u", _randomSource.getRandomNumber(3)));
	// Each lever draws until it differs from those before it.
	uint levers[4];
	for (uint i = 0; i < 4; i++) {
		bool again;
		do {
			levers[i] = _randomSource.getRandomNumber(3);
			again = false;
			for (uint k = 0; k < i; k++)
				again = again || levers[k] == levers[i];
		} while (again);
		_profile.setKey(Common::String::format("LeverAlias%u", i), "Game", Common::String::format("%u", levers[i]));
	}
	_profile.setKey("Whodunit", "Game", kVillains[_randomSource.getRandomNumber(4)]);
	_profile.setKey("ArtifactType", "Game", kArtifacts[_randomSource.getRandomNumber(2)]);
}

bool TerraglyphEngine::getGameFlag(const Common::String &key) const {
	return getGameString(key) == "Yes";
}

int TerraglyphEngine::getGameInt(const Common::String &key) const {
	return atoi(getGameString(key).c_str());
}

Common::String TerraglyphEngine::getGameString(const Common::String &key) const {
	Common::String v;
	return _profile.getKey(key, "Game", v) ? v : Common::String();
}

void TerraglyphEngine::markAllMoviesSeen() {
	for (int id = 0; id < kMovieIds; id++)
		_seenMovies[id] = true;
}

void TerraglyphEngine::listPlayers(Common::Array<Common::String> &names, Common::Array<int> &slots) {
	// The saves named as Sign In can show them, by name (the original's
	// file listing); the autosave and other saves aren't players. A name
	// saved twice is the lower slot.
	names.clear();
	slots.clear();
	if (!getMetaEngine())
		return;
	SaveStateList saves = getMetaEngine()->listSaves(_targetName.c_str());
	Common::Array<Common::String> sorted;
	Common::HashMap<Common::String, int> slotOf;
	for (SaveStateList::const_iterator it = saves.begin(); it != saves.end(); ++it) {
		const Common::String name = it->getDescription();
		const int slot = it->getSaveSlot();
		if (slot == getAutosaveSlot() || !SignInRoom::isPlayerName(name))
			continue;
		int known;
		if (slotOf.tryGetVal(name, known)) {
			slotOf[name] = MIN(known, slot);
			continue;
		}
		slotOf[name] = slot;
		sorted.push_back(name);
	}
	Common::sort(sorted.begin(), sorted.end());
	for (uint i = 0; i < sorted.size(); i++) {
		names.push_back(sorted[i]);
		slots.push_back(slotOf[sorted[i]]);
	}
}

void TerraglyphEngine::signIn(const Common::String &name, int slot) {
	// Game +0x16C. A new player takes the first free slot after the
	// autosave's.
	_playerName = name;
	if (slot < 0 && getMetaEngine()) {
		SaveStateList saves = getMetaEngine()->listSaves(_targetName.c_str());
		const int last = getMetaEngine()->getMaximumSaveSlot();
		for (slot = 0; slot <= last; slot++) {
			bool used = slot == getAutosaveSlot();
			for (SaveStateList::const_iterator it = saves.begin(); it != saves.end() && !used; ++it)
				used = it->getSaveSlot() == slot;
			if (!used)
				break;
		}
		if (slot > last)
			slot = -1;
	}
	_playerSlot = slot;
	debugC(1, kDebugScript, "signed in as %s, slot %d", name.c_str(), slot);
}

void TerraglyphEngine::deletePlayer(int slot) {
	if (getMetaEngine() && !_checking)
		getMetaEngine()->removeSaveState(_targetName.c_str(), slot);
	if (slot == _playerSlot) {
		_playerSlot = -1;
		_playerName.clear();
	}
}

Common::Error TerraglyphEngine::loadGameState(int slot) {
	// A player's save signs them in; another save signs nobody in, so
	// nothing is written for it. A failed load keeps the player who was
	// signed in.
	const Common::String oldName = _playerName;
	const int oldSlot = _playerSlot;
	_playerName.clear();
	_playerSlot = -1;
	if (getMetaEngine()) {
		const Common::String name = getMetaEngine()->querySaveMetaInfos(_targetName.c_str(), slot).getDescription();
		if (slot != getAutosaveSlot() && SignInRoom::isPlayerName(name)) {
			_playerName = name;
			_playerSlot = slot;
		}
	}
	_loadingSave = true;
	const Common::Error err = Engine::loadGameState(slot);
	_loadingSave = false;
	if (err.getCode() != Common::kNoError) {
		_playerName = oldName;
		_playerSlot = oldSlot;
	}
	return err;
}

bool TerraglyphEngine::loadProfile(const Common::INIFile &profile) {
	if (!applyProfile(profile)) {
		warning("The profile names no StartRoom");
		return false;
	}
	_sound->stop();
	const Common::String room = _startRoom;
	if (!showRoom(room)) {
		warning("The profile's StartRoom %s can't be shown", room.c_str());
		return false;
	}
	updateHover(_mousePos.x, _mousePos.y);
	return true;
}

void TerraglyphEngine::checkProfile() {
	// A state in every kind the profile holds, written, read back into a new
	// game and written again; then, if "profile_check_file" names a file, an
	// original-format profile read in and written out.
	const Common::String first = _art->getRoomName(0);
	const Common::INIFile::SectionList &iniSections = _objectIni.getSections();
	Common::Array<Common::String> items;
	for (Common::INIFile::SectionList::const_iterator it = iniSections.begin(); it != iniSections.end(); ++it) {
		Common::String id;
		if (!_objectIni.getKey("ID", it->name, id))
			continue;
		id.trim();
		if (id.equalsIgnoreCase("inventoryobject"))
			items.push_back(it->name);
	}
	Common::sort(items.begin(), items.end());

	// The state: two items in their slots and a third taken and used up, 7
	// snacks, a suspect met, movies 1 and 32 seen, the first room's first
	// exit taken, its first clickable on its second state.
	showRoom(first);
	_inventory->reset();
	_seenMovies.clear();
	_takenExits.clear();
	_script->resetClickableStates();
	_profile = Common::INIFile();
	for (uint i = 0; i < 3 && i < items.size(); i++)
		_inventory->addItem(items[i]);
	if (items.size() > 2)
		_inventory->removeItem(items[2]);
	_inventory->setSnacks(7);
	_inventory->meetSuspect("ARTIE");
	_seenMovies[1] = _seenMovies[32] = true;
	for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
		if (!_currentRoom->getDestination(s).empty()) {
			_takenExits[_currentRoom->getObjectName(s)] = true;
			break;
		}
	}
	for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
		if (_currentRoom->isClickable(s)) {
			_script->setClickableState(_currentRoom->getObjectName(s), _currentRoom->getAnim(s) + "_NEXT");
			break;
		}
	}
	_startRoom = first;

	const Common::String written = getProfileText();
	logProfile("written", written);

	// Into a new game, and out again.
	_inventory->reset();
	_seenMovies.clear();
	_takenExits.clear();
	_script->resetClickableStates();
	_startRoom.clear();
	_profile = Common::INIFile();
	Common::INIFile read;
	readProfileText(written, read);
	loadProfile(read);
	const Common::String again = getProfileText();
	debugC(3, kDebugScript, "profile check round trip: %s, room %s, slots %s %s, snacks %u", again == written ? "same" : "DIFFERENT",
	       _currentRoom->getName().c_str(), _inventory->getSlot(0).c_str(), _inventory->getSlot(1).c_str(), _inventory->getSnacks());

	// An original-format profile.
	if (ConfMan.hasKey("profile_check_file")) {
		Common::FSNode node(ConfMan.getPath("profile_check_file"));
		Common::SeekableReadStream *in = node.createReadStream();
		if (!in) {
			warning("profile check: cannot open %s", node.getPath().toString().c_str());
		} else {
			Common::String text;
			while (!in->eos() && !in->err()) {
				const byte b = in->readByte();
				if (!in->eos())
					text += (char)b;
			}
			delete in;
			_inventory->reset();
			_seenMovies.clear();
			_takenExits.clear();
			_script->resetClickableStates();
			_startRoom.clear();
			Common::INIFile imported;
			readProfileText(text, imported);
			const bool ok = loadProfile(imported);
			debugC(3, kDebugScript, "profile check import: %s, room %s", ok ? "loaded" : "FAILED", _currentRoom->getName().c_str());
			logProfile("imported", getProfileText());
		}
	}

	// Back to a new game.
	_inventory->reset();
	_seenMovies.clear();
	_takenExits.clear();
	_script->resetClickableStates();
	_startRoom.clear();
	_profile = Common::INIFile();
	debugC(3, kDebugScript, "profile check: done");
}

void TerraglyphEngine::logProfile(const char *what, const Common::String &text) {
	Common::INIFile profile;
	readProfileText(text, profile);
	uint keys = 0;
	const Common::INIFile::SectionList &sections = profile.getSections();
	for (Common::INIFile::SectionList::const_iterator s = sections.begin(); s != sections.end(); ++s) {
		for (Common::INIFile::SectionKeyList::const_iterator k = s->keys.begin(); k != s->keys.end(); ++k, keys++)
			debugC(3, kDebugScript, "profile check %s [%s] %s=%s", what, s->name.c_str(), k->key.c_str(), k->value.c_str());
	}
	debugC(3, kDebugScript, "profile check %s: %u keys", what, keys);
}

} // End of namespace Terraglyph
