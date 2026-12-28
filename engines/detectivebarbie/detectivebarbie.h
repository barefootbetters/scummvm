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
#include "graphics/surface.h"
#include "gui/debugger.h"
#include "detectivebarbie/actors.h"
#include "detectivebarbie/names.h"
#include "detectivebarbie/room.h"
#include "detectivebarbie/script.h"
#include "detectivebarbie/sound.h"
#include "detectivebarbie/state.h"
#include "detectivebarbie/text.h"

namespace DetectiveBarbie {

/** The game's own numbers for its places. */
enum Place {
	kPlaceBallroom = 1,
	kPlaceLobby = 2,
	kPlaceFrontDesk = 6,
	kPlaceGameRoom = 8,
	kPlaceBalcony = 11,
	kPlaceLanding = 12,
	kPlaceLibrary = 14,
	kPlaceFacade = 16,
	kPlaceClosePicture = 27
};

struct EntranceSpot {
	int x, y, z, frame;
};

class DetectiveBarbieEngine : public Engine {
	friend class Console;
	friend class FlatScreen;
	friend class SignIn;
	friend class Badge;
	friend class Computer;
	friend class TestScript;

public:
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

private:
	// Rooms
	void signIn();
	void openComputer();
	void sayName(const Common::String &name);
	Common::Error sync(Common::Serializer &s);
	void enterRoom(int place, int entrance);
	void leaveTo(int place, int entrance);
	void roomLoop();
	void wipe(bool in);
	void handleEvents();
	void enterLobby(int entrance);
	void enterLanding(int entrance);
	void enterLibrary(int entrance);

	// Actors
	int spawn(Routine routine, const SpriteFile &sprites, int x = 0, int y = 0, int z = 0, int frame = -1, int p0 = 0, int p1 = 0, int p2 = 0, int p3 = 0);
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
	void drawActors();
	void drawActorShadow(const Actor &a);
	void drawGlass();
	int walk(Actor &me, int dx, int dz);
	void sidestep(Actor &me);

	// Barbie
	void actBarbie(Actor &me);
	void actBarbieFidget(Actor &me);
	void actBarbieFaceTalker(Actor &me);
	void actBarbiePhoto(Actor &me);
	void checkExits(Actor &me);
	void actLeaveLobbyByLift(Actor &me);
	void actLeaveLandingByLift(Actor &me);

	// On top of every room
	void actPointer(Actor &me);
	void actGlassButton(Actor &me);
	void actComputerButton(Actor &me);
	void actClue(Actor &me);
	void actClueFound(Actor &me);
	void actClueMarker(Actor &me);

	// Lobby
	void actLobbyLiftDoor(Actor &me);
	void actLobbyLiftCar(Actor &me);
	void actLobbyLiftDial(Actor &me);
	void actLobbyLiftButton(Actor &me);
	void actLoop(Actor &me);
	void actPictureHint(Actor &me);
	void actPictureTile(Actor &me);
	void actPictureClose(Actor &me);
	void actGlassMarker(Actor &me);
	void actBell(Actor &me);

	// Landing
	void actRoomDoor(Actor &me);
	void actLandingLiftDoor(Actor &me);
	void actLandingLiftCar(Actor &me);
	void actLandingLiftDial(Actor &me);
	void actLandingLiftButton(Actor &me);
	void actLandingLiftFront(Actor &me);
	void pastePicture(const char *name, int x1, int y1, int x2, int y2);

	// Library
	void actGlassLoop(Actor &me);
	void actSecretDoor(Actor &me);
	void actProfessor(Actor &me);
	void actProfessorTalk(Actor &me);
	void actBlink(Actor &me);
	void actTalkerMouth(Actor &me);
	void actBarbieMouth(Actor &me);

	bool chance(int oneIn) { return _random.getRandomNumber(oneIn - 1) == 0; }

	const ADGameDescription *_desc;
	Common::RandomSource _random;
	Graphics::Surface _screen;
	Room _room;
	Sound _sound;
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
	bool _computerWanted = false;
	int _computerOpened = 0;       ///< It has five greetings, one after the other
	Graphics::Surface _roomPicture; ///< For saved games' pictures

	// Input
	Common::Point _mouse;
	bool _clicked = false;
	bool _buttonDown = false;
	Common::Array<uint16> _keys;
	int _toolInHand = -1;          ///< What the pointer is
	int _wrongTools = 0;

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
	bool _photoWanted = false;
	int _photoX = 0, _photoZ = 0;

	bool _glassHeld = false;
	bool _controlsOff = false;     ///< While people talk
	int _flash = 0;                ///< Frames of camera flash left
	int _wipe = 0;                 ///< The next of the seven wipes between rooms

	// The conversation going on
	uint32 _talkStart = 0;
	LipSync _barbieLips, _talkerLips;

	TestScript *_script = nullptr;
};

} // End of namespace DetectiveBarbie

#endif
