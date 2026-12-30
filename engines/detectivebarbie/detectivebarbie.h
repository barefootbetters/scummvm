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

#ifndef DETECTIVEBARBIE_DETECTIVEBARBIE_H
#define DETECTIVEBARBIE_DETECTIVEBARBIE_H

#include "common/random.h"
#include "engines/advancedDetector.h"
#include "engines/engine.h"
#include "graphics/managed_surface.h"
#include "graphics/surface.h"
#include "gui/debugger.h"
#include "detectivebarbie/actors.h"
#include "detectivebarbie/lines.h"
#include "detectivebarbie/names.h"
#include "detectivebarbie/photos.h"
#include "detectivebarbie/room.h"
#include "detectivebarbie/script.h"
#include "detectivebarbie/sound.h"
#include "detectivebarbie/state.h"
#include "detectivebarbie/text.h"

namespace Video {
class VideoDecoder;
}

namespace DetectiveBarbie {

/** The game's own numbers for its places. */
enum Place {
	kPlaceBallroom = 1,
	kPlaceLobby = 2,
	kPlaceHangGlider = 3,
	kPlaceLighthouse = 4,
	kPlaceLighthouseInside = 5,
	kPlaceFrontDesk = 6,
	kPlaceKitchen = 7,
	kPlaceHoneymoonSuite = 8,
	kPlaceAttic = 9,
	kPlaceGreenhouse = 10,
	kPlaceStudy = 11,
	kPlaceLanding = 12,
	kPlaceBoathouse = 13,
	kPlaceLibrary = 14,
	kPlaceGazebo = 15,
	kPlaceFacade = 16,
	kPlaceGameRoom = 17,
	kPlaceBeach = 18,
	kPlaceGondola = 19,
	kPlaceMaze = 20,
	kPlaceLauncher = 21,
	kPlaceBeachRacers = 22,
	kPlaceBoats = 23,
	kPlaceSpyglass = 24,
	kPlaceAtticWindow = 25,
	kPlaceBalloon = 26,
	kPlacePostcards = 27,
	kPlaceEnding = 254
};

/** The story numbers its places differently. */
enum { kStoryBallroom = 2, kStoryFrontDesk = 3, kStoryLighthouse = 4, kStoryGazebo = 5, kStoryKitchen = 7, kStoryHangGlider = 14 };

/** Where tools lie that the story puts there. */
enum { kChandelierSpot = 49 };

enum OpenableNumber {
	kOpenCloche,
	kOpenBarrel,
	kOpenBench,
	kOpenStudyCloth,
	kOpenStudyCurtain,
	kOpenHoneymoonFront,
	kOpenHoneymoonWardrobe,
	kOpenHoneymoonTable,
	kOpenHoneymoonBed,
	kOpenAtticTrunk,
	kOpenAtticCupboard,
	kOpenAtticCloset,
	kOpenGreenhousePot,
	kOpenKitchenCupboard,
	kOpenKitchenOven,
	kOpenKitchenDrawer,
	kOpenLighthouseChest,
	kOpenLighthouseLocker,
	kOpenGameRoomBox,
	kOpenGameRoomBoxAgain
};

enum PersonNumber {
	kPersonProfessor,
	kPersonZach,
	kPersonLeBeau,
	kPersonMolly,
	kPersonHarry
};

enum Lips {
	kLipsTalker,
	kLipsBarbie,
	kLipsBecky,
	kLipsKen,
	kLipsCount
};

struct FlatRoom;
struct FlatWay;

struct EntranceSpot {
	int x, y, z, frame;
};

class Chase;

class DetectiveBarbieEngine : public Engine {
	friend class Chase;
	friend class Race;
	friend class Glider;
	friend class Console;
	friend class FlatScreen;
	friend class SignIn;
	friend class Badge;
	friend class PostcardRack;
	friend class PostcardPrinter;
	friend class Final;
	friend class Scrapbook;
	friend class Computer;
	friend class TestScript;

public:
	/** Where an actor starts. A frame of -1 is for later. */
	struct Spot {
		int x, y, z, frame, scale;
		bool noDepth;
	};
	enum { kMazePaths = 37 };

	DetectiveBarbieEngine(OSystem *syst, const ADGameDescription *desc);
	~DetectiveBarbieEngine() override;

	Common::Error run() override;
	bool hasFeature(EngineFeature f) const override;
	bool canLoadGameStateCurrently(Common::U32String *msg = nullptr) override;
	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave = false) override;
	/** The room she's in, even while the Crime Computer is open. */
	void makeThumbnail(Graphics::Surface &thumb);

protected:
	void pauseEngineIntern(bool pause) override;

private:
	// Rooms
	void signIn();
	void openComputer();
	void sayName(const Common::String &name);
	Common::Error sync(Common::Serializer &s);
	void enterRoom(int place, int entrance);
	void leaveTo(int place, int entrance);
	void enterChase(int place);
	void showLogos();
	void playMovie(const char *name);
	void playMovie(const char *name, const char *sound);
	void lookOut(int place);
	void playEnding();
	void showPostcards();
	/** Loads a page to print. */
	bool loadPage(const Common::Path &name, Graphics::ManagedSurface &page);
	/** On paper, or as a picture. ScummVM asks which. */
	void print(const Graphics::ManagedSurface &page);
	/** Opens the scrapbook. True if there's a new picture for the frame. */
	bool choosePhoto(PhotoFrame frame);
	void openScrapbook();
	void roomLoop();
	void wipe(bool in);
	void dimEdges();
	void handleEvents();
	void enterBallroom(int entrance);
	void enterBeach(int entrance);
	void enterAttic(int entrance);
	void enterBoathouse(int entrance);
	void enterFacade(int entrance);
	void enterFrontDesk();
	void enterGameRoom(int entrance);
	void enterGazebo();
	void enterGreenhouse();
	void enterHoneymoonSuite();
	void enterKitchen(int entrance);
	void enterLanding(int entrance);
	void enterLauncher();
	void enterLibrary(int entrance);
	void enterLighthouse(int entrance);
	void enterLighthouseInside();
	void enterLobby(int entrance);
	void enterMaze(int entrance);
	void enterStudy();

	// Actors
	int spawn(Routine routine, const SpriteFile &sprites, int x = 0, int y = 0, int z = 0, int frame = -1, int p0 = 0, int p1 = 0, int p2 = 0, int p3 = 0);
	Actor &add(Routine routine, const SpriteFile &sprites, const Spot &at, int p0 = 0, int p1 = 0, int p2 = 0, int p3 = 0);
	void spawnBarbie(const EntranceSpot &spot);
	void spawnClue(int spot);
	void kill(Actor &actor);
	Actor *findActor(int id);
	Actor &other(const Actor &me, int offset) { return _actors[(int)(&me - _actors) + offset]; }
	void callRoutine(Actor &me, Routine routine);
	void endRoutine(Actor &me);
	void updateActors();
	void sendToActorsAt(const Actor &from, int message);
	void drawOrder(Common::Array<int> &order) const;
	void drawActors(bool inGlass = false);
	void drawActorShadow(const Actor &a);
	void drawGlass();
	int walk(Actor &me, int dx, int dz);
	void sidestep(Actor &me);
	void flyTo(Actor &me, int x, int y, int z, int percent);

	// Barbie
	static int standing(int direction);
	static int walking(int direction);
	static int nextFacing(int from, int to);
	void startBarbie(Actor &me);
	bool isBarbieBored(const Actor &me);
	void measureStep(const Actor &me);
	void placeMouse(int x, int y);
	void centerMouse();
	Routine barbieWithoutControls(const Actor &me) const;
	void actBarbie(Actor &me);
	void actBarbieStand(Actor &me);
	void actBarbieLeavePiano(Actor &me);
	void actBarbieFirstScene(Actor &me);
	void actBarbieLastScene(Actor &me);
	void actBarbieInMaze(Actor &me);
	void actBarbieFidget(Actor &me);
	void actBarbieFaceTalker(Actor &me);
	void actBarbiePhoto(Actor &me);
	Routine checkExits(Actor &me);
	void openDoor(int id);
	void actWaitForDoor(Actor &me);
	void actLeaveLobbyByLift(Actor &me);
	void actLeaveLandingByLift(Actor &me);
	void actLeaveForMaze(Actor &me);
	void actBoardGondola(Actor &me);
	void actClimbToAttic(Actor &me);

	// Barbie in the rooms that are one screen
	static const FlatRoom &flatRoom(int place);
	static const FlatWay *flatWay(const FlatRoom &room, int direction);
	void spawnFlatBarbie(int entrance = 0);
	void pointAcross(Actor &me);
	void actFlatBarbie(Actor &me);
	void actFlatTurn(Actor &me);
	void actFlatWait(Actor &me);
	Routine flatExit(Actor &me);
	void actLeaveByBeachDoor(Actor &me);
	void actLeaveForLibrary(Actor &me);
	void actLookOutside(Actor &me);
	void actLeaveLighthouse(Actor &me);
	void actEnterLighthouse(Actor &me);
	void actRideDown(Actor &me);

	// On top of every room
	void actPointer(Actor &me);
	void actGlassButton(Actor &me);
	void actComputerButton(Actor &me);
	void putClue(Actor &me);
	void takeClue(Actor &me);
	void actClue(Actor &me);
	void actClueFound(Actor &me);
	void actClueMarker(Actor &me);

	// In more than one room
	static bool isPictureSpot(int spot) { return spot == 29 || spot == 46 || spot == 48 || spot == kChandelierSpot; }
	int addOpenable(const SpriteFile &sprites, OpenableNumber which);
	void addOpenable(const SpriteFile &sprites, OpenableNumber which, int clueSpot);
	void addHiddenTool(int spot, int thing);
	static int nextInOrder(const byte *order, int count, int at, int value);
	void actSwitch(Actor &me);
	void actLoop(Actor &me);
	void actStill(Actor &me);
	void actGlassMarker(Actor &me);
	void actGlassLoop(Actor &me);
	void actRoomDoor(Actor &me);
	void actOpenable(Actor &me);
	void actHiddenClue(Actor &me);
	void actTool(Actor &me);
	void actBarbieAlone(Actor &me);
	void actLastPicture(Actor &me);
	void actChasePrize(Actor &me);
	void actRunaway(Actor &me);

	// People
	void addPerson(const SpriteFile &sprites, PersonNumber number, int x, int y, int z);
	void loadLips(Lips whose, const Common::String &name);
	void fidget(Actor &me);
	void actPerson(Actor &me);
	void actSceneSpeech(Actor &me);
	void actConversation(Actor &me);
	void actSmallTalk(Actor &me);
	void actBlink(Actor &me);
	void actTalkerMouth(Actor &me);
	void actBarbieMouth(Actor &me);

	// Lobby
	void actLobbyLiftDoor(Actor &me);
	void actLobbyLiftCar(Actor &me);
	void actLobbyLiftDial(Actor &me);
	void actLobbyLiftButton(Actor &me);
	void actPictureHint(Actor &me);
	void actPictureTile(Actor &me);
	void actPostcardRack(Actor &me);
	void actBell(Actor &me);

	// Study
	void actFirstPicture(Actor &me);
	void actFirstTool(Actor &me);
	void actBadgeButton(Actor &me);

	// Front desk
	void actDeskDrawer(Actor &me);
	void actDeskTile(Actor &me);
	void actDeskLines(Actor &me);

	// Kitchen and attic
	void actKitchenHatch(Actor &me);
	void actAtticDoor(Actor &me);
	void actAtticWindow(Actor &me);

	// Greenhouse
	void actCrystalSpot(Actor &me);

	// Gazebo
	void actGazeboDoor(Actor &me);
	void actGazeboWeight(Actor &me);

	// Lighthouse
	void actLighthouseGondola(Actor &me);
	void actLighthouseRunaway(Actor &me);
	void actGlobeCase(Actor &me);
	void actGlobe(Actor &me);
	void actGlobeButton(Actor &me);
	void actShip(Actor &me);
	void actSpyglass(Actor &me);

	// Game room
	void actGearBox(Actor &me);
	void actGameRoomDoor(Actor &me);
	void actGearWheel(Actor &me);

	// Launcher game
	void actLauncherBarbie(Actor &me);
	void actLauncher(Actor &me);
	void actLauncherTube(Actor &me);
	void actLauncherBall(Actor &me);
	void actLauncherWave(Actor &me);
	void actLauncherTarget(Actor &me);
	void actLauncherBelts(Actor &me);
	void actLauncherScore(Actor &me);
	void actLauncherWinner(Actor &me);
	void actLauncherHelp(Actor &me);
	void actLauncherHarry(Actor &me);
	void hitLauncherTarget(Actor &target);
	bool isLauncherAimed(int launcher, int x, int &y) const;

	// Landing
	void actLandingLiftDoor(Actor &me);
	void actLandingLiftCar(Actor &me);
	void actLandingLiftDial(Actor &me);
	void actLandingLiftButton(Actor &me);
	void actLandingLiftFront(Actor &me);
	void pastePhotos();
	void actPhotoButton(Actor &me);

	// Library
	void actSecretDoor(Actor &me);
	void actPortraitPiece(Actor &me);
	void throwPiece(int piece, int frame, int x, int y, int z, int percent);
	void actThrownPiece(Actor &me);
	void actFamily(Actor &me);
	void actGiveLaptop(Actor &me);

	// Beach and boathouse
	void actGondola(Actor &me);
	void actBecky(Actor &me);
	void actBalloonWheel(Actor &me);
	void actBalloonDrop(Actor &me);
	void actBalloonBasket(Actor &me);

	// Ballroom
	void actPianoLid(Actor &me);
	void actChandelier(Actor &me);
	void actChandelierPrize(Actor &me);
	void actPianoNote(Actor &me);
	void actPianoKey(Actor &me);

	// Maze
	enum { kNoBranch = 100000 };
	bool isMazePathAcross(int path) const;
	int findMazePath(int node, bool across, bool from, int except = -1) const;
	int mazeBranchDistance(const Actor &me, bool ahead, bool from) const;
	int mazeDirection(const Actor &me) const;
	void walkMaze(Actor &me, int direction, int distance);
	int nearestMazePath(const Actor &me) const;

	bool chance(int oneIn) { return _random.getRandomNumber(oneIn - 1) == 0; }

	const ADGameDescription *_desc;
	Common::RandomSource _random;
	Graphics::Surface _screen;
	Room _room;
	Sound _sound;
	Lines _lines;
	SpriteFile _general;           ///< gen.s16: Barbie, the pointer, the clues
	GameState _state;
	Names _names;
	Text _text;
	Common::String _playerName;    ///< Lower case, as in the list of names

	enum { kMaxActors = 250 };
	Actor _actors[kMaxActors];
	int _actorCount = 0;
	struct Mail {
		int actor, message;
	};
	Common::Array<Mail> _mail;

	uint32 _now = 0;
	int _place = 0, _entrance = 0;
	int _nextPlace = kPlaceLobby, _nextEntrance = 0;
	bool _leaving = false;
	bool _signInNext = true;       ///< A new game starts at the sign-in screen
	struct {
		bool set = false;
		int x = 0, y = 0, z = 0, facing = 0;
	} _loadedSpot;                 ///< Where a loaded game puts Barbie

	// The screens that aren't rooms
	int _flatScreens = 0;
	bool _dark = true;             ///< Between two wipes
	bool _wipeIn = false, _wipeOut = false; ///< At the end of this frame
	bool _computerWanted = false;
	int _photoFrameWanted = -1;    ///< The scrapbook opens for it at the end of this frame
	int _computerOpened = 0;       ///< It has five greetings, one after the other
	Graphics::Surface _roomPicture; ///< For saved games' pictures

	// Input
	Common::Point _mouse;
	bool _clicked = false;
	bool _rightClicked = false;    ///< Or Escape. Ends practice
	bool _remote = false;          ///< Played with a TV's remote
	bool _buttonDown = false;
	bool _shiftHeld = false;
	Common::Array<uint16> _keys;
	int _toolInHand = -1;          ///< What the pointer is
	int _clicks = 0;               ///< How many there have been without a tool
	Common::Point _clickSpot;      ///< Where the last one was in the room

	// Barbie
	int _barbie = 0;               ///< Her number in _actors
	int _walkDir = kNowhere;
	double _straightLeft = 0, _diagonalLeft = 0; ///< Parts of a step not walked yet
	int _straightStep = 0, _diagonalStep = 0;
	Common::Point _lastSpot;
	int _lastDepth = 0;
	uint32 _stillSince = 0;
	bool _fidgeted = false;
	int _sideFrames = 0, _sideDir = 0, _blockedDir = 0;
	bool _goingDown = true;      ///< Whether the ground last changed downwards. It's kept between rooms
	bool _photoWanted = false;
	int _photoX = 0, _photoZ = 0;
	int _stepUp = 30;              ///< The highest stair she can climb here
	int _bodyDown = 0;             ///< How far below her middle her body is here
	int _mazePath = 0;
	byte _mazePaths[kMazePaths][2] = {};

	bool _glassHeld = false;
	int _glassRadius = 75;         ///< F1 and F2 change it
	bool _controlsOff = false;     ///< While people talk
	int _flash = 0;                ///< Frames of camera flash left
	int _wipe = 0;                 ///< The next of the seven wipes between rooms

	/** The launcher game. Left to right: Barbie, a second player, and Harry. */
	struct LauncherGame {
		int launchers = 0, tubes = 0, balls = 0, targets = 0; ///< The first of each in _actors
		int points[3] = {};
		int winner = 0;            ///< From 1
		bool started = false;      ///< Someone has shot
		bool keys[3] = {};         ///< Pressed since the last shot
		Common::Point shots[3];    ///< Where a ball is just now. 0 is nowhere
	};
	LauncherGame _launcher;

	int _globeAt = 0;              ///< How many turns were right
	int _tuneAt = -1;              ///< How many notes were right, or -1 while the piano is locked
	bool _wayOpen = false;         ///< The kitchen's hatch, or the attic's or game room's door
	bool _walkingOut = false;      ///< Too late to talk to her

	// The conversation or scene going on
	uint32 _talkStart = 0;
	bool _conversation = false;    ///< With a person, not a scene
	LipSync _lips[kLipsCount];
	Common::String _sceneSpeech;
	int _sceneLength = 0;

	int _postcardSide = 1;         ///< The way the rack is turned
	Video::VideoDecoder *_movie = nullptr; ///< The one playing
	bool _anyInput = false;        ///< A key or a button, for ending a movie
	Chase *_chase = nullptr;       ///< The one going on
	TestScript *_script = nullptr;
};

} // End of namespace DetectiveBarbie

#endif
