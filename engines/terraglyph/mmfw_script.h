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

#ifndef TERRAGLYPH_MMFW_SCRIPT_H
#define TERRAGLYPH_MMFW_SCRIPT_H

#include "common/array.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/str.h"

namespace Terraglyph {

class MmfwArchive;

/**
 * The objects of a Gen 2 MMFW Scripts archive (.mms). It isn't a script
 * language: the scripts' block is a schema of types, each with its record
 * size, then each object's record count, type and name. Member i is object
 * i, its records packed with 2-byte alignment; an Animation adds its own
 * name after them and a SceneSplashScreen its file names. See
 * docs/formats/mmfw-scripts.md in the TerraGlyph repository.
 *
 * Five types are mapped, as Jinx's Scooby.exe reads them (WP-151 D2):
 * MummyApplication, MainMenuScene, ThreeStateButton, Picture and Sound;
 * since WP-152 the cursors' CursorSet, Cursor and RawPicture; since WP-153
 * QuitScene and Animation; since WP-154 SoundScene and Slider; and since
 * WP-155 SignInScene, Letter, TextDisplay, SelectableTextDisplay and
 * CharacterToLetterMap; and since WP-156 LevelScene, ClueList,
 * ClueInformation, SuspectList and SuspectInformation. Every other type's
 * records are read and size-checked only.
 */
class MmfwScripts {
public:
	struct Object {
		Common::String name;
		uint16 type;
		uint32 records;
		uint32 offset;  // of its bytes in the members
		uint32 size;    // its member's size
		uint32 strings; // NUL-ended strings after the records
	};

	/** A picture or sound field: an archive ID and a member, or none. */
	struct Resource {
		uint32 value;

		bool isNone() const { return value == 0xFFFFFFFF; }
		uint16 getArchiveId() const { return value >> 16; }
		uint16 getMember() const { return value & 0xFFFF; }
	};

	/** MummyApplication: offset 0x88 is the main menu (0x403E90). */
	static const uint kApplicationMainMenu = 0x88;
	/** MummyApplication: offset 0xBC is the cursors, a CursorSet (0x402480). */
	static const uint kApplicationCursors = 0xBC;
	/** A cursor with a lower ID is still, its first picture only (0x43D240). */
	static const uint32 kFirstAnimatedCursor = 0x97;

	/** A MainMenuScene's one record (0x450BB0). */
	struct MainMenuScene {
		Resource background; // drawn at (0, 0) in layer 0
		Resource music;      // not read by Jinx's code
		Resource sounds[2];  // kept for the input
		int buttons;         // a ThreeStateButton object, or -1
	};

	/** A ThreeStateButton record (0x438660, 0x431D30). */
	struct ThreeStateButton {
		uint32 id;            // the key the scene keeps it under
		uint16 layer;
		int16 x, y;
		Resource pictures[3]; // by state: at rest (offset 10), under the mouse (18), pressed (14)
		uint32 cursor;        // passed to the mouse region (0x4345B0)
	};

	/** A Cursor's record (0x43D240). */
	struct Cursor {
		uint32 id;         // the key the application keeps it under
		int16 hotX, hotY;  // 0x43E050
		uint32 frameTime;  // read for animated cursors only (0x43E080)
		int pictures;      // a RawPicture (Jinx) or PictureList object, or -1
		uint32 field10;    // passed to the animated cursor; unused here
	};

	/** A Picture record (0x442F00). */
	struct Picture {
		Resource picture;
		int16 x, y;
		uint16 layer;
	};

	/** MummyApplication: offset 0x9C is the Quit scene, scene 4 (0x4038F8). */
	static const uint kApplicationQuitScene = 0x9C;

	/** A QuitScene's one record (0x455A60). */
	struct QuitScene {
		Resource background; // its region given cursor 100 (0x431890)
		Resource field4;     // not read by Jinx's code
		int buttons;         // a ThreeStateButton object, or -1 (0x438B30)
		int animation;       // an Animation object, or -1 (0x455F10)
		uint32 exitScene;    // the scene Yes leads to (+0x94)
	};

	/** MummyApplication: offset 0x90 is the Sound scene, scene 9 (0x4038B3, WP-154). */
	static const uint kApplicationSoundScene = 0x90;

	/** A SoundScene's one record (0x45A840, WP-154). */
	struct SoundScene {
		Resource background; // its region given cursor 100 (0x431890)
		Resource field4;     // not read by Jinx's code: music by analogy, and nothing plays it
		Resource effects;    // the effects slider's sample, kept at +0x8C
		Resource dialog;     // the dialog slider's sample, kept at +0x90
		int buttons;         // a ThreeStateButton object, or -1 (0x438B30)
		int sliders[3];      // music, dialog, effects: Slider objects, or -1
	};

	/** A Slider's record (0x433150, WP-154). */
	struct Slider {
		uint16 layer;    // not read by Jinx's code: 201, as the buttons'
		int16 x0, y0;    // the groove's left end, kept at +0x34 (0x419D80)
		int16 x1, y1;    // its right end, kept at +0x3C
		Resource knob;   // the knob's picture (0x412CA0)
		uint32 cursor;   // the knob's region's cursor (0x441230)
	};

	/** MummyApplication: offset 0x94 is the Sign In scene, scene 5 (0x403848, WP-155). */
	static const uint kApplicationSignInScene = 0x94;

	/** A SignInScene's one record (0x44E870, WP-155). */
	struct SignInScene {
		Resource background; // its region given cursor 100 (0x431890)
		Resource music;      // played on the first Sign In since the start (0x43CB90)
		int buttons;         // a ThreeStateButton object, or -1 (0x438B30)
		int name;            // the typed name's TextDisplay, or -1 (0x432100)
		int list;            // the player list's SelectableTextDisplay, or -1 (0x44F480)
		int letters;         // the CharacterToLetterMap, or -1
		Resource click;      // a key's click, kept at +0x1D0 (0x44F040)
		Resource lines[6];   // by kLine*: kept at +0x1B8 to +0x1CC
		uint32 idleTime;     // ms (0x433670)
	};
	enum {
		kLineIntro = 0,      // offset 0x1C: the opening line, and an idle prompt
		kLineNamePrompt = 1, // 0x20
		kLineDonePrompt = 2, // 0x24
		kLineSavedPrompt = 3, // 0x28
		kLinePlay = 4,       // 0x2C
		kLineQuit = 5,       // 0x30
		kSignInLines = 6
	};

	/** A Letter record: a letter's ID and its picture (0x432100). */
	struct Letter {
		uint32 id;
		Resource picture;
	};

	/** A TextDisplay's one record (0x432100). */
	struct TextDisplay {
		uint16 layer;
		int16 x, y;
		int font; // a Letter object, or -1
	};

	/** A SelectableTextDisplay record: one row of a list (0x44F480, 0x432650). */
	struct ListRow {
		uint16 layer;
		int16 x, y;
		int font;          // a Letter object, or -1
		int highlightFont; // a Letter object, or -1
		Resource bar;      // the picture shown while the row is selected
		int16 barX, barY;
	};

	/**
	 * A CharacterToLetterMap record: a character and its letter's ID. The
	 * scene maps both ways with the first byte (0x44E870); the second, the
	 * same character in Jinx, isn't read.
	 */
	struct LetterMapEntry {
		byte character;
		byte field1;
		uint32 id;
	};

	/** MummyApplication: offset 0x98 is the Level scene, scene 3 (0x40393E, WP-156). */
	static const uint kApplicationLevelScene = 0x98;
	/** MummyApplication: offset 0xC8 is the clues, a ClueList the mystery reads (0x4013E0). */
	static const uint kApplicationClues = 0xC8;

	/** A LevelScene's one record (0x44E330, WP-156). */
	struct LevelScene {
		Resource background; // drawn at layer 100, its region given cursor 100 (0x431890)
		Resource music;      // not read by Jinx's code: Sign In's music plays on
		Resource voices[3];  // the rollover voice of the button with each ID, kept at +0x80 to +0x88
		int buttons;         // a ThreeStateButton object, or -1 (0x438B30)
	};

	/**
	 * A ClueInformation's one record: the mystery reads 0, 4 and 0x1C
	 * (0x4013E0), the Suspects and Clues scene the rest (0x45D520, WP-160).
	 */
	struct ClueInformation {
		int32 id;             // the clue's ID, 0-28 in Jinx, written to slots 9-14
		int32 suspect;        // 0-4, or 5 for the final clue
		Resource pictures[3]; // its button's, by state: at rest (offset 8), under the mouse (0x10), pressed (0xC)
		int text;             // a Picture object shown while the mouse is over it, or -1
		Resource voice;
		int32 rule;           // 0 any level, 1 Spooky only, 2 any but Spooky
	};

	/** A SuspectInformation's one record (0x45D520, WP-160) */
	struct SuspectInformation {
		int32 id;     // 0-4
		int32 button; // its button's ID in the Suspects and Clues scene, 1-5
		Resource voice;
	};

	/** MummyApplication: offset 0x8C is the Suspects and Clues scene, scene 10 (0x40364A, WP-160). */
	static const uint kApplicationSuspectsScene = 0x8C;
	/** MummyApplication: offset 0xC4 is the suspects, a SuspectList (0x45D520). */
	static const uint kApplicationSuspects = 0xC4;

	/** A SuspectsAndCluesScene's one record (0x45D520, WP-160) */
	struct SuspectsScene {
		Resource background;   // at layer 100
		Resource music;        // not read by the constructor: the room's plays on
		Resource arrival;      // Shaggy's line on arrival
		Resource finalArrival; // and with the final clue in
		int buttons;           // a ThreeStateButton object, or -1
		int idle;              // a Sound object, the idle lines, or -1
		int finalIdle;         // and with the final clue in
		uint32 idleTime;       // in ms (0x433670)
	};

	/**
	 * An Animation's step: a u16 op, then 8 bytes the op reads as four s16s
	 * (0x419D40) or one u32 at offset 2 (0x419C50). See mmfw_anim.h.
	 */
	struct AnimationStep {
		uint16 op;
		int16 v[4];
		uint32 u;
	};

	/** @p archive must stay open as long as this is used. */
	explicit MmfwScripts(const MmfwArchive &archive) : _archive(archive), _base(0), _reach(0), _idOffset(0) {}

	/**
	 * Read the block and every member, and check them: the schema, each
	 * object's type and size, and the object references of the mapped types.
	 * Returns false, after a warning naming the first fault, if anything is
	 * malformed.
	 */
	bool open();

	const MmfwArchive &getArchive() const { return _archive; }
	uint getCount() const { return _objects.size(); }
	const Object &getObject(uint index) const { return _objects[index]; }
	uint getTypeCount() const { return _typeNames.size(); }
	const Common::String &getTypeName(uint type) const { return _typeNames[type]; }
	uint16 getTypeSize(uint type) const { return _typeSizes[type]; }
	/** An object's index by name, ignoring case, or -1. */
	int findObject(const Common::String &name) const;
	/** A record's bytes; @p record must be below the object's count. */
	const byte *getRecord(uint index, uint record) const;

	/**
	 * Resolve an object field (0x419DB0): 0 is none, -1 here; a negative
	 * value v is the object base + |v| - 1, a positive one v - 1. Returns -1
	 * also if it lands outside this archive.
	 */
	int resolveObject(int32 value) const;

	/** The root, object number 0, if this archive has ID 0; else -1. */
	int getRoot() const;

	// The mapped types. Each returns false if the object isn't of the type.
	bool getMainMenuScene(uint index, MainMenuScene &scene) const;
	bool getButtons(uint index, Common::Array<ThreeStateButton> &buttons) const;
	bool getPictures(uint index, Common::Array<Picture> &pictures) const;
	bool getSounds(uint index, Common::Array<Resource> &sounds) const;
	/** A CursorSet's cursors, each an object index or -1 */
	bool getCursorSet(uint index, Common::Array<int> &cursors) const;
	bool getCursor(uint index, Cursor &cursor) const;
	/** A RawPicture's pictures, one a record (a PictureList's too) */
	bool getRawPictures(uint index, Common::Array<Resource> &pictures) const;
	bool getQuitScene(uint index, QuitScene &scene) const;
	bool getSoundScene(uint index, SoundScene &scene) const;
	bool getSlider(uint index, Slider &slider) const;
	bool getSignInScene(uint index, SignInScene &scene) const;
	bool getLetters(uint index, Common::Array<Letter> &letters) const;
	bool getTextDisplay(uint index, TextDisplay &display) const;
	bool getListRows(uint index, Common::Array<ListRow> &rows) const;
	bool getLetterMap(uint index, Common::Array<LetterMapEntry> &map) const;
	bool getLevelScene(uint index, LevelScene &scene) const;
	/**
	 * A ClueList's or SuspectList's (@p type) records: each a u16, then an
	 * object field at offset 2 (0x401BA0), then a u32. Each is an object
	 * index, or -1 for none or one outside this archive.
	 */
	bool getObjectList(uint index, const char *type, Common::Array<int> &objects) const;
	bool getClueInformation(uint index, ClueInformation &clue) const;
	bool getSuspectInformation(uint index, SuspectInformation &suspect) const;
	bool getSuspectsScene(uint index, SuspectsScene &scene) const;
	/** An Animation's steps, unchecked (MmfwAnimation checks them) */
	bool getAnimationSteps(uint index, Common::Array<AnimationStep> &steps) const;

	/** A mapped type's picture and sound fields, as offsets in a record. */
	struct ResourceField {
		uint16 offset;
		bool picture;
	};
	static Common::Array<ResourceField> getResourceFields(const Common::String &type);

	/**
	 * The archive among @p archives that holds a resource: a pictures or
	 * sounds archive with its ID. nullptr if there is none, or if the member
	 * is past its count.
	 */
	static const MmfwArchive *findResource(const Common::Array<const MmfwArchive *> &archives, Resource resource, bool picture);

	/**
	 * Log every object on the resource channel at level 3, as
	 * tools/Get-MmfwScript.ps1 writes it, after checking each picture and
	 * sound field of the mapped types against @p archives. Returns the number
	 * of objects that failed.
	 */
	uint checkScripts(const Common::Array<const MmfwArchive *> &archives) const;

private:
	// Each returns what is wrong, or an empty string.
	Common::String readBlock(const Common::Array<byte> &block);
	Common::String checkObjects();
	Common::String checkReferences() const;

	const MmfwArchive &_archive;
	uint32 _base;     // the first object a negative reference reaches
	uint32 _reach;    // how many objects it reaches
	uint16 _idOffset; // added to a reference's archive ID
	Common::Array<uint16> _typeSizes;
	Common::Array<Common::String> _typeNames;
	Common::Array<Object> _objects;
	Common::Array<byte> _data; // every member, from the first
	Common::HashMap<Common::String, uint, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _byName;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_SCRIPT_H
