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
#include "common/system.h"
#include "engines/util.h"
#include "graphics/pixelformat.h"
#include "detectivebarbie/console.h"
#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

DetectiveBarbieEngine::DetectiveBarbieEngine(OSystem *syst, const ADGameDescription *desc)
	: Engine(syst), _desc(desc), _random("detectivebarbie") {
	const Common::FSNode game(ConfMan.getPath("path"));
	SearchMan.addSubDirectoryMatching(game, "data");
	SearchMan.addSubDirectoryMatching(game, "audio");
	SearchMan.addSubDirectoryMatching(game, "audio/dialogue");
}

DetectiveBarbieEngine::~DetectiveBarbieEngine() {
	_sound.stopAll();
	_screen.free();
	delete _script;
}

Common::Error DetectiveBarbieEngine::run() {
	const Graphics::PixelFormat format(2, 5, 6, 5, 0, 11, 5, 0, 0);
	initGraphics(kScreenWidth, kScreenHeight, &format);
	if (_system->getScreenFormat().bytesPerPixel != 2)
		return Common::kUnsupportedColorMode;
	_screen.create(kScreenWidth, kScreenHeight, _system->getScreenFormat());
	setDebugger(new Console(this));
	_script = new TestScript(this);

	_general.load("gen.s16");
	newGame();
	if (ConfMan.hasKey("boot_param"))
		_nextPlace = ConfMan.getInt("boot_param");
	while (!shouldQuit())
		enterRoom(_nextPlace, _nextEntrance);
	return Common::kNoError;
}

// The story isn't in the engine yet, so this only hides a clue where the original can
// hide one, and sets up the lobby's puzzle
void DetectiveBarbieEngine::newGame() {
	enum { kLobbySpot = 19, kFirstSuspectClue = 4, kSuspectClues = 5 };
	for (int i = 0; i < GameState::kClueSpots; i++) {
		_state.clueAt[i] = -1;
		_state.clueFound[i] = false;
	}
	_state.clueAt[kLobbySpot] = kFirstSuspectClue + _random.getRandomNumber(kSuspectClues - 1);

	static const byte kLit[] = { 7, 11, 13, 17 };
	memset(_state.pictureTiles, 0, sizeof(_state.pictureTiles));
	for (byte lit : kLit)
		_state.pictureTiles[lit] = 1;
	_state.pictureNumber = 1;
	int gap = 24;
	_state.pictureTiles[gap] = 2;
	for (int moves = 0; moves < 100; moves++) {
		static const int8 kNext[] = { -5, 5, -1, 1 };
		const int way = _random.getRandomNumber(3);
		const int to = gap + kNext[way];
		if (to < 0 || to > 24 || (way > 1 && to / 5 != gap / 5))
			continue;
		SWAP(_state.pictureTiles[gap], _state.pictureTiles[to]);
		gap = to;
	}
	while (gap != 24) {
		const int to = gap % 5 < 4 ? gap + 1 : gap + 5;
		SWAP(_state.pictureTiles[gap], _state.pictureTiles[to]);
		gap = to;
	}
	_state.liftUpstairs = false;
	_state.professorTalks = 0;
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
	_controlsOff = false;
	_talkStart = 0;
	_flash = 0;
	_actorCount = 0;
	_mail.clear();
	for (auto &actor : _actors)
		actor = Actor();
	_now = _system->getMillis();

	switch (place) {
	case kPlaceLobby:
		enterLobby(entrance);
		break;
	case kPlaceLanding:
		enterLanding(entrance);
		break;
	case kPlaceLibrary:
		enterLibrary(entrance);
		break;
	default: {
		// Not in the engine yet. Come back in by the door she left through.
		static const struct {
			int from, to, entrance;
		} kBack[] = {
			{ kPlaceLobby, kPlaceBallroom, 0 },
			{ kPlaceLobby, kPlaceFrontDesk, 1 },
			{ kPlaceLobby, kPlaceFacade, 4 },
			{ kPlaceLobby, kPlaceClosePicture, 1 },
			{ kPlaceLanding, kPlaceBallroom, 2 },
			{ kPlaceLanding, kPlaceGameRoom, 1 },
			{ kPlaceLibrary, kPlaceBalcony, 2 }
		};
		debug("Place %d isn't in the engine yet", place);
		_nextPlace = kPlaceLobby;
		_nextEntrance = 0;
		for (const auto &back : kBack) {
			if (back.from == from && back.to == place) {
				_nextPlace = from;
				_nextEntrance = back.entrance;
			}
		}
		_place = _nextPlace;
		return;
	}
	}
	debug("Left place %d", place);
}

void DetectiveBarbieEngine::handleEvents() {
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
			break;
		default:
			break;
		}
	}
}

void DetectiveBarbieEngine::roomLoop() {
	enum { kFrameTime = 62 };
	bool arriving = true;
	while (!_leaving && !shouldQuit()) {
		_now = _system->getMillis();
		handleEvents();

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
		}
		if (arriving) {
			wipe(true);
			arriving = false;
			continue;
		}
		if (_script->active())
			_script->run();
		_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kScreenWidth, kScreenHeight);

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

// The picture comes and goes in strips over black. Each of the 20 steps is a list
// of lengths that take turns between the two.
void DetectiveBarbieEngine::wipe(bool in) {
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
