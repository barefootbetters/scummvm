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

#include "terraglyph/console.h"
#include "terraglyph/art_archive.h"
#include "terraglyph/inventory.h"
#include "terraglyph/debug_tools.h"
#include "terraglyph/mmfw_archive.h"
#include "terraglyph/mmfw_picture.h"
#include "terraglyph/mmfw_sound.h"
#include "terraglyph/room.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/sound.h"
#include "graphics/managed_surface.h"

namespace Terraglyph {

Console::Console() : GUI::Debugger() {
	registerCmd("mmfw_list", WRAP_METHOD(Console, Cmd_mmfwList));
	registerCmd("mmfw_info", WRAP_METHOD(Console, Cmd_mmfwInfo));
	registerCmd("pict_info", WRAP_METHOD(Console, Cmd_pictInfo));
	registerCmd("snd_info", WRAP_METHOD(Console, Cmd_sndInfo));
	// The rest are Gen 1's, and need its rooms, inventory and sound.
	if (g_engine->getGeneration() != kGen1) {
		registerCmd("pict_show", WRAP_METHOD(Console, Cmd_pictShow));
		registerCmd("snd_play", WRAP_METHOD(Console, Cmd_sndPlay));
		registerCmd("snd_stop", WRAP_METHOD(Console, Cmd_sndStop));
		return;
	}
	registerCmd("art_list", WRAP_METHOD(Console, Cmd_artList));
	registerCmd("art_info", WRAP_METHOD(Console, Cmd_artInfo));
	registerCmd("room", WRAP_METHOD(Console, Cmd_room));
	registerCmd("sound_list", WRAP_METHOD(Console, Cmd_soundList));
	registerCmd("sound_play", WRAP_METHOD(Console, Cmd_soundPlay));
	registerCmd("sound_stop", WRAP_METHOD(Console, Cmd_soundStop));
	registerCmd("movie", WRAP_METHOD(Console, Cmd_movie));
	registerCmd("inv", WRAP_METHOD(Console, Cmd_inventory));
	registerCmd("inv_add", WRAP_METHOD(Console, Cmd_inventoryAdd));
	registerCmd("inv_remove", WRAP_METHOD(Console, Cmd_inventoryRemove));
	registerCmd("profile", WRAP_METHOD(Console, Cmd_profile));
	registerCmd("game", WRAP_METHOD(Console, Cmd_game));
	registerCmd("clues", WRAP_METHOD(Console, Cmd_clues));
	registerCmd("clue", WRAP_METHOD(Console, Cmd_clue));
	registerCmd("hits", WRAP_METHOD(Console, Cmd_hits));
}

// The commands that change the game's state go through the debug tools
// (debug_tools.cpp), as the test_script verbs do.

bool Console::Cmd_game(int argc, const char **argv) {
	if (argc == 1) {
		const Common::INIFile::SectionKeyList keys = g_engine->getGameValues();
		for (Common::INIFile::SectionKeyList::const_iterator it = keys.begin(); it != keys.end(); ++it)
			debugPrintf("%s=%s\n", it->key.c_str(), it->value.c_str());
		debugPrintf("%u values\n", keys.size());
		return true;
	}
	if (argc == 2) {
		if (g_engine->hasGameValue(argv[1]))
			debugPrintf("%s=%s\n", argv[1], g_engine->getGameString(argv[1]).c_str());
		else
			debugPrintf("%s is not set (reads No, 0 or empty)\n", argv[1]);
		return true;
	}
	if (argc != 3) {
		debugPrintf("Usage: %s [Key [value]]  (lists, reads or sets a [Game] value; Yes or No for a flag)\n", argv[0]);
		return true;
	}
	if (!g_engine->debugSetGameValue(argv[1], argv[2]))
		debugPrintf("%s is not a valid key\n", argv[1]);
	return true;
}

bool Console::Cmd_clues(int argc, const char **argv) {
	// CluesFound0-4 and ClueOwners0-4 (game +0xB0, +0xD8).
	debugPrintf("villain %s\n", g_engine->getGameString("Whodunit").c_str());
	for (uint i = 0; i < 5; i++) {
		const Common::String clue = g_engine->getGameString(Common::String::format("CluesFound%u", i));
		const Common::String owner = g_engine->getGameString(Common::String::format("ClueOwners%u", i));
		debugPrintf("%u: %s from %s\n", i, clue.empty() ? "-" : clue.c_str(), owner.empty() ? "-" : owner.c_str());
	}
	return true;
}

bool Console::Cmd_clue(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: %s <SUSPECT>  (the clue that suspect gives, once)\n", argv[0]);
		return true;
	}
	if (!g_engine->debugGiveClue(argv[1]))
		debugPrintf("%s is not a suspect, or every clue slot is full\n", argv[1]);
	return true;
}

bool Console::Cmd_hits(int argc, const char **argv) {
	if (argc == 4 && !strcmp(argv[1], "at")) {
		// The sprite a click at (x, y) reaches now.
		Room *room = g_engine->getCurrentRoom();
		const int s = room ? room->hitTest(atoi(argv[2]), atoi(argv[3])) : -1;
		if (s < 0) {
			debugPrintf("nothing at %s %s\n", argv[2], argv[3]);
			return true;
		}
		debugPrintf("sprite %d: %s, object %s, label %s, destination %s, rollover %s, hit type %d\n", s,
		            getHitKindName(room->getKind(s)), room->getObjectName(s).c_str(), room->getLabel(s).c_str(),
		            room->getDestination(s).empty() ? "-" : room->getDestination(s).c_str(),
		            room->getRollover(s).empty() ? "-" : room->getRollover(s).c_str(), room->getHitType(s));
		return true;
	}
	if (argc > 2 || (argc == 2 && strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
		debugPrintf("Usage: %s [on|off]  (the hit overlay); %s at <x> <y>  (the sprite a click there reaches)\n", argv[0], argv[0]);
		return true;
	}
	g_engine->setHitOverlay(argc == 1 ? !g_engine->getHitOverlay() : !strcmp(argv[1], "on"));
	debugPrintf("hits %s\n", g_engine->getHitOverlay() ? "on" : "off");
	return true;
}

bool Console::Cmd_profile(int argc, const char **argv) {
	// The player profile as a save would hold it (the original's <name>.sav).
	debugPrintf("%s", g_engine->getProfileText().c_str());
	return true;
}

bool Console::Cmd_inventory(int argc, const char **argv) {
	const Inventory *inv = g_engine->getInventory();
	if (!inv) {
		debugPrintf("No inventory yet\n");
		return true;
	}
	for (uint i = 0; i < Inventory::kSlotCount; i++)
		debugPrintf("slot %u: %s\n", i, inv->getSlot(i).empty() ? "-" : inv->getSlot(i).c_str());
	debugPrintf("cursor %s, toolbar state %d at x %d\n", inv->getCursor().c_str(), inv->getState(), inv->getVanX());
	return true;
}

bool Console::Cmd_inventoryAdd(int argc, const char **argv) {
	if (argc < 2) {
		debugPrintf("Usage: %s <OBJ name>  (puts an inventory object in the first free slot)\n", argv[0]);
		return true;
	}
	if (!g_engine->debugAddItem(argv[1]))
		debugPrintf("%s is not an inventory object, or no slot is free\n", argv[1]);
	return true;
}

bool Console::Cmd_inventoryRemove(int argc, const char **argv) {
	if (argc < 2) {
		debugPrintf("Usage: %s <OBJ name>  (takes an item out of its slot)\n", argv[0]);
		return true;
	}
	if (!g_engine->debugRemoveItem(argv[1]))
		debugPrintf("%s is not in a slot\n", argv[1]);
	return true;
}

bool Console::Cmd_soundList(int argc, const char **argv) {
	const Sound *sound = g_engine->getSound();
	if (!sound) {
		debugPrintf("No sound files are open\n");
		return true;
	}
	static const char *const kFiles[] = { "sfx", "voice", "music" };
	const Common::String prefix = argc > 1 ? argv[1] : "";
	uint shown = 0;
	for (uint f = 0; f < Sound::kFileCount; f++) {
		const Common::Array<SoundArchive::Clip> &clips = sound->getArchive((Sound::File)f).getClips();
		for (uint i = 0; i < clips.size(); i++) {
			const SoundArchive::Clip &c = clips[i];
			if (!c.name.hasPrefixIgnoreCase(prefix))
				continue;
			const uint32 ms = (uint32)((uint64)c.dataSize * 1000 / (c.rate * c.channels * (c.bits / 8)));
			debugPrintf("%-5s %-48s %5u Hz %u ch %2u bit %6u ms%s\n", kFiles[f], c.name.c_str(), c.rate, c.channels,
			            c.bits, ms, c.loop ? " loop" : "");
			shown++;
		}
	}
	debugPrintf("%u clips\n", shown);
	return true;
}

bool Console::Cmd_soundPlay(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: %s <Section.Clip>; sound_list lists them\n", argv[0]);
		return true;
	}
	Sound *sound = g_engine->getSound();
	if (!sound || !sound->play(argv[1]))
		debugPrintf("%s is not in Sfx.dat, Voice.dat or Music.dat\n", argv[1]);
	return true;
}

bool Console::Cmd_movie(int argc, const char **argv) {
	if (argc < 2) {
		debugPrintf("Usage: %s <id>  (plays BK.<id>, then returns to the game)\n", argv[0]);
		return true;
	}
	if (!g_engine->playMovie(atoi(argv[1])))
		debugPrintf("Movie %s could not be played\n", argv[1]);
	return false;
}

bool Console::Cmd_soundStop(int argc, const char **argv) {
	Sound *sound = g_engine->getSound();
	if (sound)
		sound->stop();
	return true;
}

Console::~Console() {
}

bool Console::Cmd_artList(int argc, const char **argv) {
	const ArtArchive *art = g_engine->getArt();
	if (!art) {
		debugPrintf("No art file is open\n");
		return true;
	}

	const Common::String prefix = argc > 1 ? argv[1] : "";
	uint shown = 0;
	for (const ArtName &n : art->getNames()) {
		if (n.getType() == kArtAnim || !n.name.hasPrefixIgnoreCase(prefix))
			continue;

		uint32 offset = 0, size = 0;
		art->getSpan(n.name, offset, size);
		debugPrintf("%-6s %4u  %-40s 0x%08x %8u\n", n.getType() == kArtRoom ? "room" : "object",
		            n.getIndex(), n.name.c_str(), offset, size);
		shown++;
	}
	debugPrintf("%u of %u rooms and objects\n", shown, art->getRoomCount() + art->getObjectCount());
	return true;
}

bool Console::Cmd_artInfo(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: %s <ROOM_, OBJ_ or ANIM_ name>\n", argv[0]);
		return true;
	}

	const ArtArchive *art = g_engine->getArt();
	if (!art) {
		debugPrintf("No art file is open\n");
		return true;
	}

	ArtName n;
	n.name = argv[1];
	if (!art->findName(n.name, n.id)) {
		debugPrintf("%s is not in the art file\n", argv[1]);
		return true;
	}

	if (n.getType() == kArtAnim) {
		// The owner field keeps only the low 8 bits of the object index, so
		// the object comes from context, not from the id.
		debugPrintf("ANIM id 0x%08x: owner object index & 0xFF = %u, sequence %u\n",
		            n.id, (n.id >> 20) & 0xFF, n.id & 0x3FFFF);
		return true;
	}

	uint32 offset = 0, size = 0;
	art->getSpan(n.name, offset, size);
	debugPrintf("%s id 0x%08x: index %u, offset 0x%08x, %u bytes\n",
	            n.getType() == kArtRoom ? "ROOM" : "OBJ", n.id, n.getIndex(), offset, size);
	return true;
}

// The Gen 2 archive the commands name: one the engine has open, else the file
// opened for the command, through the search path or as a full path, so a
// Gen 1 launch can look into Jinx's archives too. A name with a path in it
// that is a file on disk opens only as that file, so the search path's
// "cannot open" warning doesn't precede a successful open. Returns nullptr
// after saying why.
static const MmfwArchive *findMmfw(Console &console, const char *name, MmfwArchive &scratch) {
	const MmfwArchive *a = g_engine->getMmfw(name);
	if (a)
		return a;
	const Common::String str(name);
	const Common::FSNode node(Common::Path(name, Common::Path::kNativeSeparator));
	const bool isFile = node.exists() && !node.isDirectory();
	if (isFile && (str.contains('/') || str.contains('\\') || str.contains(':'))) {
		if (scratch.open(node))
			return &scratch;
	} else {
		if (scratch.open(Common::Path(name)))
			return &scratch;
		if (isFile && scratch.open(node))
			return &scratch;
	}
	console.debugPrintf("%s is not an open or readable MMFW archive (see the log for why)\n", name);
	return nullptr;
}

bool Console::Cmd_mmfwList(int argc, const char **argv) {
	if (argc != 2 && argc != 3) {
		debugPrintf("Usage: %s <archive> [prefix]  (an .MMF, .MMP or .MMA by file name or full path)\n", argv[0]);
		return true;
	}

	MmfwArchive scratch;
	const MmfwArchive *a = findMmfw(*this, argv[1], scratch);
	if (!a)
		return true;

	const Common::String prefix = argc > 2 ? argv[2] : "";
	uint shown = 0;
	for (uint i = 0; i < a->getMemberCount(); i++) {
		const MmfwArchive::Member &m = a->getMemberAt(i);
		if (!m.name.hasPrefixIgnoreCase(prefix))
			continue;
		debugPrintf("%5u  %-32s 0x%08x %9u\n", i, m.name.c_str(), m.offset, m.size);
		shown++;
	}
	debugPrintf("%u of %u members (%s, ID 0x%04x)\n", shown, a->getMemberCount(), a->getTag().c_str(), a->getArchiveId());
	return true;
}

bool Console::Cmd_mmfwInfo(int argc, const char **argv) {
	if (argc != 3) {
		debugPrintf("Usage: %s <archive> <member name>\n", argv[0]);
		return true;
	}

	MmfwArchive scratch;
	const MmfwArchive *a = findMmfw(*this, argv[1], scratch);
	if (!a)
		return true;

	const int i = a->findMember(argv[2]);
	if (i < 0) {
		debugPrintf("%s is not in %s\n", argv[2], a->getFileName().c_str());
		return true;
	}
	const MmfwArchive::Member &m = a->getMemberAt(i);
	debugPrintf("%s: member %d of %u in %s (%s, %s, ID 0x%04x), offset 0x%08x, %u bytes\n", m.name.c_str(), i,
	            a->getMemberCount(), a->getFileName().c_str(), a->getTag().c_str(),
	            a->isBigEndian() ? "big-endian" : "little-endian", a->getArchiveId(), m.offset, m.size);
	return true;
}

// The picture a pict_ command names. Its archive is found as findMmfw() finds
// it; one opened for the command keeps its pictures in @p scratchPictures.
static const MmfwPictures *findPicture(Console &console, int argc, const char **argv, MmfwArchive &scratch,
                                       MmfwPictures &scratchPictures, int &index) {
	if (argc != 3) {
		console.debugPrintf("Usage: %s <archive> <picture>  (an .MMP by file name or full path; mmfw_list lists its pictures)\n", argv[0]);
		return nullptr;
	}
	const MmfwArchive *a = findMmfw(console, argv[1], scratch);
	if (!a)
		return nullptr;
	const MmfwPictures *pictures = g_engine->getPictures(a);
	if (!pictures && a == &scratch && scratchPictures.open())
		pictures = &scratchPictures;
	if (!pictures) {
		console.debugPrintf("%s has no readable pictures (see the log for why)\n", a->getFileName().c_str());
		return nullptr;
	}
	index = a->findMember(argv[2]);
	if (index < 0) {
		console.debugPrintf("%s is not in %s\n", argv[2], a->getFileName().c_str());
		return nullptr;
	}
	return pictures;
}

bool Console::Cmd_pictInfo(int argc, const char **argv) {
	MmfwArchive scratch;
	MmfwPictures scratchPictures(scratch);
	int index;
	const MmfwPictures *pictures = findPicture(*this, argc, argv, scratch, scratchPictures, index);
	if (!pictures)
		return true;

	static const char *const kAlpha[] = { "opaque", "on or off alpha", "partial alpha", "alpha 3" };
	const MmfwPictures::Info &info = pictures->getInfo(index);
	const MmfwArchive::Member &m = pictures->getArchive().getMemberAt(index);
	Common::String palette = "no palette";
	if (info.palette == 1)
		palette = "its own palette";
	else if (info.palette >= 2)
		palette = Common::String::format("shared palette %u", info.palette - 2);
	debugPrintf("%s: picture %d of %u in %s, %ux%u, %s, %s, %s, %s (flags 0x%02x)\n", m.name.c_str(), index, pictures->getCount(),
	            pictures->getArchive().getFileName().c_str(), info.width, info.height,
	            (info.flags & MmfwPictures::kFlag8Bit) ? "8-bit" : "32-bit", palette.c_str(),
	            (info.flags & MmfwPictures::kFlagRowTable) ? "row table" : "flat",
	            kAlpha[(info.flags & MmfwPictures::kFlagAlphaMask) >> 2], info.flags);
	if (info.unpackedSize)
		debugPrintf("%u bytes, %u decompressed\n", m.size, info.unpackedSize);
	else
		debugPrintf("%u bytes, not compressed\n", m.size);

	Graphics::ManagedSurface surface;
	if (pictures->decode(index, surface))
		debugPrintf("md5 %s\n", hashRgba(surface.rawSurface()).c_str());
	else
		debugPrintf("It cannot be decoded (see the log for why)\n");
	return true;
}

bool Console::Cmd_pictShow(int argc, const char **argv) {
	MmfwArchive scratch;
	MmfwPictures scratchPictures(scratch);
	int index;
	const MmfwPictures *pictures = findPicture(*this, argc, argv, scratch, scratchPictures, index);
	if (!pictures)
		return true;
	if (!g_engine->showPicture(*pictures, index)) {
		debugPrintf("%s cannot be decoded (see the log for why)\n", argv[2]);
		return true;
	}
	// Close the console, so the picture is seen.
	return false;
}

// The sound a snd_ command names, found as findPicture() finds a picture.
static const MmfwSounds *findSound(Console &console, int argc, const char **argv, MmfwArchive &scratch,
                                   MmfwSounds &scratchSounds, int &index) {
	if (argc != 3) {
		console.debugPrintf("Usage: %s <archive> <sound>  (an .MMA by file name or full path; mmfw_list lists its sounds)\n", argv[0]);
		return nullptr;
	}
	const MmfwArchive *a = findMmfw(console, argv[1], scratch);
	if (!a)
		return nullptr;
	const MmfwSounds *sounds = g_engine->getSounds(a);
	if (!sounds && a == &scratch && scratchSounds.open())
		sounds = &scratchSounds;
	if (!sounds) {
		console.debugPrintf("%s has no readable sounds (see the log for why)\n", a->getFileName().c_str());
		return nullptr;
	}
	index = a->findMember(argv[2]);
	if (index < 0) {
		console.debugPrintf("%s is not in %s\n", argv[2], a->getFileName().c_str());
		return nullptr;
	}
	return sounds;
}

bool Console::Cmd_sndInfo(int argc, const char **argv) {
	MmfwArchive scratch;
	MmfwSounds scratchSounds(scratch);
	int index;
	const MmfwSounds *sounds = findSound(*this, argc, argv, scratch, scratchSounds, index);
	if (!sounds)
		return true;

	static const char *const kCodecs[] = { "raw", "DPCM", "compressed", "unknown codec" };
	const MmfwSounds::Info &info = sounds->getInfo(index);
	const MmfwArchive::Member &m = sounds->getArchive().getMemberAt(index);
	const uint32 ms = (uint32)((uint64)info.getLength() * 1000 / info.getRate());
	debugPrintf("%s: sound %d of %u in %s, %s, %u Hz, %s, %u.%03u seconds (flags 0x%02x)\n", m.name.c_str(), index, sounds->getCount(),
	            sounds->getArchive().getFileName().c_str(), kCodecs[info.codec], info.getRate(),
	            info.getChannels() == 2 ? "stereo" : "mono", ms / 1000, ms % 1000, info.flags);
	debugPrintf("%u bytes, %u of them lip sync, %u decoded\n", m.size, info.lipSyncSize, info.decodedSize);

	Common::Array<int16> samples;
	if (sounds->decode(index, samples))
		debugPrintf("md5 %s\n", hashSamples(samples).c_str());
	else
		debugPrintf("It cannot be decoded (see the log for why)\n");
	return true;
}

bool Console::Cmd_sndPlay(int argc, const char **argv) {
	MmfwArchive scratch;
	MmfwSounds scratchSounds(scratch);
	int index;
	const MmfwSounds *sounds = findSound(*this, argc, argv, scratch, scratchSounds, index);
	if (!sounds)
		return true;
	if (!g_engine->playSound(*sounds, index)) {
		debugPrintf("%s cannot be decoded (see the log for why)\n", argv[2]);
		return true;
	}
	// Close the console: it pauses the sound while it is open.
	return false;
}

bool Console::Cmd_sndStop(int argc, const char **argv) {
	g_engine->stopSound();
	return true;
}

bool Console::Cmd_room(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: %s <ROOM_ name>; art_list ROOM_ lists them\n", argv[0]);
		return true;
	}

	if (!g_engine->isRoomName(argv[1])) {
		debugPrintf("%s is not a room\n", argv[1]);
		return true;
	}
	if (!g_engine->debugGotoRoom(argv[1]))
		debugPrintf("%s could not be drawn\n", argv[1]);
	return true;
}

} // End of namespace Terraglyph
