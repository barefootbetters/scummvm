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

#include "terraglyph/audio/sound.h"
#include "terraglyph/console.h"
#include "terraglyph/debugger/tools.h"
#include "terraglyph/formats/art_archive.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/mmfw/anim.h"
#include "terraglyph/mmfw/film.h"
#include "terraglyph/mmfw/picture.h"
#include "terraglyph/mmfw/room.h"
#include "terraglyph/mmfw/script.h"
#include "terraglyph/mmfw/sound.h"
#include "terraglyph/terraglyph.h"
#include "common/endian.h"
#include "common/util.h"
#include "graphics/managed_surface.h"

namespace Terraglyph {

Console::Console() : GUI::Debugger() {
	registerCmd("mmfw_list", WRAP_METHOD(Console, Cmd_mmfwList));
	registerCmd("mmfw_info", WRAP_METHOD(Console, Cmd_mmfwInfo));
	registerCmd("pict_info", WRAP_METHOD(Console, Cmd_pictInfo));
	registerCmd("snd_info", WRAP_METHOD(Console, Cmd_sndInfo));
	registerCmd("film_info", WRAP_METHOD(Console, Cmd_filmInfo));
	// The rest are Gen 1's, and need its rooms, inventory and sound.
	if (g_engine->getGeneration() != kGen1) {
		registerCmd("pict_show", WRAP_METHOD(Console, Cmd_pictShow));
		registerCmd("snd_play", WRAP_METHOD(Console, Cmd_sndPlay));
		registerCmd("snd_stop", WRAP_METHOD(Console, Cmd_sndStop));
		registerCmd("mms_list", WRAP_METHOD(Console, Cmd_mmsList));
		registerCmd("mms_info", WRAP_METHOD(Console, Cmd_mmsInfo));
	registerCmd("mystery", WRAP_METHOD(Console, Cmd_mystery));
	registerCmd("seq_play", WRAP_METHOD(Console, Cmd_seqPlay));
	registerCmd("film_play", WRAP_METHOD(Console, Cmd_filmPlay));
	registerCmd("scene_go", WRAP_METHOD(Console, Cmd_sceneGo));
	registerCmd("item_give", WRAP_METHOD(Console, Cmd_itemGive));
	registerCmd("snack_give", WRAP_METHOD(Console, Cmd_snackGive));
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

bool Console::Cmd_filmInfo(int argc, const char **argv) {
	if (argc != 3) {
		debugPrintf("Usage: %s <archive> <film>  (an .MMF by file name or full path; mmfw_list lists its films)\n", argv[0]);
		return true;
	}
	MmfwArchive scratch;
	MmfwFilms scratchFilms(scratch);
	const MmfwArchive *a = findMmfw(*this, argv[1], scratch);
	if (!a)
		return true;
	const MmfwFilms *films = g_engine->getFilms(a);
	if (!films && a == &scratch && scratchFilms.open())
		films = &scratchFilms;
	if (!films) {
		debugPrintf("%s has no readable films (see the log for why)\n", a->getFileName().c_str());
		return true;
	}
	const int index = a->findMember(argv[2]);
	if (index < 0) {
		debugPrintf("%s is not in %s\n", argv[2], a->getFileName().c_str());
		return true;
	}

	static const char *const kVolumes[] = { "dialog", "dialog", "effects", "music" };
	const MmfwFilms::Info &info = films->getInfo(index);
	const MmfwFilms::Facts f = films->readFacts(index);
	debugPrintf("%s: film %d of %u in %s, %u bytes\n", a->getMemberAt(index).name.c_str(), index, films->getCount(), a->getFileName().c_str(),
	            a->getMemberAt(index).size);
	for (uint k = 0; k < info.tracks.size(); k++)
		debugPrintf("track %u: %s, %u Hz, %s, at the %s volume\n", k, info.isDpcm(k) ? "DPCM" : "raw", info.getRate(k),
		            info.getChannels(k) == 2 ? "stereo" : "mono", kVolumes[MIN<uint>(k, ARRAYSIZE(kVolumes) - 1)]);
	if (!f.fault.empty()) {
		debugPrintf("It cannot be decoded: %s\n", f.fault.c_str());
		return true;
	}
	debugPrintf("%u frames, %u.%03u seconds\n", f.frames, f.length / 1000, f.length % 1000);
	debugPrintf("its sounds, as track@frame: %s\n", f.sounds.empty() ? "none" : f.sounds.c_str());
	debugPrintf("md5 of its pictures %s, of its last frame %s, of its tracks %s\n", f.pictures.c_str(), f.last.c_str(), f.audio.c_str());
	return true;
}

bool Console::Cmd_filmPlay(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: film_play <film>  (mmfw_list lists an .MMF's films)\n");
		debugPrintf("Plays a film in place of the open room, the Game Center. Escape stops it.\n");
		return true;
	}
	MmfwRoom *room = g_engine->getGen2Room();
	if (!room) {
		debugPrintf("No room is open: film_play works in the Game Center, scene 12.\n");
		return true;
	}
	for (const MmfwArchive *a : g_engine->getMmfwArchives()) {
		const MmfwFilms *films = g_engine->getFilms(a);
		const int index = films ? a->findMember(argv[1]) : -1;
		if (index < 0)
			continue;
		debugC(1, kDebugScript, "Debug: film_play %s in %s", a->getMemberAt(index).name.c_str(), room->getName().c_str());
		const Common::String fault = room->playFilmAlone(*films, index, g_engine->getTotalPlayTime());
		if (fault.empty())
			return false; // the console closes, and it plays
		debugPrintf("%s isn't played: %s\n", a->getMemberAt(index).name.c_str(), fault.c_str());
		return true;
	}
	debugPrintf("There is no film named %s in the open archives.\n", argv[1]);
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

// The Gen 2 scripts' objects (WP-151).

static const MmfwScripts *getScriptsOrSay(Console &console) {
	const MmfwScripts *sc = g_engine->getScripts();
	if (!sc)
		console.debugPrintf("No scripts are open (see the log for why)\n");
	return sc;
}

bool Console::Cmd_mmsList(int argc, const char **argv) {
	if (argc > 2) {
		debugPrintf("Usage: %s [type]  (lists the scripts' objects, or those of one type)\n", argv[0]);
		return true;
	}
	const MmfwScripts *sc = getScriptsOrSay(*this);
	if (!sc)
		return true;
	uint shown = 0;
	for (uint i = 0; i < sc->getCount(); i++) {
		const MmfwScripts::Object &o = sc->getObject(i);
		const Common::String &type = sc->getTypeName(o.type);
		if (argc == 2 && !type.equalsIgnoreCase(argv[1]))
			continue;
		debugPrintf("%5u  %-36s %-24s %5u x %3u\n", i, o.name.c_str(), type.c_str(), o.records, sc->getTypeSize(o.type));
		shown++;
	}
	debugPrintf("%u of %u objects in %s\n", shown, sc->getCount(), sc->getArchive().getFileName().c_str());
	return true;
}

bool Console::Cmd_mystery(int argc, const char **argv) {
	// WP-156: the signed-in player's mystery, from the slots 0x4013E0 writes.
	if (argc != 1) {
		debugPrintf("Usage: %s  (the signed-in player's level, culprit and clues)\n", argv[0]);
		return true;
	}
	const MmfwScripts *sc = getScriptsOrSay(*this);
	if (!sc)
		return true;
	if (g_engine->getPlayerName().empty()) {
		debugPrintf("Nobody is signed in\n");
		return true;
	}
	const uint32 *s = g_engine->getGen2State().slots;
	// 0x4013E0 writes 5 to slot 8; a new player's is 0.
	if (s[8] != 5) {
		debugPrintf("%s has no mystery yet: one is drawn when a level is chosen\n", g_engine->getPlayerName().c_str());
		return true;
	}
	Common::String summary;
	const Common::Array<MmfwClue> clues = MmfwMystery::loadClues(*sc, summary);
	const int32 level = (int32)s[MmfwMystery::kSlotLevel], culprit = (int32)s[MmfwMystery::kSlotCulprit];
	const auto suspectName = [](int32 k) {
		return k >= 0 && k < MmfwMystery::kSuspects ? MmfwMystery::kSuspectNames[k] : k == MmfwMystery::kFinalSuspect ? "the treasure" : "?";
	};
	debugPrintf("%s, slot %d: level %d %s, culprit %d %s\n", g_engine->getPlayerName().c_str(), g_engine->getPlayerSlot(), level,
	            level >= 0 && level < MmfwMystery::kLevels ? MmfwMystery::kLevelNames[level] : "?", culprit, suspectName(culprit));
	for (uint k = 0; k < MmfwMystery::kClues; k++) {
		const int32 id = (int32)s[MmfwMystery::kSlotFirstClue + k];
		const MmfwClue *clue = nullptr;
		for (const MmfwClue &c : clues)
			clue = !clue && c.id == id ? &c : clue;
		if (!clue) {
			debugPrintf("  clue %u: %d, not in the ClueList\n", k + 1, id);
			continue;
		}
		debugPrintf("  clue %u: %d %s, %s's%s\n", k + 1, id, sc->getObject(clue->object).name.c_str(), suspectName(clue->suspect),
		            clue->suspect != culprit ? ", a red herring" : "");
	}
	for (const MmfwClue &c : clues) {
		if (c.suspect == MmfwMystery::kFinalSuspect)
			debugPrintf("  final: %d %s\n", c.id, sc->getObject(c.object).name.c_str());
	}
	debugPrintf("  slots 14-20: %u %u %u %u %u %u %u (%s)\n", s[14], s[15], s[16], s[17], s[18], s[19], s[20], summary.c_str());
	return true;
}

bool Console::Cmd_mmsInfo(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: %s <object>  (a name, any case, or an index)\n", argv[0]);
		return true;
	}
	const MmfwScripts *sc = getScriptsOrSay(*this);
	if (!sc)
		return true;
	int index = sc->findObject(argv[1]);
	if (index < 0 && Common::isDigit(argv[1][0]) && (uint)atoi(argv[1]) < sc->getCount())
		index = atoi(argv[1]);
	if (index < 0) {
		debugPrintf("No object %s\n", argv[1]);
		return true;
	}

	const MmfwScripts::Object &o = sc->getObject(index);
	const Common::String &type = sc->getTypeName(o.type);
	debugPrintf("%s: object %d, a %s, %u records of %u bytes, %u strings after them\n", o.name.c_str(), index, type.c_str(),
	            o.records, sc->getTypeSize(o.type), o.strings);
	const auto objectName = [sc](int32 v) {
		const int t = sc->resolveObject(v);
		return v == 0 ? Common::String("none") : t < 0 ? Common::String::format("%d, outside this archive", v)
		                                             : Common::String::format("object %d %s", t, sc->getObject(t).name.c_str());
	};

	if (type == "MummyApplication") {
		for (uint k = 0; k < 51; k++)
			debugPrintf("  0x%02x  %s\n", 4 * k, objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 4 * k)).c_str());
	} else if (type == "MainMenuScene") {
		MmfwScripts::MainMenuScene m;
		sc->getMainMenuScene(index, m);
		debugPrintf("  background  %s\n", g_engine->describeResource(m.background.value, true).c_str());
		debugPrintf("  music       %s\n", g_engine->describeResource(m.music.value, false).c_str());
		debugPrintf("  sound       %s\n", g_engine->describeResource(m.sounds[0].value, false).c_str());
		debugPrintf("  sound       %s\n", g_engine->describeResource(m.sounds[1].value, false).c_str());
		debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 16)).c_str());
	} else if (type == "ThreeStateButton") {
		Common::Array<MmfwScripts::ThreeStateButton> buttons;
		sc->getButtons(index, buttons);
		for (uint r = 0; r < buttons.size(); r++) {
			const MmfwScripts::ThreeStateButton &b = buttons[r];
			debugPrintf("  %u: id %u, layer %u, at (%d, %d), cursor 0x%x\n", r, b.id, b.layer, b.x, b.y, b.cursor);
			debugPrintf("     at rest  %s\n", g_engine->describeResource(b.pictures[0].value, true).c_str());
			debugPrintf("     under the mouse  %s\n", g_engine->describeResource(b.pictures[1].value, true).c_str());
			debugPrintf("     pressed  %s\n", g_engine->describeResource(b.pictures[2].value, true).c_str());
		}
	} else if (type == "Picture") {
		Common::Array<MmfwScripts::Picture> pictures;
		sc->getPictures(index, pictures);
		for (uint r = 0; r < pictures.size(); r++)
			debugPrintf("  %u: %s, at (%d, %d), layer %u\n", r, g_engine->describeResource(pictures[r].picture.value, true).c_str(),
			            pictures[r].x, pictures[r].y, pictures[r].layer);
	} else if (type == "CursorSet") {
		Common::Array<int> cursors;
		sc->getCursorSet(index, cursors);
		for (uint r = 0; r < cursors.size(); r++)
			debugPrintf("  %u: %s\n", r, objectName((int32)READ_LE_UINT32(sc->getRecord(index, r))).c_str());
	} else if (type == "Cursor") {
		MmfwScripts::Cursor c;
		if (sc->getCursor(index, c)) {
			debugPrintf("  id %u, %s, hotspot (%d, %d), frame time %u, field 0x10 0x%08x\n", c.id,
			            c.id >= MmfwScripts::kFirstAnimatedCursor ? "animated" : "still", c.hotX, c.hotY, c.frameTime, c.field10);
			debugPrintf("  pictures  %s\n", objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 12)).c_str());
		}
	} else if (type == "RawPicture" || type == "PictureList") {
		Common::Array<MmfwScripts::Resource> pictures;
		sc->getRawPictures(index, pictures);
		for (uint r = 0; r < pictures.size(); r++)
			debugPrintf("  %u: %s\n", r, g_engine->describeResource(pictures[r].value, true).c_str());
	} else if (type == "Sound") {
		Common::Array<MmfwScripts::Resource> sounds;
		sc->getSounds(index, sounds);
		for (uint r = 0; r < sounds.size(); r++)
			debugPrintf("  %u: %s\n", r, g_engine->describeResource(sounds[r].value, false).c_str());
	} else if (type == "QuitScene") {
		MmfwScripts::QuitScene q;
		if (sc->getQuitScene(index, q)) {
			debugPrintf("  background  %s\n", g_engine->describeResource(q.background.value, true).c_str());
			debugPrintf("  0x04        %s (not read)\n", g_engine->describeResource(q.field4.value, false).c_str());
			debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 8)).c_str());
			debugPrintf("  animation   %s\n", objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 12)).c_str());
			debugPrintf("  Yes goes to scene %u\n", q.exitScene);
		}
	} else if (type == "SoundScene") {
		// WP-154: SceneSoundMenu's fields (0x45A840).
		MmfwScripts::SoundScene s;
		if (sc->getSoundScene(index, s)) {
			const byte *r = sc->getRecord(index, 0);
			debugPrintf("  background  %s\n", g_engine->describeResource(s.background.value, true).c_str());
			debugPrintf("  0x04        %s (not read: no music plays)\n", g_engine->describeResource(s.field4.value, false).c_str());
			debugPrintf("  effects     %s, played when the effects knob is let go\n", g_engine->describeResource(s.effects.value, false).c_str());
			debugPrintf("  dialog      %s, played when the dialog knob is let go\n", g_engine->describeResource(s.dialog.value, false).c_str());
			debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(r + 16)).c_str());
			debugPrintf("  music       %s, sets music_volume as it moves\n", objectName((int32)READ_LE_UINT32(r + 20)).c_str());
			debugPrintf("  dialog      %s, sets speech_volume when let go\n", objectName((int32)READ_LE_UINT32(r + 24)).c_str());
			debugPrintf("  effects     %s, sets sfx_volume when let go\n", objectName((int32)READ_LE_UINT32(r + 28)).c_str());
		}
	} else if (type == "Slider") {
		MmfwScripts::Slider s;
		if (sc->getSlider(index, s)) {
			debugPrintf("  layer %u (not read), groove (%d, %d) to (%d, %d), cursor %u\n", s.layer, s.x0, s.y0, s.x1, s.y1, s.cursor);
			debugPrintf("  knob  %s\n", g_engine->describeResource(s.knob.value, true).c_str());
		}
	} else if (type == "SignInScene") {
		// WP-155: SceneSignIn's fields (0x44E870).
		static const char *const kLines[] = { "opening line", "name prompt", "done prompt", "saved-game prompt", "Play's line", "Quit's line" };
		MmfwScripts::SignInScene s;
		if (sc->getSignInScene(index, s)) {
			const byte *r = sc->getRecord(index, 0);
			debugPrintf("  background  %s\n", g_engine->describeResource(s.background.value, true).c_str());
			debugPrintf("  music       %s, on the first Sign In since the start\n", g_engine->describeResource(s.music.value, false).c_str());
			debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(r + 8)).c_str());
			debugPrintf("  name        %s\n", objectName((int32)READ_LE_UINT32(r + 12)).c_str());
			debugPrintf("  list        %s\n", objectName((int32)READ_LE_UINT32(r + 16)).c_str());
			debugPrintf("  letters     %s\n", objectName((int32)READ_LE_UINT32(r + 20)).c_str());
			debugPrintf("  click       %s\n", g_engine->describeResource(s.click.value, false).c_str());
			for (uint k = 0; k < MmfwScripts::kSignInLines; k++)
				debugPrintf("  0x%02x        %s, %s\n", 28 + 4 * k, g_engine->describeResource(s.lines[k].value, false).c_str(), kLines[k]);
			debugPrintf("  idle        %u ms\n", s.idleTime);
		}
	} else if (type == "Letter") {
		Common::Array<MmfwScripts::Letter> letters;
		sc->getLetters(index, letters);
		for (uint r = 0; r < letters.size(); r++)
			debugPrintf("  %u: letter %u, %s\n", r, letters[r].id, g_engine->describeResource(letters[r].picture.value, true).c_str());
	} else if (type == "TextDisplay") {
		MmfwScripts::TextDisplay t;
		if (sc->getTextDisplay(index, t))
			debugPrintf("  layer %u, at (%d, %d), font %s\n", t.layer, t.x, t.y, objectName((int32)READ_LE_UINT32(sc->getRecord(index, 0) + 6)).c_str());
	} else if (type == "SelectableTextDisplay") {
		Common::Array<MmfwScripts::ListRow> rows;
		sc->getListRows(index, rows);
		for (uint r = 0; r < rows.size(); r++) {
			const byte *rec = sc->getRecord(index, r);
			debugPrintf("  row %u: layer %u, at (%d, %d), font %s, highlight font %s\n", r, rows[r].layer, rows[r].x, rows[r].y,
			            objectName((int32)READ_LE_UINT32(rec + 6)).c_str(), objectName((int32)READ_LE_UINT32(rec + 10)).c_str());
			debugPrintf("     selected  %s at (%d, %d)\n", g_engine->describeResource(rows[r].bar.value, true).c_str(), rows[r].barX, rows[r].barY);
		}
	} else if (type == "CharacterToLetterMap") {
		Common::Array<MmfwScripts::LetterMapEntry> map;
		sc->getLetterMap(index, map);
		Common::String line;
		for (uint r = 0; r < map.size(); r++) {
			line += Common::String::format("%s'%c' %u", r % 10 ? ", " : "  ", map[r].character >= 32 && map[r].character < 127 ? map[r].character : '?', map[r].id);
			if (r % 10 == 9 || r + 1 == map.size()) {
				debugPrintf("%s\n", line.c_str());
				line.clear();
			}
		}
	} else if (type == "LevelScene") {
		// WP-156: SceneLevelChooser's fields (0x44E330).
		MmfwScripts::LevelScene s;
		if (sc->getLevelScene(index, s)) {
			const byte *r = sc->getRecord(index, 0);
			debugPrintf("  background  %s, at layer 100\n", g_engine->describeResource(s.background.value, true).c_str());
			debugPrintf("  0x04        %s (not read: Sign In's music plays on)\n", g_engine->describeResource(s.music.value, false).c_str());
			for (uint k = 0; k < 3; k++)
				debugPrintf("  0x%02x        %s, button %u's voice (%s)\n", 8 + 4 * k, g_engine->describeResource(s.voices[k].value, false).c_str(), k,
				            MmfwMystery::kLevelNames[k]);
			debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(r + 20)).c_str());
		}
	} else if (type == "ClueList" || type == "SuspectList") {
		// WP-156: each record's object field at offset 2 (0x401BA0).
		for (uint r = 0; r < o.records && sc->getTypeSize(o.type) >= 10; r++)
			debugPrintf("  %2u: %s\n", r, objectName((int32)READ_LE_UINT32(sc->getRecord(index, r) + 2)).c_str());
	} else if (type == "ClueInformation") {
		// WP-156: the mystery reads offsets 0, 4 and 0x1C (0x4013E0).
		static const char *const kRules[] = { "any level", "Spooky only", "any but Spooky" };
		MmfwScripts::ClueInformation c;
		if (sc->getClueInformation(index, c)) {
			const byte *r = sc->getRecord(index, 0);
			const char *who = c.suspect == MmfwMystery::kFinalSuspect ? "the final clue"
			                  : c.suspect >= 0 && c.suspect < MmfwMystery::kSuspects ? MmfwMystery::kSuspectNames[c.suspect] : "?";
			debugPrintf("  clue %d, suspect %d (%s), level rule %d (%s)\n", c.id, c.suspect, who, c.rule, c.rule >= 0 && c.rule <= 2 ? kRules[c.rule] : "?");
			debugPrintf("  at rest     %s\n", g_engine->describeResource(c.pictures[0].value, true).c_str());
			debugPrintf("  pressed     %s\n", g_engine->describeResource(c.pictures[2].value, true).c_str());
			debugPrintf("  mouse over  %s\n", g_engine->describeResource(c.pictures[1].value, true).c_str());
			debugPrintf("  text        %s\n", objectName((int32)READ_LE_UINT32(r + 20)).c_str());
			debugPrintf("  voice       %s\n", g_engine->describeResource(c.voice.value, false).c_str());
		}
	} else if (type == "SuspectInformation") {
		MmfwScripts::SuspectInformation s;
		if (sc->getSuspectInformation(index, s))
			debugPrintf("  suspect %d (%s), button %d, voice %s\n", s.id,
			            s.id >= 0 && s.id < MmfwMystery::kSuspects ? MmfwMystery::kSuspectNames[s.id] : "?", s.button,
			            g_engine->describeResource(s.voice.value, false).c_str());
	} else if (type == "SuspectsAndCluesScene") {
		// WP-160: SceneSuspectsAndClues' fields (0x45D520).
		MmfwScripts::SuspectsScene s;
		if (sc->getSuspectsScene(index, s)) {
			const byte *r = sc->getRecord(index, 0);
			debugPrintf("  background  %s, at layer 100\n", g_engine->describeResource(s.background.value, true).c_str());
			debugPrintf("  music       %s (not read: the room's plays on)\n", g_engine->describeResource(s.music.value, false).c_str());
			debugPrintf("  arrival     %s\n", g_engine->describeResource(s.arrival.value, false).c_str());
			debugPrintf("  final clue  %s\n", g_engine->describeResource(s.finalArrival.value, false).c_str());
			debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(r + 16)).c_str());
			debugPrintf("  idle        %s, with the final clue %s, after %u ms\n", objectName((int32)READ_LE_UINT32(r + 20)).c_str(),
			            objectName((int32)READ_LE_UINT32(r + 24)).c_str(), s.idleTime);
		}
	} else if (type == "DiaryScene" && sc->getTypeSize(o.type) == 16 && o.records == 1) {
		// WP-163: DiaryScene's fields (0x449E70), which doesn't read 0.
		const byte *r = sc->getRecord(index, 0);
		debugPrintf("  0x00        0x%08X (not read)\n", READ_LE_UINT32(r));
		debugPrintf("  buttons     %s\n", objectName((int32)READ_LE_UINT32(r + 4)).c_str());
		debugPrintf("  animation   %s\n", objectName((int32)READ_LE_UINT32(r + 8)).c_str());
		debugPrintf("  pages       %s\n", objectName((int32)READ_LE_UINT32(r + 12)).c_str());
	} else if (type == "PageSetList" && sc->getTypeSize(o.type) == 10) {
		// WP-163: the page player reads each record's u16 at 2 as a label (0x449C50).
		for (uint k = 0; k < o.records; k++)
			debugPrintf("  page %u  label %d\n", k + 1, (int16)READ_LE_UINT16(sc->getRecord(index, k) + 2));
	} else if (isRoomType(type)) {
		// WP-157: each record as the probe's -Name prints it.
		for (uint r = 0; r < o.records && r < 200; r++)
			debugPrintf("  %3u  %s\n", r, describeRoomRecord(*sc, *g_engine, index, r).c_str());
		if (o.records > 200)
			debugPrintf("  ... %u more\n", o.records - 200);
	} else if (type == "Animation") {
		// Its steps by op, each frame with its label (WP-153).
		static const char *const kOps[] = { "header", "sprites", "channels", "header", "?", "frame", "sprite", "picture",
		                                    "channel", "sound", "key", "goto", "goto if idle", "flag", "nothing", "nothing" };
		MmfwAnimation a;
		if (!a.load(*sc, index, g_engine->getResourceArchives())) {
			debugPrintf("  can't be read: %s\n", a.getFault().c_str());
			return true;
		}
		Common::String labels;
		for (uint i = 0; i < a.getLabels().size(); i++)
			labels += Common::String::format("%s%d", i ? ", " : "", a.getLabels()[i]);
		debugPrintf("  %u steps, %d sprites, %d channels; labels %s\n", a.getStepCount(), a.getSprites(), a.getChannels(), labels.c_str());
		if (!a.getFault().empty())
			debugPrintf("  FAIL: %s\n", a.getFault().c_str());
		for (uint k = 0; k < a.getStepCount(); k++) {
			const MmfwScripts::AnimationStep &s = a.getStep(k);
			const Common::String label = s.op == MmfwAnimation::kOpFrame && s.v[0] ? Common::String::format("  label %d", s.v[0]) : Common::String();
			debugPrintf("  %4u  %-12s %s%s\n", k, s.op < ARRAYSIZE(kOps) ? kOps[s.op] : "UNKNOWN", a.describeStep(k).c_str(), label.c_str());
		}
	} else {
		// Not mapped yet: each record as 16-bit words, up to 20 records.
		const uint size = sc->getTypeSize(o.type);
		for (uint r = 0; r < o.records && r < 20; r++) {
			Common::String line = Common::String::format("  %u:", r);
			const byte *rec = sc->getRecord(index, r);
			for (uint k = 0; k + 1 < size; k += 2)
				line += Common::String::format(" %04x", READ_LE_UINT16(rec + k));
			if (size & 1)
				line += Common::String::format(" %02x", rec[size - 1]);
			debugPrintf("%s\n", line.c_str());
		}
		if (o.records > 20)
			debugPrintf("  ... %u more\n", o.records - 20);
	}
	return true;
}

bool Console::Cmd_seqPlay(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: seq_play <name>\n");
		debugPrintf("Plays a Sequence in the open room, the Game Center, as its player runs it. It runs once the console closes.\n");
		return true;
	}
	MmfwRoom *room = g_engine->getGen2Room();
	const MmfwScripts *sc = g_engine->getScripts();
	if (!room || !sc) {
		debugPrintf("No room is open: seq_play works in the Game Center, scene 12.\n");
		return true;
	}
	const int index = sc->findObject(argv[1]);
	if (index < 0 || sc->getTypeName(sc->getObject(index).type) != "Sequence") {
		debugPrintf("There is no Sequence named %s.\n", argv[1]);
		return true;
	}
	debugC(1, kDebugScript, "Debug: seq_play %s in %s", sc->getObject(index).name.c_str(), room->getName().c_str());
	const Common::String fault = room->playSequenceAlone(index, g_engine->getTotalPlayTime());
	if (!fault.empty()) {
		debugPrintf("%s isn't played: %s\n", sc->getObject(index).name.c_str(), fault.c_str());
		return true;
	}
	debugPrintf("Playing %s (object %d, %u steps) in %s.\n", sc->getObject(index).name.c_str(), index, room->getSequence().getStepCount(),
	            room->getName().c_str());
	return false;
}

// WP-167 D1: the way into a room whose way in isn't built, and an item no
// built room gives.

bool Console::Cmd_sceneGo(int argc, const char **argv) {
	if (argc < 2 || argc > 3) {
		debugPrintf("Usage: scene_go <scene> [<from>]  (from 16 by default)\n");
		debugPrintf("From the open room, opens a built Gen 2 scene as if arriving from scene <from>: scene_go 18 opens the Servants Chamber,\n");
		debugPrintf("its room by flag 78, as the Pyramid Interior's exit would.\n");
		return true;
	}
	const int scene = (int)strtol(argv[1], nullptr, 10);
	const int from = argc == 3 ? (int)strtol(argv[2], nullptr, 10) : 16; // the Pyramid Interior, the room's one way in
	const Common::String fault = g_engine->debugGoScene(scene, from);
	if (!fault.empty()) {
		debugPrintf("scene_go %d: %s\n", scene, fault.c_str());
		return true;
	}
	return false; // the console closes, and the room leaves
}

bool Console::Cmd_itemGive(int argc, const char **argv) {
	if (argc != 2) {
		debugPrintf("Usage: item_give <item>  (a Jinx item number: 2 charcoal, 5 papyrus, 6 the charcoal rubbing, 10 the map)\n");
		debugPrintf("Gives the item in the open room as a sequence's op 7 does: it goes in the inventory, and the toolbar opens or refreshes.\n");
		return true;
	}
	MmfwRoom *room = g_engine->getGen2Room();
	if (!room) {
		debugPrintf("No room is open: item_give works in a room, the Game Center or a built GenericScene's.\n");
		return true;
	}
	const int32 item = (int32)strtol(argv[1], nullptr, 10);
	if (item < 0 || item >= MmfwRoom::kNoItem) {
		debugPrintf("Jinx's items are 0 to %d.\n", MmfwRoom::kNoItem - 1);
		return true;
	}
	debugC(1, kDebugScript, "Debug: item_give %d in %s", item, room->getName().c_str());
	debugPrintf("Item %d in %s: %s\n", item, room->getName().c_str(), room->giveItem(item).c_str());
	return false;
}

// WP-171 D2: the snacks the Pyramid Entrance's doorway wants, which only the
// mini-games give, and none is built.
bool Console::Cmd_snackGive(int argc, const char **argv) {
	const int count = argc == 2 ? (int)strtol(argv[1], nullptr, 10) : 1;
	if (argc > 2 || count < 1 || count > 99) {
		debugPrintf("Usage: snack_give [<count>]  (1 to 99, 1 by default)\n");
		debugPrintf("Gives Scooby Snacks in the open room, up to 99 in all: the toolbar opens or refreshes with the new count.\n");
		return true;
	}
	MmfwRoom *room = g_engine->getGen2Room();
	if (!room) {
		debugPrintf("No room is open: snack_give works in a room, the Game Center or a built GenericScene's.\n");
		return true;
	}
	debugC(1, kDebugScript, "Debug: snack_give %d in %s", count, room->getName().c_str());
	debugPrintf("%d snacks in %s: %s\n", count, room->getName().c_str(), room->giveSnacks((uint)count).c_str());
	return false;
}

} // End of namespace Terraglyph
