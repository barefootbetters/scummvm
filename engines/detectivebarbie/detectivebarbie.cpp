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

#include "common/config-manager.h"
#include "common/events.h"
#include "common/file.h"
#include "common/ptr.h"
#include "common/system.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/managed_surface.h"
#include "graphics/pixelformat.h"
#include "graphics/scaler.h"
#include "gui/gui-manager.h"
#include "detectivebarbie/console.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/screens/chase.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

DetectiveBarbieEngine::DetectiveBarbieEngine(OSystem *syst, const ADGameDescription *desc)
	: Engine(syst), _desc(desc), _random("detectivebarbie"), _lines(_sound, _random) {
	const Common::FSNode game(ConfMan.getPath("path"));
	SearchMan.addSubDirectoryMatching(game, "data");
	SearchMan.addSubDirectoryMatching(game, "data/photos");
	SearchMan.addSubDirectoryMatching(game, "audio");
	SearchMan.addSubDirectoryMatching(game, "audio/dialogue");
}

DetectiveBarbieEngine::~DetectiveBarbieEngine() {
	_sound.stopAll();
	_screen.free();
	_roomPicture.free();
	delete _script;
}

Common::Error DetectiveBarbieEngine::run() {
	_remote = (ConfMan.hasKey("gui_dpad_focus") || ConfMan.hasDefault("gui_dpad_focus")) && ConfMan.getBool("gui_dpad_focus");
	const Graphics::PixelFormat format(2, 5, 6, 5, 0, 11, 5, 0, 0);
	initGraphics(kScreenWidth, kScreenHeight, &format);
	// The game draws its own pointer. The system gets a clear one, as a TV shows a busy sign for a hidden one.
	const byte clear = 0;
	CursorMan.replaceCursor(&clear, 1, 1, 0, 0, 0);
	CursorMan.showMouse(true);
	if (_system->getScreenFormat().bytesPerPixel != 2)
		return Common::kUnsupportedColorMode;
	_screen.create(kScreenWidth, kScreenHeight, _system->getScreenFormat());
	setDebugger(new Console(this));
	_script = new TestScript(this);

	_general.load("gen.s16");
	if (ConfMan.hasKey("save_slot") && ConfMan.getInt("save_slot") >= 0) {
		if (loadGameState(ConfMan.getInt("save_slot")).getCode() != Common::kNoError)
			_signInNext = true;
	} else if (ConfMan.hasKey("boot_param") || (_script->active() && !_script->startsAtSignIn())) {
		_signInNext = false;
		_names.load();
		_playerName = _names.name(0);
		_state.reset(_random);
		_state.newGame = false;
		if (ConfMan.hasKey("boot_param"))
			_nextPlace = ConfMan.getInt("boot_param");
	}

	if (_signInNext) {
		showLogos();
		playMovie("intro1");
	}

	while (!shouldQuit()) {
		if (_signInNext) {
			signIn();
			continue;
		}
		if (!_loadedSpot.set) {
			_state.advance(_random, _nextPlace);
			if (_state.step == GameState::kLastStep)
				_nextPlace = kPlaceEnding;
		}
		enterRoom(_nextPlace, _nextEntrance);
	}
	return Common::kNoError;
}

void DetectiveBarbieEngine::signIn() {
	enum { kFirstEntrance = 3 };
	_place = 0;
	_leaving = false;
	_loadedSpot.set = false;
	const SignIn::Result result = SignIn(this).run();
	if (result == SignIn::kAccepted) {
		Badge(this).run();
		// ScummVM's own menu can load a game at any time
		if (_loadedSpot.set || shouldQuit())
			return;
		_state.reset(_random);
		playMovie("intro2");
		if (_leaving)
			return;
		leaveTo(kPlaceLibrary, kFirstEntrance);
		_signInNext = false;
	} else if (result == SignIn::kLoadGame) {
		if (Computer(this, true).run() == Computer::kQuit)
			quitGame();
	}
}

void DetectiveBarbieEngine::sayName(const Common::String &name) {
	Bytes wpk;
	if (_names.recording(name, wpk))
		_sound.playSpeech(wpk);
}

void DetectiveBarbieEngine::openComputer() {
	_computerWanted = false;
	_roomPicture.copyFrom(_screen);
	_sound.pauseMusic(true);
	_lines.pause();
	_sound.stopSpeech();
	wipe(false);
	const Computer::Result result = Computer(this, false).run();
	_sound.pauseMusic(false);
	if (result == Computer::kLoaded) {
		_leaving = true;
	} else if (result == Computer::kNewGame) {
		_signInNext = true;
		_leaving = true;
	} else if (result == Computer::kQuit) {
		quitGame();
	}
	_stillSince = _now;
	_lines.resume(_system->getMillis());
}

// From a frame in the hotel
void DetectiveBarbieEngine::openScrapbook() {
	const PhotoFrame frame = (PhotoFrame)_photoFrameWanted;
	_photoFrameWanted = -1;
	_roomPicture.copyFrom(_screen);
	_sound.pauseMusic(true);
	_lines.pause();
	wipe(false);
	if (choosePhoto(frame))
		pastePhotos();
	_sound.pauseMusic(false);
	_stillSince = _now;
	_lines.resume(_system->getMillis());
}

// ---- Printing ----

bool DetectiveBarbieEngine::loadPage(const Common::Path &name, Graphics::ManagedSurface &page) {
	Common::File file;
	if (file.open(name) && Photos::read(file, page))
		return true;
	warning("Can't print %s", name.toString().c_str());
	return false;
}

void DetectiveBarbieEngine::print(const Graphics::ManagedSurface &page) {
	if (_script->active()) {
		_script->keepPage(page);
		return;
	}
	g_gui.printImage(page);
}

// ---- Saved games ----

bool DetectiveBarbieEngine::hasFeature(EngineFeature f) const {
	return f == kSupportsReturnToLauncher || f == kSupportsLoadingDuringRuntime || f == kSupportsSavingDuringRuntime;
}

bool DetectiveBarbieEngine::canLoadGameStateCurrently(Common::U32String *msg) {
	return true;
}

bool DetectiveBarbieEngine::canSaveGameStateCurrently(Common::U32String *msg) {
	return _place && !_movie && !_flatScreens && !_dark && !_leaving && !_controlsOff;
}

Common::Error DetectiveBarbieEngine::sync(Common::Serializer &s) {
	enum { kVersion = 5 };       // 1 had no places outside, 2 no puzzles for the globe and the gazebo, 3 no chases, 4 no postcards
	if (!s.matchBytes("DBV2", 4) || !s.syncVersion(kVersion))
		return Common::kReadingFailed;
	Common::String name = _playerName;
	int place = _place;
	auto spot = _loadedSpot;
	GameState state = _state;
	if (s.isSaving()) {
		const Actor &barbie = _actors[_barbie];
		spot.x = barbie.x;
		spot.y = barbie.y;
		spot.z = barbie.z;
		spot.facing = barbie.p[8];
	}
	s.syncString(name);
	s.syncAsByte(place);
	s.syncAsSint32LE(spot.x);
	s.syncAsSint32LE(spot.y);
	s.syncAsSint32LE(spot.z);
	s.syncAsByte(spot.facing);
	state.sync(s);
	if (s.err())
		return s.isLoading() ? Common::kReadingFailed : Common::kWritingFailed;
	if (s.isLoading()) {
		if (!_names.count())
			_names.load();
		_playerName = name;
		_state = state;
		_loadedSpot = spot;
		_loadedSpot.set = true;
		_signInNext = false;
		leaveTo(place, 0);
	}
	return Common::kNoError;
}

Common::Error DetectiveBarbieEngine::loadGameStream(Common::SeekableReadStream *stream) {
	Common::Serializer s(stream, nullptr);
	return sync(s);
}

Common::Error DetectiveBarbieEngine::saveGameStream(Common::WriteStream *stream, bool isAutosave) {
	Common::Serializer s(nullptr, stream);
	return sync(s);
}

void DetectiveBarbieEngine::makeThumbnail(Graphics::Surface &thumb) {
	Graphics::ManagedSurface picture;
	picture.copyFrom(_flatScreens && _roomPicture.getPixels() ? _roomPicture : _screen);
	::createThumbnail(&thumb, &picture);
}

void DetectiveBarbieEngine::leaveTo(int place, int entrance) {
	_nextPlace = place;
	_nextEntrance = entrance;
	_leaving = true;
}

void DetectiveBarbieEngine::enterRoom(int place, int entrance) {
	const int from = _place;
	_place = place;
	_entrance = entrance;
	_leaving = false;
	_controlsOff = _conversation = _walkingOut = false;
	_talkStart = 0;
	_sceneSpeech.clear();
	_stepUp = 30;
	_bodyDown = 0;
	_flash = 0;
	_wipeIn = true;
	_wipeOut = false;
	_toolInHand = -1;
	_wayOpen = false;
	_computerWanted = false;
	_photoFrameWanted = -1;
	_actorCount = 0;
	_mail.clear();
	for (auto &actor : _actors)
		actor = Actor();
	_now = _system->getMillis();

	static const struct {
		int place, card;
	} kPostcards[] = {
		{ kPlaceBeachRacers, 0 }, { kPlaceBoats, 1 }, { kPlaceBeach, 2 }, { kPlaceBalloon, 3 }, { kPlaceHangGlider, 6 },
		{ kPlaceGazebo, 8 }, { kPlaceFacade, 10 }, { kPlaceBallroom, 11 }, { kPlaceLighthouse, 12 }
	};
	for (const auto &p : kPostcards) {
		if (p.place == place)
			_state.addPostcard(p.card);
	}

	switch (place) {
	case kPlaceAttic:
		enterAttic(entrance);
		break;
	case kPlaceBallroom:
		enterBallroom(entrance);
		break;
	case kPlaceBeach:
		enterBeach(entrance);
		break;
	case kPlaceBoathouse:
		enterBoathouse(entrance);
		break;
	case kPlaceFacade:
		enterFacade(entrance);
		break;
	case kPlaceFrontDesk:
		enterFrontDesk();
		break;
	case kPlaceGameRoom:
		enterGameRoom(entrance);
		break;
	case kPlaceGazebo:
		enterGazebo();
		break;
	case kPlaceGreenhouse:
		enterGreenhouse();
		break;
	case kPlaceHoneymoonSuite:
		enterHoneymoonSuite();
		break;
	case kPlaceKitchen:
		enterKitchen(entrance);
		break;
	case kPlaceLanding:
		enterLanding(entrance);
		break;
	case kPlaceLibrary:
		enterLibrary(entrance);
		break;
	case kPlaceLighthouse:
		enterLighthouse(entrance);
		break;
	case kPlaceLauncher:
		enterLauncher();
		break;
	case kPlaceLighthouseInside:
		enterLighthouseInside();
		break;
	case kPlaceLobby:
		enterLobby(entrance);
		break;
	case kPlaceMaze:
		enterMaze(entrance);
		break;
	case kPlaceStudy:
		enterStudy();
		break;
	case kPlaceHangGlider:
	case kPlaceBeachRacers:
	case kPlaceBoats:
		enterChase(place);
		break;
	case kPlaceGondola:
		playMovie("gondola");
		if (!_leaving)
			leaveTo(kPlaceLighthouse, 2);
		break;
	case kPlaceSpyglass:
	case kPlaceAtticWindow:
	case kPlaceBalloon:
		lookOut(place);
		break;
	case kPlacePostcards:
		showPostcards();
		if (!_leaving)
			leaveTo(from == kPlaceFrontDesk ? kPlaceFrontDesk : kPlaceLobby, 1);
		break;
	case kPlaceEnding:
		playEnding();
		break;
	default:
		warning("There's no place %d", place);
		leaveTo(kPlaceLobby, 0);
		break;
	}
	_lines.clear();
	_sound.stopAll();
	debug("Left place %d", place);
}

// When nobody runs away here, she practices until she's had enough
void DetectiveBarbieEngine::enterChase(int place) {
	const bool practice = !_state.isChaseOn(place);
	const int level = practice ? (int)GameState::kPracticeChase : _state.chaseLevel;
	Chase::Result result;
	_loadedSpot.set = false;
	_rightClicked = false;
	_state.wonChase = false;
	{
		Common::ScopedPtr<Chase> chase;
		if (place == kPlaceHangGlider)
			chase.reset(new Glider(*this, practice, level));
		else
			chase.reset(new Race(*this, place == kPlaceBoats, practice, level));
		result = chase->run();
	}
	if (_leaving || shouldQuit())
		return;
	const bool won = !practice && result == Chase::kWon;
	if (!practice)
		_state.endChase(_random, place, won);
	// After the first chase someone gives up what they took. After the last one it's all over.
	const bool last = won && _state.step == GameState::kLastStep;
	if (place == kPlaceHangGlider)
		playMovie(practice ? "hang3" : won && !last ? "hangc" : "hangl", practice ? "hang3" : last ? "hangcend" : won ? "hangc" : "hangl");
	else if (place == kPlaceBeachRacers)
		playMovie(won && !last ? "atvc" : "atv3", practice ? "atv3" : last ? "atvcend" : won ? "atvc" : "atvl");
	else
		playMovie(practice ? "boat3" : won ? "boatc" : "boatl", practice ? "boat3" : last ? "boatcend" : won ? "boatc" : "boatl");
	if (_leaving || shouldQuit())
		return;
	if (place == kPlaceBoats)
		leaveTo(kPlaceBoathouse, 1);
	else
		leaveTo(kPlaceBeach, place == kPlaceHangGlider ? 3 : 4);
}

void DetectiveBarbieEngine::handleEvents() {
	enum { kSmallestGlass = 10, kLargestGlass = 125 };
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_MOUSEMOVE:
			if (_script->active())
				break;
			_mouse = event.mouse;
			break;
		case Common::EVENT_LBUTTONDOWN:
			_mouse = event.mouse;
			_clicked = !_controlsOff;
			_buttonDown = _anyInput = true;
			break;
		case Common::EVENT_RBUTTONDOWN:
			_rightClicked = _anyInput = true;
			break;
		case Common::EVENT_LBUTTONUP:
			_buttonDown = false;
			break;
		case Common::EVENT_KEYUP:
			if (event.kbd.keycode == Common::KEYCODE_LSHIFT || event.kbd.keycode == Common::KEYCODE_RSHIFT)
				_shiftHeld = false;
			break;
		case Common::EVENT_KEYDOWN:
			_anyInput = true;
			if (event.kbd.keycode == Common::KEYCODE_LSHIFT || event.kbd.keycode == Common::KEYCODE_RSHIFT)
				_shiftHeld = true;
			else if (event.kbd.keycode == Common::KEYCODE_ESCAPE)
				_rightClicked = true;
			else if (event.kbd.keycode == Common::KEYCODE_F1)
				_glassRadius = MIN<int>(_glassRadius + 1, kLargestGlass);
			else if (event.kbd.keycode == Common::KEYCODE_F2)
				_glassRadius = MAX<int>(_glassRadius - 1, kSmallestGlass);
			else if (event.kbd.ascii == ' ')
				_launcher.keys[1] = true;
			else if (event.kbd.ascii == '\r')
				_launcher.keys[2] = true;
			if (_flatScreens && !event.kbd.hasFlags(Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META))
				_keys.push_back(event.kbd.ascii);
			break;
		default:
			break;
		}
	}
}

void DetectiveBarbieEngine::roomLoop() {
	// One screen is drawn as fast as it goes, and everything in it keeps its own time
	const uint32 kFrameTime = _room.isFlat() ? 10 : 62;
	if (!_controlsOff)
		_lines.resume(_system->getMillis());
	while (!_leaving && !shouldQuit()) {
		_now = _system->getMillis();
		handleEvents();
		if (_leaving)
			break;                 // A saved game was loaded

		const Actor &barbie = _actors[_barbie];
		_room.lookAt(barbie.x, barbie.y, barbie.z);
		updateActors();
		_room.drawBackground(_screen);
		drawActors();
		if (_glassHeld && !_controlsOff)
			drawGlass();

		if (_flash) {
			_flash--;
			for (int y = 0; y < kScreenHeight; y++) {
				uint16 *p = (uint16 *)_screen.getBasePtr(0, y);
				for (int x = 0; x < kScreenWidth; x++) {
					byte r, g, b;
					_screen.format.colorToRGB(p[x], r, g, b);
					p[x] = _screen.format.RGBToColor(MIN(255, r * 2), MIN(255, g * 2), MIN(255, b * 2));
				}
			}
		} else if (_controlsOff) {
			dimEdges();
		}
		_lines.update(_now);
		if (_wipeIn) {
			wipe(true);
			_wipeIn = false;
			continue;
		}
		if (_wipeOut) {
			wipe(false);
			_wipeOut = false;
		}
		if (_script->active())
			_script->run();
		if (!_dark)
			_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kScreenWidth, kScreenHeight);

		if (_computerWanted) {
			openComputer();
			_wipeIn = true;
			continue;
		}
		if (_photoFrameWanted >= 0) {
			openScrapbook();
			_wipeIn = true;
			continue;
		}

		do {
			_system->updateScreen();
			const uint32 spent = _system->getMillis() - _now;
			if (spent >= kFrameTime)
				break;
			_system->delayMillis(MIN<uint32>(10, kFrameTime - spent));
			handleEvents();
		} while (true);
	}
	wipe(false);
}

// The top and bottom are half as bright while she can't be moved
void DetectiveBarbieEngine::dimEdges() {
	enum { kEdge = 40 };
	for (int y = 0; y < kScreenHeight; y++) {
		if (y == kEdge)
			y = kScreenHeight - kEdge;
		uint16 *p = (uint16 *)_screen.getBasePtr(0, y);
		for (int x = 0; x < kScreenWidth; x++) {
			byte r, g, b;
			_screen.format.colorToRGB(p[x], r, g, b);
			p[x] = _screen.format.RGBToColor(r / 2, g / 2, b / 2);
		}
	}
}

// The picture comes and goes in strips over black. Each of the 20 steps is a list
// of lengths that take turns between the two.
void DetectiveBarbieEngine::wipe(bool in) {
	if (_dark != in)
		return;
	_dark = !in;
	enum { kSteps = 20, kStepTime = 33, kWipes = 7 };
	SpriteFile steps;
	steps.load(Common::Path(Common::String::format("wipe%d.cmp", _wipe + 1)));
	Graphics::Surface out;
	out.create(kScreenWidth, kScreenHeight, _screen.format);
	const uint16 *from = (const uint16 *)_screen.getPixels();
	uint16 *to = (uint16 *)out.getPixels();
	for (int step = 0; step < kSteps && !shouldQuit(); step++) {
		const uint32 start = _system->getMillis();
		const byte *p = steps.block(step);
		bool black = (p[8] != 0) == in;
		const int size = READ_LE_UINT32(p + 12);
		p += 16;
		for (int at = 0; at < kScreenWidth * kScreenHeight; black = !black, p += size) {
			const int n = MIN<int>(size == 2 ? READ_LE_UINT16(p) : READ_LE_UINT32(p), kScreenWidth * kScreenHeight - at);
			if (black)
				memset(to + at, 0, n * 2);
			else
				memcpy(to + at, from + at, n * 2);
			at += n;
		}
		_system->copyRectToScreen(out.getPixels(), out.pitch, 0, 0, kScreenWidth, kScreenHeight);
		_system->updateScreen();
		handleEvents();
		const uint32 spent = _system->getMillis() - start;
		if (spent < kStepTime)
			_system->delayMillis(kStepTime - spent);
	}
	out.free();
	_clicked = false;
	if (in)
		_wipe = (_wipe + 1) % kWipes;
}

} // End of namespace DetectiveBarbie
