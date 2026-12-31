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

#ifndef TERRAGLYPH_TERRAGLYPH_H
#define TERRAGLYPH_TERRAGLYPH_H

#include "audio/mixer.h"
#include "common/scummsys.h"
#include "common/array.h"
#include "common/error.h"
#include "common/random.h"
#include "common/str.h"
#include "common/formats/ini-file.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "common/stream.h"
#include "engines/engine.h"
#include "graphics/hotspot_renderer.h"
#include "graphics/managed_surface.h"
#include "graphics/surface.h"

#include "terraglyph/detection.h"
#include "terraglyph/hotspot_magnet/input.h"
#include "terraglyph/mmfw/mystery.h"

namespace Common {
struct Event;
}

namespace Graphics {
class ManagedSurface;
}

namespace Terraglyph {

class ArtArchive;
class Inventory;
class MmfwArchive;
class MmfwCursors;
class MmfwFilms;
class MmfwPictures;
class MmfwScripts;
class MmfwLevelScene;
class MmfwSignInScene;
class MmfwSounds;
class MmfwRoom;
class MmfwSoundScene;
class Music;
class RoomClass;
class Room;
class RoomScript;
class Sound;

/**
 * A Gen 2 player's game state, as Jinx keeps it (0x401130, a 0x430BE0 with
 * five more values) and its <name>.sav holds it (WP-155): the name as
 * letter IDs, then the state's slots and lists. A ScummVM save holds the
 * same bytes (D1). See docs/formats/mmfw-scripts.md in the TerraGlyph
 * repository.
 */
struct MmfwGameState {
	static const uint kMaxName = 10;
	static const uint kFlags = 91;
	static const uint kSlots = 26;
	static const uint kMaxSet = 4;
	static const uint kMarks = 52;
	static const uint kMaxList = 5;
	static const uint kMaxExtra = 5;
	/** The slot that holds the scene a player resumes at */
	static const uint kSlotScene = 2;
	/** The slots that hold the music, dialog and effects volumes */
	static const uint kSlotMusic = 4;

	Common::Array<uint16> name;
	byte flags[kFlags];
	uint32 slots[kSlots];
	Common::Array<uint32> set;
	byte marks[kMarks];
	Common::Array<uint32> list;
	Common::Array<uint32> extra; // the subclass's (+0x4C)

	MmfwGameState() { reset(); }
	/** A new player's state: 0x430BE0's, then 0x401130's */
	void reset();
	/** Write it as 0x4311F0 then 0x401370 do */
	void write(Common::WriteStream &out) const;
	/** Read it as 0x430F60 then 0x401300 do. Returns what is wrong, or an empty string. */
	Common::String read(Common::SeekableReadStream &in);
};

/** A Gen 2 player: a ScummVM save named after them, holding their state (WP-155 D1) */
struct Gen2Player {
	int slot;
	Common::String name;
	MmfwGameState state;
};

/** A Hotspot Magnet target's identity (its plan's 4.3, 4.4). */
struct MagnetTarget {
	enum Source { kRoom, kRoomClass };
	Source source = kRoom;
	int index = -1;  // a sprite, or the class's own target number
	bool operator==(const MagnetTarget &o) const { return source == o.source && index == o.index; }
};

class TerraglyphEngine : public Engine {
private:
	const TerraglyphGameDescription *_gameDescription;
	Common::RandomSource _randomSource;
	ArtArchive *_art;
	Common::Array<MmfwArchive *> _mmfw; // Gen 2 archives, by file name order
	Common::Array<MmfwPictures *> _pictures; // those of them that hold pictures
	Common::Array<MmfwSounds *> _sounds; // and those that hold sounds
	Common::Array<MmfwFilms *> _films; // and those that hold films (WP-161)
	MmfwArchive *_scriptsArchive = nullptr; // the scripts (.mms), opened on their own
	MmfwScripts *_scripts = nullptr;        // and their objects
	MmfwCursors *_cursors = nullptr;        // the game's cursors (WP-152)
	uint32 _cursorShown = 0xFFFFFFFF;       // the cursor's ID, or none
	uint _cursorFrame = 0;                  // its frame, for an animated one
	uint32 _cursorFrameAt = 0;              // getMillis() when it was shown
	Common::Array<uint32> _cursorsWarned;   // missing ones already warned of
	void showGameCursor(uint32 id);
	void animateGameCursor();
	void runMenuInputCheck(); // the self-test's scripted pass (WP-152)
	void runQuitCheck();      // and the Quit scene's (WP-153)
	void runSoundCheck();     // and the Sound scene's (WP-154)
	Audio::SoundHandle _soundHandle; // the Gen 2 sound playSound() started
	Common::Error runGen2();

	// Gen 2 scenes by the game's numbers (WP-153 D3): the application's next
	// and previous scene (+0x184, +0x188), set as 0x43CA30 sets them.
	enum {
		kSceneLevel = 3,
		kSceneQuit = 4,
		kSceneSignIn = 5,
		kSceneMainMenu = 8,
		kSceneSound = 9,
		kSceneSuspects = 10,
		kSceneDiary = 11,
		kSceneGameCenter = 12,
		kSceneSouvenirShop = 13,
		kScenePyramidCenter = 14,
		kScenePyramidEntrance = 15,
		kScenePyramidInterior = 16,
		kSceneServantsChamber = 18,
		kSceneKingsChamber = 20,
		kSceneTown = 21,
		kScenePizzeria = 24,
		kSceneExitGame = 50
	};
	int _scene = 0;
	int _previousScene = 0;
	bool _sceneChanged = false;
	void changeScene(int scene);
	static bool isSceneBuilt(int scene);
	void runMainMenuScene();
	void runQuitScene();
	void runSoundScene();
	void runSignInScene();
	void runSignInCheck(); // the Sign In scene's scripted pass (WP-155)
	void runLevelScene();
	void runLevelCheck();  // the Level scene's scripted pass (WP-156)
	/** A room scene: the Game Center (12), or a GenericScene's room (WP-167) */
	void runRoomScene();
	void runGameCenterCheck(); // the Game Center's scripted pass (WP-157)
	void runGameCenterClicksCheck(); // and its clicks' (WP-158)
	void runToolbarCheck(); // and its toolbar's (WP-159)
	void runSuspectsScene();
	void runSuspectsCheck(); // the Suspects and Clues scene's scripted pass (WP-160)
	void runFilmCheck(); // the films' and Escape's (WP-161)
	void runDiaryScene();
	void runDiaryCheck(); // the Diary's scripted pass (WP-163)
	void runServantsChamberCheck(); // the Servants Chamber's (WP-167)
	void runTownCheck(); // the Town's (WP-168)
	void runPizzeriaCheck(); // the Pizzeria's (WP-169)
	void runPyramidCenterCheck(); // the Pyramid Center's and the Souvenir shop's (WP-170)
	void runPyramidEntranceCheck(); // the Pyramid Entrance's (WP-171)
	void runPyramidInteriorCheck(); // the Pyramid Interior's (WP-172)
	void runLabelStopCheck(); // the labels played with the stop first (WP-173)
	/** The room as runRoomScene() last drew it, the Diary's still picture (WP-163) */
	Graphics::ManagedSurface _roomFrame;
	/** Suspect @p suspect accused: a warning, and the main menu with the player and the save as they were (WP-160 D1) */
	void accuseSuspect(int suspect);
	/** The Game Center's room, from the application's offset 0 (0x402939), or -1 */
	int findGameCenterRoom() const;
	/**
	 * A built GenericScene's room (WP-167): the application's field for
	 * @p scene, by the flag its case reads if any (WP-168: scene 21 reads
	 * none) or the items it asks for (WP-169: scene 24's 0 and 1), then the
	 * GenericScene's one field.
	 * -1, with @p why, if the scene isn't one or the objects don't land.
	 */
	int findGenericRoom(int scene, Common::String &why) const;
	/** Whether @p scene is a GenericScene's room the engine builds: 13 and 14 (WP-170), 15 (WP-171), 16 (WP-172), 18 (WP-167), 21 (WP-168) and 24 (WP-169) */
	static bool isGenericSceneBuilt(int scene);
	uint32 _musicResource = 0xFFFFFFFF; // what playGen2Music() started
	MmfwRoom *_gen2Room = nullptr;      // the room runRoomScene() runs, for the console

	// Gen 2 players, as ScummVM saves named after them (WP-155 D1).
	MmfwGameState _gameState;    // the signed-in player's, or a new one's
	bool _firstSignIn = true;    // the application's +0x508: the music plays (0x402480)
	Audio::SoundHandle _musicHandle; // the music a scene started
	/** The saves that are players and load, by name ignoring case (Inferred) */
	void listGen2Players(Common::Array<Gen2Player> &players);
	/** Read a slot's save into @p state. Returns what is wrong, or an empty string. */
	Common::String readGen2Save(int slot, MmfwGameState &state);
	/** Make a player (0x43CC70): a new state, saved in the first free slot, signed in */
	Common::Error createGen2Player(const Common::String &name, const Common::Array<uint32> &ids);
	/** Sign in a listed player (0x43CF80) */
	void signInGen2(const Gen2Player &player);
	/** Save the signed-in player, if any (0x43CED0) */
	void saveGen2Player();
	/** What Play did (0x44EE70) */
	struct SignInPlay {
		int line = -1;        // the line it plays, by MmfwScripts::kLine*, or -1
		int next = -1;        // the scene its line leads to, or -1
		bool created = false; // a new player was made
		bool loaded = false;  // a saved player was signed in
		Common::String fault;
	};
	/**
	 * Play, as 0x44EE70 does it: the signed-in player saved, then the
	 * selected row's name or the typed one looked for among @p players. A
	 * saved player is signed in and goes to their slot 2; a new name makes a
	 * player, who goes to scene 3; no name plays the name prompt if
	 * @p linePlaying is false. The volumes aren't set (WP-154 D1).
	 */
	SignInPlay playSignIn(const MmfwSignInScene &scene, const Common::Array<Gen2Player> &players, bool linePlaying);
	/** The idle prompt (0x44FD10), by MmfwScripts::kLine*; @p draw is the random draw, or -1 */
	uint getSignInIdleLine(const MmfwSignInScene &scene, int &draw);
	/** Delete the selected player (0x44F120 event 1). Returns whether one was. */
	bool deleteSignInPlayer(MmfwSignInScene &scene, Common::Array<Gen2Player> &players);
	/**
	 * A level chosen, as 0x44E270 does it: the level in slot 3, the scene's
	 * buttons locked (its blocker, Inferred), the mystery drawn (0x4013E0)
	 * and the player saved (0x43CED0). The wait cursor and the next scene are
	 * the caller's.
	 */
	MmfwMystery::Result chooseLevel(MmfwLevelScene &scene, uint32 id);
	/**
	 * Draw a mystery at @p level into the signed-in player's state, with the
	 * culprit setting (D2) and seeds from the engine's random source (D1),
	 * and log it as tools/Get-MmfwScript.ps1 -Mystery gives it.
	 */
	MmfwMystery::Result drawMystery(int level);
	/** Play a sound field's resource on @p handle. Returns false if it can't be played. */
	bool playResource(uint32 resource, Audio::SoundHandle &handle);

	// The Sound scene's sliders and ScummVM's volumes (WP-154 D1): a knob's
	// value is the volume x 4, and the volume the value / 4, truncated.
	/** The volume each of MmfwSoundScene's sliders sets: music, dialog, effects */
	static const char *const kSliderVolumeKeys[3];
	/** Put each of @p scene's knobs at its volume's place */
	static void setSoundKnobs(MmfwSoundScene &scene);
	/** Set slider @p which's volume from its knob's value. Returns the volume. */
	int setSliderVolume(const MmfwSoundScene &scene, uint which);
	/** Whether a Gen 2 sound plays at the speech volume: it has lip sync (WP-150) */
	static bool isSpeechSound(const MmfwSounds &sounds, uint index);
	Common::INIFile _objectIni;
	Room *_currentRoom;
	uint32 _tickBase;  // getMillis() when the room started
	uint32 _ticksDone; // game ticks run since then
	Graphics::Surface _room; // the current room, at its own size

	void checkAllRooms();
	void checkAllExits();
	void checkAllMovies();
	void checkAllClickables();
	void checkAllInventory();
	void checkAllHints();
	void checkProfile();
	void checkMenus();
	void checkSignIn();
	void checkOptionsCredits();
	void checkAccusation();
	void checkMusicFade();
	// Each room's profile section (setup.cpp).
	void saveRoomKeys(Common::INIFile &profile);
	void loadRoomKeys(const Common::INIFile &profile);
	void checkRoomSetup();   // story_check.cpp
	void checkTownCenter();  // story_check.cpp
	void checkStreets();     // story_check.cpp
	void checkStreet1();     // story_check.cpp
	void checkClues();       // story_check.cpp
	void newGameForCheck();  // story_check.cpp
	void checkChases();      // chase_check.cpp
	void checkGhostSpot();   // ghost_spot_check.cpp
	void checkDrawbridge();  // drawbridge_check.cpp
	void checkSouvenirShop(); // souvenir_check.cpp
	void checkGarden();      // garden_check.cpp
	void checkDoors();       // doors_check.cpp
	void checkThrone();      // throne_check.cpp
	void checkDining();      // dining_check.cpp
	void checkMaria();       // maria_check.cpp
	void checkKitchen();     // kitchen_check.cpp
	void checkEwan();        // ewan_check.cpp
	void checkStorage();     // storage_check.cpp
	void checkArmory();      // armory_check.cpp
	void checkArenas();      // arena_check.cpp
	void checkBrad();        // brad_check.cpp
	void checkPassages();    // passage_check.cpp
	void checkGallery();     // gallery_check.cpp
	void checkKST();         // kst_check.cpp
	void checkMaze();        // maze_check.cpp
	void checkMazeInterior(); // maze_interior_check.cpp
	void checkBelowBalcony(); // below_balcony_check.cpp
	void checkWizards();     // wizards_check.cpp
	void checkPrincess();    // princess_check.cpp
	void checkWizardsBedroom(); // wizards_bedroom_check.cpp
	void checkWizardsRule(); // wfr_check.cpp
	void checkIdles();       // idle_check.cpp
	void checkDebugTools();  // debug_tools_check.cpp
	void checkMagnetCore();  // magnet_check.cpp
	void checkMagnetRooms(); // magnet_room_check.cpp
	int _checkSprite = -1;   // a sprite a check waits on

	// Hotspot Magnet's provider (magnet_provider.cpp): each sprite's point,
	// by the step it was found on (4.5).
	struct MagnetPoint {
		uint32 step;
		Common::Point point;
	};
	Common::HashMap<int, MagnetPoint> _magnetPoints;
	uint32 _magnetRoomEntries = 0;        // showRoom() calls, for hotspotDirty()
	uint32 _magnetSignature = 0;          // what getHotspotPositions() last listed
	/**
	 * listTargets(), with each eligible target that got no point though its
	 * box reaches the screen (a sprite covered, or too thin for the grid).
	 */
	void buildMagnetTargets(Common::Array<Graphics::HotspotInfo> &targets, Common::Array<MagnetTarget> &ids,
	                        Common::Array<MagnetTarget> *unpointed);
	/** The first point of @p sprite's box, centre then 4 px rings, on screen, hitting it, and not in @p used. */
	bool findMagnetPoint(int sprite, const Common::Array<Common::Point> &used, Common::Point &point);
	/** What the list depends on, hashed; without the room entries for a check. */
	uint32 getMagnetSignature(bool withEntries) const;
	bool _checking = false;
	Music *_music = nullptr;
	/** One game tick as run() does it; true if it asks for another room. */
	bool tickOnce(Common::String &nextRoom, int &movie);
	void logProfile(const char *what, const Common::String &text);

	// The player profile (profile.cpp): the original's <name>.sav, which a
	// ScummVM save holds.
	Common::INIFile _profile;   // as last read, so keys not modelled survive
	Common::String _startRoom;  // game +0x24C: the last room that isn't a menu
	static bool isMenuRoom(const Common::String &room);
	void buildProfile(Common::INIFile &profile);
	bool applyProfile(const Common::INIFile &profile);
	bool readProfileText(const Common::String &text, Common::INIFile &profile);
	void drawRoom();
	// The hit overlay (debug_tools.cpp): drawn on a copy of the room, from
	// hitTest() at every _hitStep-th point. A full pass (step 1) took 145 ms
	// in Phantom's town (WP-130), too slow while a room animates; every
	// second point is a quarter of that.
	bool _hitOverlay = false;
	int _hitStep = 2;
	uint32 _hitOverlayMillis = 0;
	Common::Array<int16> _hitMap;
	Graphics::Surface _hitFrame;
	void buildHitOverlay(const Graphics::Surface &room, Graphics::Surface &out);
	bool isInventoryObject(const Common::String &name) const;
	void updateHover(int x, int y);
	bool handleMouse(bool click, const Common::Point &p);
	/** One host event, as the run loop takes it: the mouse, the button, the skip keys. Returns true if the screen changed. */
	bool handleEvent(const Common::Event &e);
	/** The button came up at @p p: the room's class sees it over the sprite there, unless input is held. */
	bool handleRelease(const Common::Point &p);

	// Room classes (class.h), built once per room name and kept, as the
	// original's factory builds them when the game starts.
	Common::HashMap<Common::String, RoomClass *> _roomClasses;
	RoomClass *_roomClass = nullptr;
	bool _mouseDown = false;

	// Hotspot Magnet's input (magnet_input.cpp; WP-162, its plan's 4.2 C-E,
	// 6.1-6.2): with Hotspot Assist on in a Gen 1 game, the remote's D-pad
	// moves the cursor between targets and OK clicks. With it off, none of
	// this runs.
	bool _magnetOn = false;
	HotspotMagnet::InputAdapter _magnetInput;
	/** Where the cursor adapter last put the cursor, or (-1, -1). */
	Common::Point _magnetWarp = Common::Point(-1, -1);
	/** Ticks until a click's release, or -1 for none pending; and where. */
	int _magnetReleaseTicks = -1;
	Common::Point _magnetReleaseAt;
	/** A Magnet button's start or end, from its keymap or a test verb. Returns true if the screen changed. */
	bool magnetAction(HotspotMagnet::Action action, bool start);
	/** What the adapter asked: a press, a click, a mode switch. */
	bool applyMagnetResult(const HotspotMagnet::Result &result);
	/** A press in Magnet mode (5.5, 6.1): rebuild, from the target under the cursor, navigate(), move there. */
	bool magnetNavigate(HotspotMagnet::Direction dir, bool repeat);
	/** A short OK (6.1). */
	bool magnetOk();
	/** The mode, with the direction keymap on in Magnet mode only (6.2). */
	void setMagnetMode(HotspotMagnet::Mode mode, const char *why);
	/** The cursor adapter (D; 4.5): warp, then a pushed EVENT_MOUSEMOVE. Never while a release is pending. */
	void moveCursorTo(const Common::Point &p);
	/** Activation (E; H9): the button down through handleMouse(), its release after a game tick. */
	bool magnetClick(const Common::Point &p);
	/** Once per game tick: the adapter's tick, and a release that's due. */
	bool tickMagnet();
	/** A pending release, made now: _mouseDown cleared and handleRelease(), as a real button-up. */
	bool releaseMagnetClick();
	/** A room change, a movie or a pause (6.2): the hold ends with no click, a pending release is made. */
	void resetMagnetInput(const char *why);
	/** The test_script verbs nav, ok, okhold, okend and magnet (12.7). @p known is false for any other. */
	bool runMagnetVerb(const Common::String &step, bool &known);
	void checkMagnetAdapter(); // input_check.cpp
	void checkMagnetInput();   // magnet_input_check.cpp
	int _difficulty = 0;            // game +0x160
	Common::String _requestedRoom;  // game vtable +0x04 / +0x08
	int _requestedMovie = -1;
	int _requestedLoad = -1;        // a player's save slot to load (game +0x58)
	int _lastMovie = -1;            // game +0x90, set by the main loop (0x4362E0)
	// Big Head's scene, background and the room after (game +0x220, +0x228,
	// +0x230), and a clue found and not yet named (+0x109).
	Common::String _bigHeadScene, _bigHeadBackground, _bigHeadNext;
	bool _newClue = false;
	// The button sound playing (the original's global 0x475F50), shared by
	// every button room.
	Common::String _buttonSound;
	// The signed-in player (game +0x16C) and the save slot that holds their
	// profile, or -1.
	Common::String _playerName;
	int _playerSlot = -1;
	// Set while a save loads: the room it starts in is shown from inside the
	// load, with the save still open for reading.
	bool _loadingSave = false;
	void setStoryValues();
	bool runTestScript();
	// The debug panel's commands, run by the loop (debug_tools.cpp).
	Common::Array<Common::String> _debugRequests;
	bool runDebugRequests();
	Common::Array<Common::String> _testSteps;
	uint _testStep = 0;
	uint32 _testNext = 0;
	bool _testLoaded = false;
	void clickExit(int sprite);
	int _hover;     // sprite under the mouse, or -1
	int _lastHover;
	Sound *_sound;
	RoomScript *_script;
	Inventory *_inventory;
	Common::Point _mousePos;
	// Movies played this session: those can be skipped (0x42DE10).
	Common::HashMap<int, bool> _seenMovies;
	// Exits taken this session; the original keeps them in its save's
	// Exits section, so each exit's scene plays once.
	Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _takenExits;

protected:
	// Engine APIs
	Common::Error run() override;
	/** The main menu or a dialog: Hotspot Magnet's hold and pending release end (its plan's 6.2). */
	void pauseEngineIntern(bool pause) override;

public:
	TerraglyphEngine(OSystem *syst, const TerraglyphGameDescription *gameDesc);
	~TerraglyphEngine() override;

	uint32 getFeatures() const;

	/**
	 * Returns the game Id
	 */
	Common::String getGameId() const;

	/**
	 * Returns the engine generation (1, 2 or 3) from the detection table
	 */
	TerraglyphGeneration getGeneration() const;

	/**
	 * Returns the Gen 1 art file, or nullptr until run() opens it
	 */
	ArtArchive *getArt() const { return _art; }

	/**
	 * Returns an open Gen 2 MMFW archive by file name, ignoring case, or
	 * nullptr
	 */
	MmfwArchive *getMmfw(const Common::String &fileName) const;

	/** The pictures of an open Gen 2 archive, or nullptr */
	const MmfwPictures *getPictures(const MmfwArchive *archive) const;

	/**
	 * Show a Gen 2 picture's top left 640x480 over black. Returns false,
	 * after a warning, if it can't be decoded.
	 */
	bool showPicture(const MmfwPictures &pictures, uint index);

	/** The sounds of an open Gen 2 archive, or nullptr */
	const MmfwSounds *getSounds(const MmfwArchive *archive) const;

	/** The films of an open Gen 2 archive, or nullptr (WP-161) */
	const MmfwFilms *getFilms(const MmfwArchive *archive) const;

	/** The Gen 2 scripts' objects, or nullptr if there are none (WP-151) */
	const MmfwScripts *getScripts() const { return _scripts; }
	/** The Gen 2 room scene 12, or a GenericScene's, runs, or nullptr (WP-157) */
	MmfwRoom *getGen2Room() const { return _gen2Room; }
	/**
	 * scene_go (WP-167 D1): from the open room, built Gen 2 scene @p scene
	 * as if arriving from @p from. Returns what is wrong, or "".
	 */
	Common::String debugGoScene(int scene, int from);
	/** The signed-in Gen 2 player's game state, or a new one's (WP-155) */
	const MmfwGameState &getGen2State() const { return _gameState; }

	/** The open Gen 2 pictures and sounds archives, for the scripts' resources */
	Common::Array<const MmfwArchive *> getResourceArchives() const;
	/** Every open Gen 2 archive, the films' too (WP-157) */
	Common::Array<const MmfwArchive *> getMmfwArchives() const;

	/**
	 * A room's music, looping, at the music volume (0x43CB90, WP-157): unless
	 * it already plays, or always if @p restart (op 15, 0x43CC30). None
	 * stops it.
	 */
	void playGen2Music(uint32 music, bool restart);
	/** The music stopped (op 16, 0x43CC50) */
	void stopGen2Music();

	/**
	 * A scripts' picture or sound field as "<archive> <member> <name>",
	 * "none", or what is wrong with it
	 */
	Common::String describeResource(uint32 value, bool picture) const;

	/**
	 * Compose the main menu, as the scripts describe it, into a 640x480
	 * @p frame: theMummyApplication's main menu scene, its background at
	 * (0, 0), then each button's picture at rest at its place (WP-151 D1).
	 * Returns false, after a warning, if a step is missing; else
	 * @p summary says what was drawn.
	 */
	bool composeMainMenu(Graphics::ManagedSurface &frame, Common::String &summary) const;

	/**
	 * Play a Gen 2 sound once, in place of the one before. Returns false,
	 * after a warning, if it can't be decoded.
	 */
	bool playSound(const MmfwSounds &sounds, uint index);
	/** The same on @p handle, in place of the sound it plays (WP-153) */
	bool playSound(const MmfwSounds &sounds, uint index, Audio::SoundHandle &handle);
	void stopSound();

	/**
	 * Returns the Gen 1 sound files, or nullptr until run() opens them
	 */
	Sound *getSound() const { return _sound; }

	/**
	 * Returns the inventory, or nullptr until run() creates it
	 */
	Inventory *getInventory() const { return _inventory; }

	/** The INI file of the game's objects */
	const Common::INIFile &getObjectIni() const { return _objectIni; }

	// For room classes.
	Room *getRoom() const { return _currentRoom; }
	RoomScript *getScript() const { return _script; }
	/** The sprite under the mouse, or -1. */
	int getHover() const { return _hover; }
	bool isMouseDown() const { return _mouseDown; }
	/** The button sound playing (0x475F50), or empty. */
	Common::String &buttonSound() { return _buttonSound; }
	/** Go to @p room after the current tick, after @p movie if 0-74 (game vtable +0x04, +0x08). */
	void requestRoom(const Common::String &room, int movie = -1);
	/** A room change asked for and not yet made (game +0x08 not empty). */
	bool hasRequestedRoom() const { return !_requestedRoom.empty(); }
	/** Leave by a room's exit (vtable +0x24) for @p room: no scene, no walk. */
	void exitTo(const Common::String &room, int movie = -1);
	/** Quit the game (game +0x110), or only log it during the checks. */
	void requestQuit();
	int getDifficulty() const { return _difficulty; }
	void setDifficulty(int level) { _difficulty = level; }
	/** The story's first room: ROOM_P01_Town_Center, ROOM_P01_Drawbridge. */
	Common::String getFirstGameRoom() const;
	/** The class of @p room, built on first use, or nullptr for the base class. */
	RoomClass *getRoomClass(const Common::String &room);
	/** The game's music (setup.h). */
	Music *getMusic() const { return _music; }
	/** Whether @p name is one of ClueOwners0-4 (game +0xD8, 0x40A870). */
	bool isClueOwner(const Common::String &name) const;
	/** Whether @p clue is one of CluesFound0-4 (game +0xB0, 0x4301A0). */
	bool isClueFound(const Common::String &clue) const;
	/** The clue @p suspect gives, once (Showdown's game vtable +0x44, 0x42F990; clues.cpp). */
	void giveClue(const Common::String &suspect);
	/** Whether @p name is one of the game's five suspects in its clue table (clues.cpp). */
	bool isSuspect(const Common::String &name) const;

	/**
	 * The debug tools (debug_tools.cpp), for the console, the test_script
	 * driver and a debug panel. Each writes only through the engine's own
	 * setter, logs a line that starts "Debug:", and returns false, changing
	 * nothing, if it refuses.
	 */
	bool isRoomName(const Common::String &name) const;
	/** Enter a room as an exit does (showRoom()). */
	bool debugGotoRoom(const Common::String &name);
	/** Set a [Game] value: "Yes" or "No" for a flag, digits for a number. */
	bool debugSetGameValue(const Common::String &key, const Common::String &value);
	/** The clue a suspect gives (giveClue()); only one of the game's suspects. */
	bool debugGiveClue(const Common::String &suspect);
	/** An inventory object into the first free slot, or out of its slot. */
	bool debugAddItem(const Common::String &name);
	bool debugRemoveItem(const Common::String &name);
	/** The hit overlay on or off; the room is drawn again. */
	void setHitOverlay(bool on);
	bool getHitOverlay() const { return _hitOverlay; }
	/** The sprite the overlay last showed at (@p x, @p y), or -1. */
	int getHitOverlaySprite(int x, int y) const;
	/**
	 * The [Game] section's keys and values; none before the section exists
	 * (INIFile::getKeys() reads through a missing section).
	 */
	Common::INIFile::SectionKeyList getGameValues() const {
		return _profile.hasSection("Game") ? _profile.getKeys("Game") : Common::INIFile::SectionKeyList();
	}
	/**
	 * One debug command, in the test_script verbs' form ("room ROOM_name",
	 * "game Key value", "give", "take", "clue", "hits", "sound",
	 * "sound_stop", "movie"). @p known is false for any other verb. Returns
	 * false if the operation refused.
	 */
	bool runDebugCommand(const Common::String &line, bool &known);
	/** A command for the run loop to run before its next tick (the debug panel's way in). */
	void queueDebugCommand(const Common::String &line) { _debugRequests.push_back(line); }
	/** object.ini's inventory objects, by name. */
	Common::Array<Common::String> getInventoryObjectNames() const;
	/** The game's five suspects, in its clue table's order (clues.cpp). */
	Common::Array<Common::String> getSuspects() const;
	/** The profile's StartRoom: the last room that isn't a menu. */
	const Common::String &getStartRoom() const { return _startRoom; }
	/** Whether the current room has a class of its own. */
	bool hasRoomClass() const { return _roomClass != nullptr; }
	Room *getCurrentRoom() const { return _currentRoom; }
	/** Every room's class, in the art file's room order, built if need be (the factory, 0x42E0E0). */
	Common::Array<RoomClass *> getAllRoomClasses();
	Common::Point getMousePos() const { return _mousePos; }

	/**
	 * A new game (game vtable +0x4C): the level, the story's state, the
	 * player, the movies seen, every room's class (0x435780) and the
	 * inventory (+0x50) back to the start, StartRoom the level select.
	 * Showdown's also sets its story's values (0x42DBC0).
	 */
	void newGame();
	/** The saved players: the saves whose description is a player's name, by name. */
	void listPlayers(Common::Array<Common::String> &names, Common::Array<int> &slots);
	/** Sign in as @p name, whose profile is in @p slot, or in a free slot if -1. */
	void signIn(const Common::String &name, int slot);
	const Common::String &getPlayerName() const { return _playerName; }
	int getPlayerSlot() const { return _playerSlot; }
	/** Load the profile in @p slot after the current tick (game +0x58). */
	void requestLoad(int slot) { _requestedLoad = slot; }
	/** Delete the profile in @p slot. */
	void deletePlayer(int slot);
	/**
	 * Play @p scene in ROOM_Big_Head over @p background (BIG_HEAD_BG_...),
	 * then go to @p next: game +0x220, +0x228 and +0x230, then game vtable
	 * +0x04. An empty scene leaves the last one, as the original does.
	 */
	void startBigHead(const Common::String &scene, const Common::String &background, const Common::String &next, int movie = -1) {
		if (!scene.empty())
			_bigHeadScene = scene;
		_bigHeadBackground = background;
		_bigHeadNext = next;
		requestRoom("ROOM_Big_Head", movie);
	}
	const Common::String &getBigHeadScene() const { return _bigHeadScene; }
	const Common::String &getBigHeadBackground() const { return _bigHeadBackground; }
	const Common::String &getBigHeadNext() const { return _bigHeadNext; }
	/** A clue just found (game +0x109): Scrappy names it when the suspects and clues next open. */
	void setNewClue(bool found) { _newClue = found; }
	bool hasNewClue() const { return _newClue; }
	/** The last movie played (game +0x90), or -1. */
	int getLastMovie() const { return _lastMovie; }
	/** Every movie in the history counts as seen (0x40B0D0, after the credits). */
	void markAllMoviesSeen();

	/**
	 * The story's values in the profile's Game section, as the original
	 * keeps them on the game object and writes them (0x42F3A0): set by the
	 * new game (Showdown 0x42DBC0) and by the story rooms, saved and loaded
	 * with the profile. Flags read true only for "Yes" (0x40A170); numbers
	 * read with atoi (0x40A0F0); a missing key reads false, 0 or "".
	 */
	bool hasGameValue(const Common::String &key) const { return _profile.hasKey(key, "Game"); }
	bool getGameFlag(const Common::String &key) const;
	int getGameInt(const Common::String &key) const;
	Common::String getGameString(const Common::String &key) const;
	void setGameFlag(const Common::String &key, bool value) { _profile.setKey(key, "Game", value ? "Yes" : "No"); }
	void setGameInt(const Common::String &key, int value) { _profile.setKey(key, "Game", Common::String::format("%d", value)); }
	void setGameString(const Common::String &key, const Common::String &value) { _profile.setKey(key, "Game", value); }

	/**
	 * Draws a room as it is set up on entry: its layers and every placement
	 * at step 0, in the original's draw order
	 */
	bool showRoom(const Common::String &name);

	/**
	 * Play movie @p id (BK.NNN) to its end, or until skipped once it has been
	 * seen. Returns false, after a warning, if the file can't be played.
	 */
	bool playMovie(int id);
	/** Ids 0 and 25-28 (0x42DE10). */
	static bool isTitleMovie(int id) { return id == 0 || (id >= 25 && id <= 28); }

	/**
	 * Gets a random number
	 */
	uint32 getRandomNumber(uint maxNum) {
		return _randomSource.getRandomNumber(maxNum);
	}

	/**
	 * Hotspot Magnet's provider (magnet_provider.cpp; its plan's 4.3-4.6,
	 * 5.5). Every target now (4.6), one per interaction (H22), each with its
	 * point; the same list serves ScummVM's show-all display.
	 */
	void listTargets(Common::Array<Graphics::HotspotInfo> &targets, Common::Array<MagnetTarget> &ids);
	void getHotspotPositions(Common::Array<Graphics::HotspotInfo> &hotspots) override;
	/**
	 * True only after a room change, or a sprite's step, place or visibility,
	 * or the click gate, changed since getHotspotPositions() last listed (6.5).
	 */
	bool hotspotDirty() const override;
	/** The target under @p p (5.5's hover row): its index in @p ids, or -1. */
	int targetAt(const Common::Array<MagnetTarget> &ids, const Common::Point &p);
	/** How far the cursor may be from where Magnet put it and still be at the selection's point (5.5). */
	static const int kMagnetPointSlack = 2;
	/**
	 * 5.5's `current`: the selection (null for none) while the cursor is
	 * within kMagnetPointSlack of @p warp, the point the cursor was last moved
	 * to and still the selection's point; else the target under the cursor;
	 * else -1. @p dropped is set when a selection was given and didn't hold.
	 */
	int magnetCurrent(const Common::Array<Graphics::HotspotInfo> &targets, const Common::Array<MagnetTarget> &ids,
	                  const MagnetTarget *selection, const Common::Point &cursor, const Common::Point &warp, bool &dropped);

	bool hasFeature(EngineFeature f) const override {
		return f == kSupportsReturnToLauncher || f == kSupportsLoadingDuringRuntime || f == kSupportsSavingDuringRuntime;
	}

	Common::Error loadGameState(int slot) override;
	/** Not from the menus: Sign In's new game isn't worth the autosave slot. */
	bool canSaveAutosaveCurrently() override;
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override;
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave = false) override;
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;

	/** The profile as it would be saved now, as INI text. */
	Common::String getProfileText();
	/** Read a profile (0x42F640) and go to its StartRoom. */
	bool loadProfile(const Common::INIFile &profile);
};

extern TerraglyphEngine *g_engine;
#define SHOULD_QUIT ::Terraglyph::g_engine->shouldQuit()

} // End of namespace Terraglyph

#endif // TERRAGLYPH_TERRAGLYPH_H
