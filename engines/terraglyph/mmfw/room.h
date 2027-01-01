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

#ifndef TERRAGLYPH_MMFW_ROOM_H
#define TERRAGLYPH_MMFW_ROOM_H

#include "audio/mixer.h"
#include "common/array.h"
#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw/anim.h"
#include "terraglyph/mmfw/film.h"
#include "terraglyph/mmfw/script.h"
#include "terraglyph/mmfw/sequence.h"

namespace Terraglyph {

class MmfwGenerator;
class TerraglyphEngine;
struct MmfwGameState;

/**
 * The mouth an avatar shows at a lip-sync tick (LipsThread, 0x441C70,
 * WP-157): the level, the sound's byte at @p place / 40 as a signed char or
 * 0 past its end (0x4116D0); the first mouth whose threshold is above it,
 * compared unsigned, else the last; held within one of @p previous.
 */
int pickMouth(const Common::Array<byte> &lip, uint32 place, const Common::Array<byte> &thresholds, int previous);

/**
 * An avatar's mouths over a whole line, one digit a tick from 0 ms while
 * the sound plays, as tools/Get-MmfwScript.ps1 -Mouths prints them.
 */
Common::String describeMouths(const Common::Array<byte> &lip, uint32 lengthMs, const Common::Array<byte> &thresholds, uint32 tick);

/**
 * Check every object of the rooms' 17 types and log each at resource level
 * 3 as tools/Get-MmfwScript.ps1's rooms CSV gives it: "<n> records, md5
 * <md5>", the MD5 of its records as the probe's -Name prints them. Only in
 * an archive whose application is Jinx's or Activity Challenge's (WP-157).
 * Returns how many failed.
 */
uint checkRoomObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Check the clicks' (WP-158) and log at resource level 3, after WP-157's
 * lines: one line for each CharacterWithSound as the probe's clicks CSV
 * gives it, the checks' notes (an exit with no sequences, a hide ID some of
 * a sequence's rooms lack), and a summary. The rooms' own faults from these
 * checks (a Dialog's sound, an op 13 or 14 ID) are in WP-157's lines.
 * Returns how many failed.
 */
uint checkClickObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Check the toolbar's objects (WP-159) and log at resource level 3, after
 * WP-158's lines: one line for each object of the toolbar's types as the
 * probe's toolbar CSV gives it, and a summary. An item's cursor (0x8A + its
 * number) must be in the application's cursor set. Returns how many failed.
 */
uint checkToolbarObjects(const MmfwScripts &scripts, const TerraglyphEngine &engine);

/**
 * Check each GenericScene (WP-167), the other 28 rooms' scene type, and log
 * one line for each at resource level 3 as tools/Get-MmfwScript.ps1's
 * generic CSV gives it: "room object <n> <name>", or "FAIL: " and why. Gen 2
 * only. Returns how many failed.
 */
uint checkGenericScenes(const MmfwScripts &scripts);
/** GenericScene @p index's line, its room in @p room or -1 if it fails */
Common::String describeGenericScene(const MmfwScripts &scripts, uint index, int &room);

/**
 * Log the clickables' chance of tag 7's sequence (WP-168) at resource level
 * 3: theCommonApplicationData's offsets 4, 8 and 12, the stage's +0x4F0 to
 * +0x4F8 (0x43C650), by level, as tools/Get-MmfwScript.ps1's Chances column
 * gives them; or "FAIL: " and why. Gen 2 only. Returns how many failed.
 */
uint checkChances(const MmfwScripts &scripts);

/** Whether @p type is one of the rooms' 17 types */
bool isRoomType(const Common::String &type);
/** A record of a room type as the probe's -Name prints it, or "FAIL: " and what is wrong */
Common::String describeRoomRecord(const MmfwScripts &scripts, const TerraglyphEngine &engine, uint index, uint record);

/**
 * A room, a CommonInteractionScene (0x4353C0), as scene 12, the Game
 * Center, builds it (WP-157): the background, the music, the gang at rest,
 * the still pictures and animations, the clickables and exits as regions,
 * the arrival (0x437230), and the sequence player. WP-158 adds its states
 * (normal, sequence, leave), its clicks, the exits, and the idle timer.
 */
class MmfwRoom : public MmfwSequenceHost {
public:
	/** MummyApplication: offset 0 is the Game Center, scene 12 (0x402939) */
	static const uint kApplicationGameCenter = 0;
	/** The background's region's cursor, as the other scenes' (0x431890) */
	static const uint32 kBackgroundCursor = 100;
	/** The label an avatar talks at (0x440575) */
	static const int16 kTalkLabel = 6;
	/** The idle timer's interval (0x42FB40) */
	static const uint32 kIdleInterval = 5000;
	/** The Game Center's scene, whose exits have the Scooby Snack rule (0x44DCB0) */
	static const int kGameCenterScene = 12;
	static const int kPyramidEntranceScene = 15;

	/** The toolbar's button IDs (0x442F00 and the other builders, WP-159) */
	enum ToolbarId {
		kIdMainMenu = 0, kIdScrappy = 1, kIdSnackBox = 2, kIdSuspects = 3, kIdSlot0 = 4, kIdDiary = 8, kIdMysteryMachine = 9
	};
	/** A slot with no item (0x443E50) */
	static const int32 kNoItem = 12;
	/** The cursors: an item's is 0x8A + its number (0x43EE20); a snack's (0x43FA10); help's (0x434370) */
	static const uint32 kItemCursorBase = 0x8A;
	static const uint32 kSnackCursor = 150;
	static const uint32 kHelpCursor = 160;
	static const uint32 kHelpCursorNone = 101;
	/** The toolbar's buttons' cursor (0x9F, each builder) */
	static const uint32 kButtonCursor = 159;
	/** Scenes 10 and 11, Suspects and Clues and the Diary (0x403D30), and 8, the main menu */
	static const int kSceneSuspects = 10;
	static const int kSceneDiary = 11;
	static const int kSceneMainMenu = 8;
	/** The label a snack is eaten at (0x43FA70) */
	static const int16 kSnackLabel = 199;
	/** The snacks the Pyramid Entrance's doorway still wants, by level (0x4013E0), less one for each eaten there (0x4558C0) */
	static const uint kSlotPyramidSnacks = 18;

	/**
	 * The room's states (WP-158): at rest, playing a sequence, leaving.
	 * WP-159: an item held, a snack held, Scrappy's help, a wrong item's line
	 * waiting for the talking to end (+0x1F0), and the main menu's sound.
	 */
	enum Mode { kModeNormal, kModeSequence, kModeLeave, kModeInventory, kModeSnack, kModeHelp, kModeInvalidWait, kModeSound };

	struct Avatar {
		int object = -1;
		int32 id = 0;
		Common::String name;
		Common::Point origin;
		int16 layer = 0;
		int16 restLabel = 0;
		int mouthSprite = 0;
		uint32 tick = 80;
		Common::Array<byte> thresholds;
		Common::Array<Common::SharedPtr<Graphics::ManagedSurface> > mouths;
		Common::Array<bool> mouthBlend;
		Common::SharedPtr<MmfwAnimPlayer> player;
		Common::Array<int32> dialog; // its Dialog's second values that aren't -1
		uint nextLine = 0;           // +0x30: the dialog's next line
		int16 fidget = 0;            // +0x34: its next fidget label
		bool fidgets = false;        // 0x42EF70: its animation has label 3, 4 or 5

		// The line it says, if any
		bool talking = false;
		bool fromSequence = false; // said by a sequence's op 0, which waits for it
		// Its animation's keys (WP-158): 0 sends it to its rest label
		// (0x4414C0 registers 0x4418A0); 2 holds it where it is (0x441820,
		// 0x406530), kept here as the room stops running its player; 1 is
		// Scooby's class's, which clears its busy byte (0x42F810, +0x50).
		bool keyHeld = false;
		bool keyedClass = false; // its rest label fires key 1 (Inferred: Scooby's class)
		bool keyedBusy = false;  // that class's +0x50
		int32 hint = -1; // its tag 7: Scrappy's hint, a sound (WP-159)
		MmfwScripts::Resource line = { 0xFFFFFFFF };
		Audio::SoundHandle voice;
		Common::Array<byte> lip;
		uint32 lengthMs = 0;
		uint32 startedAt = 0;
		uint32 ticks = 0; // ticks run
		int mouth = 0;
		Common::String mouthsShown;
	};

	struct Region {
		enum Kind { kAvatar, kClickable, kExit, kPicture, kAnimation, kToolbar } kind;
		int index;           // into the avatars, clickables, exits, still pictures or animations; a toolbar button's ID
		Common::Rect rect;
		int layer;
		uint32 cursor;
	};

	MmfwRoom(TerraglyphEngine &engine, MmfwGameState &state);
	~MmfwRoom() override;

	/**
	 * Build the room from @p room, a CommonInteractionScene, as scene
	 * @p scene. Writes the scene to slot 2. A record that fails is warned of,
	 * naming it, and left out. Returns false, after a warning, only if the
	 * room can't be drawn at all.
	 */
	bool load(const MmfwScripts &scripts, int room, int scene, Common::String &summary);
	/** Log sounds and lines instead of playing them; a line lasts its length on the clock given to update() */
	void setSilent(bool silent) { _silent = silent; }

	/**
	 * The arrival (0x437230) after scene @p previous: the first arrival,
	 * the logic pool's or the entrance set's sequence, then the startup
	 * pool's, silently. Returns what it chose, as the log gives it.
	 */
	Common::String arrive(int previous, uint32 now);
	/** Start sequence @p id from the room's sets; false if they lack it */
	bool playSequence(int32 id, uint32 now);
	/** Start Sequence object @p object */
	bool playSequenceObject(int object, uint32 now);

	/** Run what is due at @p now. Returns true if the picture changed. */
	bool update(uint32 now);
	/**
	 * Escape (0x437130, the state's slot 3): the rest of the sequence that
	 * plays, run silently; its items, clues, flags and scene changes still
	 * happen (WP-161 D1). At rest, nothing. Returns true if it did something.
	 */
	bool skip(uint32 now);
	/** seq_play: Sequence @p object, from the room's normal state only. Returns what is wrong, or "". */
	Common::String playSequenceAlone(int object, uint32 now);
	/** film_play: @p index of @p films in place of the room, from its normal state only. Returns what is wrong, or "". */
	Common::String playFilmAlone(const MmfwFilms &films, uint index, uint32 now);
	/** The room closes (0x436D60): its mark set, the sounds stopped */
	void close();

	/**
	 * A click at @p p, as the room's state takes it (WP-158): in the normal
	 * state the exit, avatar, clickable, or still picture or animation under
	 * it, each through the logic pool first; while a sequence plays or the
	 * room leaves, nothing. Returns what it did, as the log gives it.
	 */
	Common::String click(const Common::Point &p, uint32 now);
	/** Seed the room's generator (+0x140), which the clicks and the idle timer draw from */
	void seedRandom(int32 seed);
	Mode getMode() const { return _mode; }
	/** No sequence or line plays, and the gang and the clickables are held at rest */
	bool isQuiet() const;
	/** What keeps it from being quiet */
	Common::String describeUnquiet() const;
	/** The scene an exit leaves for, once the room is in the leave state; else -1 */
	int getLeaveScene() const { return _mode == kModeLeave ? _leaveScene : -1; }
	/** When the idle timer's next tick is due, or 0 if it isn't running */
	uint32 getIdleDue() const { return _idleRunning ? _idleAt : 0; }
	/** The idle timer's ticks since the last call, each as tools/Get-MmfwScript.ps1 -Idle prints it */
	Common::Array<Common::String> takeIdleTicks();
	/** The sequences the room started since the last call: "<id> <name>" */
	Common::Array<Common::String> takeStarted();
	/** Whether the still picture, else the animation, with ID @p id is shown; false if there is neither */
	bool isObjectShown(int32 id) const;
	/** Clickable @p index's next click label */
	int16 getNextClickLabel(uint index) const;
	uint getClickableCount() const { return _clickables.size(); }
	/** Clickable @p index's animation's label now */
	int16 getClickableLabel(uint index) const { return _clickables[index].player->getLabel(); }
	/** Animation object @p id's label now, or -1 if the room hasn't it */
	int16 getAnimationLabel(int32 id) const;
	/**
	 * The chance, 0 to 100, that a click on a clickable plays tag 7's
	 * sequence (0x43CFE0, WP-168): the stage's +0x4F0, +0x4F4 or +0x4F8 for
	 * slot 3, the level, at 0, 1 or else. -1 if theCommonApplicationData
	 * wasn't read.
	 */
	int32 getChance() const;
	/** The chance at level @p level, 0 to 2, or -1 if it wasn't read */
	int32 getChanceAt(uint level) const { return level < 3 ? _chances[level] : -1; }
	/**
	 * A test hook for the self-test (WP-168): the room's next draw returns
	 * @p value instead of the generator's, which isn't drawn from.
	 */
	void forceNextDraw(int32 value) { _forcedDraw = value; }

	// WP-159: the toolbar.
	bool hasToolbar() const { return _toolbar.built; }
	/** Whether it is open (0x445260: its viewport at 0) */
	bool isToolbarOpen() const { return _toolbar.built && _toolbar.x == 0; }
	bool isToolbarMoving() const { return _toolbar.sliding; }
	/** The viewport's left now: 0 open, its rest (-520) shut */
	int32 getToolbarX() const { return _toolbar.x; }
	/** The item in slot @p k, or kNoItem */
	int32 getSlotItem(uint k) const { return k < 4 ? _toolbar.slots[k].item : kNoItem; }
	bool isSnackCountShown() const { return _toolbar.digitsShown; }
	/** The snack box shows a picture: its sprite 1, at rest at label 231 */
	bool isSnackBoxShown() const;
	uint32 getSnackCount() const { return _toolbar.count; }
	bool isDiaryShown() const { return _toolbar.diary.shown; }
	/** The item held as the cursor, or -1 */
	int32 getHeldItem() const { return _mode == kModeInventory ? _held : -1; }
	/** Scrappy, if the toolbar has him */
	const Avatar *getScrappy() const { return _toolbar.scrappy.get(); }
	/** The refresh (0x401D20): the slots, the snack count and the Diary */
	void refreshToolbar();
	/** A region's hint, for help: an exit's, an avatar's, a still picture's; -1 for none */
	int32 getRegionHint(const Region &r) const;

	void compose(Graphics::ManagedSurface &frame) const;
	/** The region under @p p, topmost first, or -1 */
	int hitTest(const Common::Point &p) const;
	/** What a click at @p p would reach, as the log gives it */
	Common::String describeClick(const Common::Point &p) const;
	uint32 getCursorAt(const Common::Point &p) const;
	/** A point inside region @p index, or false */
	bool findPoint(uint index, Common::Point &p) const;

	/** What arrive() chose: the first arrival, or not */
	bool wasFirstArrival() const { return _firstArrival; }
	/** Its sequence ID, or -1 for none */
	int32 getArrivalSequence() const { return _arrivalSequence; }
	/** The entrance's pick: 0 the first time, 1 again, 2 not listed; -1 if none was picked */
	int getEntranceMode() const { return _entranceMode; }
	/** Which of the scene's entrances it picked, or -1 */
	int getEntrancePick() const { return _entrancePick; }

	const MmfwSequencePlayer &getSequence() const { return _sequence; }
	MmfwSequencePlayer &getSequence() { return _sequence; }
	bool isBusy() const { return _sequence.isRunning() || isHidden(); }
	/** A film, or an op 5's animation, shows in place of the room and the toolbar (0x430750) */
	bool isHidden() const { return _film || _fullScreen; }
	uint getAvatarCount() const { return _avatars.size(); }
	const Avatar &getAvatar(uint index) const { return *_avatars[index]; }
	/** The toolbar's Mystery Machine and snack box, for the self-test; null with no toolbar (WP-173) */
	const MmfwAnimPlayer *getVan() const { return _toolbar.van.get(); }
	const MmfwAnimPlayer *getSnackBox() const { return _toolbar.snackBox.get(); }
	int findAvatar(int32 id) const;
	const Common::Array<Region> &getRegions() const { return _regions; }
	/** What a region's index names: an exit's scene, a picture's or an animation's ID */
	int32 getRegionTarget(const Region &r) const {
		return r.kind == Region::kExit ? _exits[r.index].scene : r.kind == Region::kPicture ? _stills[r.index].id :
		       r.kind == Region::kAnimation ? _animations[r.index].id : -1;
	}
	int getScene() const { return _scene; }
	int getObject() const { return _room; }
	const Common::String &getName() const { return _name; }
	MmfwScripts::Resource getMusic() const { return _music; }
	/** The room's music is on: op 15 or the arrival last, not op 16 */
	bool isMusicOn() const { return _musicOn; }
	/** A film that was shown, or couldn't be */
	struct ShownFilm {
		Common::String name;
		uint frames = 0;
		uint32 length = 0;    // ms, by its chunks
		uint32 startedAt = 0, endedAt = 0;
		uint32 waited = 0;    // ms of that spent waiting for its sound, after a stall
		bool ended = false;   // to its end, not to Escape or a fault
		Common::String first, last; // the screen's MD5 at its first and last frames; silently only
	};
	/** The films since the last call, in order, each once it is over */
	Common::Array<ShownFilm> takeFilms();
	/** A line that ended: its mouths by the rule, as the probe's -Mouths prints them, and the ones the room showed */
	struct SaidLine {
		Common::String probe;
		Common::String shown;
	};
	/** The lines that ended since the last call, in order */
	Common::Array<SaidLine> takeSaidLines();

	// MmfwSequenceHost
	bool say(int32 avatar, MmfwScripts::Resource sound, uint32 now) override;
	void playLabel(int32 avatar, int32 label, uint32 now) override;
	bool hasAvatarLabel(int32 avatar, int32 label) const override;
	bool playFilm(MmfwScripts::Resource film, uint32 now) override;
	bool isFilmPlaying() const override { return _film.get() != nullptr; }
	void stopFilm() override;
	bool playAnimation(int object, uint32 now) override;
	bool isAnimationPlaying() const override { return _fullScreen; }
	void stopAnimation() override;
	void cutLines(uint32 now) override;
	void setMusic(bool on) override;
	MmfwGameState &getGameState() override { return _state; }
	Common::String giveItem(int32 item) override;
	/**
	 * snack_give (WP-171 D2): @p count more snacks in slot 0, up to 99 as the
	 * mini-games that give them stop at, then the toolbar as giveItem()
	 * leaves it. Returns what it did.
	 */
	Common::String giveSnacks(uint count);
	bool hasItemData(int32 item) const override;
	bool showObject(int32 id, bool show) override;
	bool playObjectLabel(int32 id, int32 label) override;
	bool addIdleSequence(int32 id) override {
		_idleList.push_back(id);
		return findSequence(id) >= 0;
	}
	bool removeIdleSequence(int32 id) override;
	void clearIdleSequences() override { _idleList.clear(); }
	/** The idle sequences the timer draws from first (+0x124): tag 17's, as ops 17 to 19 change them (WP-167) */
	const Common::Array<int32> &getIdleSequences() const { return _idleList; }
	Common::String takeItem(int32 item) override;
	Common::String showSnackBox() override;
	Common::String showDiary() override;
	void leaveFor(int32 scene) override { _opScene = scene; }

private:
	struct Still {
		int32 id;
		int layer;
		Common::Point at;
		Common::SharedPtr<Graphics::ManagedSurface> surface;
		bool blend;
		uint32 cursor;
		bool shown = true;
		int32 hint = -1; // its second value, Scrappy's hint: a sound (WP-159)
	};
	struct Placed {
		int32 id;
		Common::String name;
		Common::SharedPtr<MmfwAnimPlayer> player;
		uint32 cursor = kBackgroundCursor;
		bool shown = true;
		uint clicks = 0;    // a clickable's click labels (its u16 at 6)
		uint nextClick = 0; // +0x10: its next, from 0
	};
	struct Exit {
		int32 scene;
		Common::Rect rect;
		int layer;
		uint32 cursor;
		int32 hint; // its fifth field, Scrappy's hint: a sound (WP-159)
	};
	/** A picture in the toolbar, at a place in the bar */
	struct BarPicture {
		Common::SharedPtr<Graphics::ManagedSurface> surface;
		bool blend = false;
		Common::Point at;
		int layer = 0;
		bool shown = true;
	};
	struct Slot {
		BarPicture print;   // the fingerprint: dim, or the thumb's under an item
		BarPicture picture; // the item's
		int32 item = kNoItem;
	};
	/** The toolbar (ToolbarMolecule, 0x444EF0) and what it holds */
	struct Toolbar {
		bool built = false;
		Common::String name;
		Common::Rect rect;          // its viewport, open (ToolbarData)
		int32 rest = 0;             // the viewport's left, shut (ToolbarData +8)
		uint32 interval = 30;       // the slide's tick (+0xC)
		int32 step = 15;            // its step (+0x10)
		int32 x = 0;                // the viewport's left now
		bool sliding = false;       // +0x58's +0x10
		bool fromOpen = false;      // +0x20: it was open as the slide began
		bool wrapped = false;       // +0x38: label 229 played
		uint32 nextAt = 0;
		int callback = 0;           // at an opening's end: 1 the refresh, 2 the snack box's digits hidden
		BarPicture mainMenu, suspects, diary;
		Common::SharedPtr<Graphics::ManagedSurface> dim, thumb;
		bool dimBlend = false, thumbBlend = false;
		Slot slots[4];
		Common::HashMap<int32, BarPicture> items; // by number
		Common::Array<int32> numbers;             // every InventoryData's, its picture decoded or not (WP-169)
		Common::SharedPtr<MmfwAnimPlayer> van, snackBox;
		Common::Point vanAt, snackAt;
		int snackLayer = 0;
		Common::Array<BarPicture> digits;
		Common::Point digitsAt;     // tag 7, from the snack box's place
		bool digitsShown = false;
		bool digitsSet = false;     // the digits hold the count's pictures
		uint32 count = 0;
		BarPicture tens, units;
		Common::SharedPtr<Avatar> scrappy;
	};

	int32 findTagged(uint16 tag) const;
	int findSequence(int32 id) const;
	void lineEnded(Avatar &a, uint32 now);
	/** Stop @p a's line before its end, if it says one (0x441A1F) */
	void cutLine(Avatar &a, uint32 now);
	bool startFilm(const MmfwFilms &films, uint index, uint32 now);
	void filmOver(uint32 now);
	/** The screen's MD5, for the self-test's silent passes; "" otherwise */
	Common::String hashScreen() const;
	void tickMouth(Avatar &a, uint32 place);
	void buildRegions();
	/**
	 * Warn of each logic statement of the pools (tags 19 and 20) whose tag 3
	 * (0x437550), the picture or animation clicked, is an ID the room doesn't
	 * place, naming it (WP-170). It never holds, as in the game.
	 */
	void checkStatementObjects() const;
	/**
	 * Warn of each logic statement of the pools whose tag 4 (0x437550), the
	 * scene of the exit clicked, no exit of the room leads to, and of each
	 * such scene in its exit sequences (tag 5) and first-time exits (tag 22),
	 * naming the object (WP-171). None is ever used, as in the game.
	 */
	void checkExitScenes() const;
	/**
	 * Warn of each scene in the first-time entrances (tag 21) that no entrance
	 * (tag 4) is from, and of each exit, and each op 9 in the room's sets,
	 * whose scene the game's switch (0x403D30) has no case for, naming the
	 * object (WP-172).
	 */
	void checkSceneNumbers() const;
	Common::String chooseEntrance(int previous, int32 &sequence);
	bool spritesBounds(const MmfwAnimPlayer &player, const Common::Point &origin, Common::Rect &out) const;
	bool spriteHit(const MmfwAnimPlayer &player, const Common::Point &origin, const Common::Point &p) const;
	bool regionHit(const Region &r, const Common::Point &p) const;

	// WP-158: the states, the clicks and the idle timer.
	bool hasTag(uint16 tag) const;
	/** The logic pool's (tag 19) sequence for @p context (0x437510), or -1; @p statement names it */
	int32 queryPool(const int32 context[6], Common::String &statement) const;
	/** Play sequence @p id through the sequence state; after it the normal state, or for an exit's the leave state for @p scene */
	bool startSequence(int32 id, uint32 now, bool exit, int scene);
	void enterNormal(uint32 now);
	void leaveNormal();
	/** A click's reset of the idle timer (0x42FEC0) */
	void resetIdle(uint32 now);
	void idleTick(uint32 now);
	/** A draw from @p lo to @p hi (0x42B950), or the raw draw (0x42B8D0) for 0 to 0x7FFFFFFF */
	int32 draw(int32 lo, int32 hi);
	bool isBusy(const Avatar &a) const;
	/** Send @p a to @p label, ending a key 2's hold; with @p stop its animation is stopped first (0x4064F0, not 0x4064C0) */
	void goLabel(Avatar &a, int16 label, bool stop);
	/** 0x441A10: @p a's line cut, its rest label, then @p label, each with the stop */
	void playFromRest(Avatar &a, int16 label, uint32 now);
	bool anyTalking() const;
	/** 0x42F190: the next fidget */
	Common::String fidget(Avatar &a, uint32 now);
	/** 0x42F0D0: the next line, said outside a sequence */
	Common::String sayLine(Avatar &a, int32 sound, uint32 now);
	Common::String clickExit(const Exit &x, uint32 now);
	Common::String clickAvatar(Avatar &a, uint32 now);
	Common::String clickClickable(uint index, uint32 now);
	Common::String clickObject(int32 id, uint32 now);
	/** An exit's sequence from the exit set (tag 5) and the first-time exit set (tag 22), as 0x437AC0 chooses it; -1 for none */
	int32 chooseExit(int scene, Common::String &chose);
	Common::String describeSound(int32 value) const;

	// WP-159: the toolbar, its buttons and the states.
	/** An avatar from an AvatarInstance record; null, with @p wrong set, if it can't run */
	Common::SharedPtr<Avatar> loadAvatar(const byte *instance, Common::String &wrong);
	bool loadToolbar(int32 value, Common::String &wrong);
	bool loadBarPicture(uint32 picture, const Common::Point &at, int layer, BarPicture &out, Common::String &wrong);
	void readApplicationData();
	/** Every avatar: the gang, then Scrappy */
	Common::Array<Avatar *> allAvatars() const;
	/** @p a says @p sound (0x4416C0); @p fromSequence if a sequence's op 0 said it */
	bool sayAs(Avatar &a, MmfwScripts::Resource sound, uint32 now, bool fromSequence, const Common::String &who);
	/** The toolbar's place on the screen, and its viewport there */
	Common::Point barOrigin() const { return Common::Point(_toolbar.x, _toolbar.rect.top); }
	Common::Rect barClip() const;
	void setSlot(uint k, int32 item);
	void showDigits();
	void hideDigits();
	/** 0x445270: open, if it isn't moving; @p callback at the end */
	bool openToolbar(int callback);
	/** 0x4452F0: shut, if it isn't moving */
	bool shutToolbar();
	void slideTick();
	bool toolbarHit(int32 id, const Common::Point &p) const;
	bool toolbarBounds(int32 id, Common::Rect &out) const;
	bool isHeld(int32 item) const;
	Common::String clickToolbar(int32 id, uint32 now);
	Common::String pickUp(uint slot, uint32 now);
	/** A held item on what region @p k names (0x43F600, 0x43F700, 0x43F7E0), else slot 17 */
	Common::String useItem(int k, uint32 now);
	/** Slot 17 (0x43F8C0): tag 12's next line, or after the talking (+0x1F0); then the normal state and the refresh */
	Common::String wrongItem(uint32 now);
	/** 0x437FD0: tag 12's next line */
	Common::String sayWrongLine(uint32 now);
	Common::String clickSnack(int k, uint32 now);
	Common::String clickHelp(int k, uint32 now);
	/** Scrappy says @p sound (0x43FFA0) */
	Common::String scrappySays(int32 sound, uint32 now, const Common::String &what);
	Common::String describeRegion(int k) const;
	/** The inventory or snack state's leave (its slot 2): the refresh, then the normal state */
	void backToNormal(uint32 now);

	TerraglyphEngine &_engine;
	MmfwGameState &_state;
	const MmfwScripts *_scripts = nullptr;
	int _room = -1;
	int _scene = 0;
	Common::String _name;
	bool _silent = false;
	Common::Array<MmfwTagged> _records;
	Common::SharedPtr<Graphics::ManagedSurface> _background;
	bool _backgroundBlend = false;
	MmfwScripts::Resource _music = { 0xFFFFFFFF };
	Common::Array<Common::SharedPtr<Avatar> > _avatars;
	Common::Array<Still> _stills;
	Common::Array<Placed> _animations; // AnimationObjects
	Common::Array<Placed> _clickables;
	Common::Array<Exit> _exits;
	Common::Array<Region> _regions;
	MmfwSequencePlayer _sequence;
	Common::SharedPtr<MmfwAnimPlayer> _fullScreenPlayer;
	bool _fullScreen = false;
	Common::SharedPtr<MmfwFilmPlayer> _film;
	ShownFilm _filmShown;
	uint32 _now = 0; // the last update's
	Common::Array<ShownFilm> _films;
	bool _musicOn = true;
	Common::Array<SaidLine> _said;
	bool _closed = false;
	bool _firstArrival = false;
	int32 _arrivalSequence = -1;
	int _entranceMode = -1;
	int _entrancePick = -1;

	// WP-158
	Mode _mode = kModeNormal;
	bool _exitSequence = false; // the sequence state's next is the leave state (+0x1D8's)
	int _exitScene = -1;
	int _leaveScene = -1;
	int _opScene = -1; // op 9's scene (WP-160), which the next update() leaves for
	Common::ScopedPtr<MmfwGenerator> _random; // +0x140
	bool _idleRunning = false;                 // the talker's +8
	uint32 _idleAt = 0;
	uint _fidgetCount = 0;                     // +0x14
	uint _timeouts = 0;                        // +0x18
	uint _idleTick = 0;                        // ticks so far, for the log
	Common::Array<int32> _idleList;            // +0x124, +0x12C: tag 17's, changed by ops 17 to 19 (WP-167)
	Common::Array<Common::String> _idleTicks;
	Common::Array<Common::String> _started;

	// WP-159
	Toolbar _toolbar;
	int32 _held = -1;                          // the inventory state's +0x18
	int32 _menuSound = -1;                     // the stage's +0x500 (theCommonApplicationData +0x10)
	int32 _chances[3] = { -1, -1, -1 };        // the stage's +0x4F0 to +0x4F8 (+4, +8, +0xC; WP-168)
	int32 _forcedDraw = -1;                    // forceNextDraw()'s, for one draw
	Common::Array<int32> _noSnackSounds;       // the stage's +0x4DC
	uint _noSnackNext = 0;
	Common::Array<int32> _wrongAvatars, _wrongSounds; // tag 12 (+0xFC)
	uint _wrongNext = 0;                       // +0x130
	uint32 _soundUntil = 0;                    // the main menu's sound's end
	Audio::SoundHandle _effect;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_ROOM_H
