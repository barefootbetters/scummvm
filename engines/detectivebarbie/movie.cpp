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

#include "common/file.h"
#include "common/system.h"
#include "video/bink_decoder.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/script.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

/** The pictures of the companies, the movies, and the endings. */

// The original's formula has the strengths of red and blue the other way round. The same comes from giving the
// decoder both colors swapped, and a screen with red and blue swapped.
static Graphics::PixelFormat movieFormat() {
	Graphics::PixelFormat format = g_system->getScreenFormat();
	SWAP(format.rLoss, format.bLoss);
	SWAP(format.rShift, format.bShift);
	return format;
}

void DetectiveBarbieEngine::playMovie(const char *name) {
	playMovie(name, name);
}

// Its sound is a file of its own, and starts with the first picture. Any key or button ends it.
void DetectiveBarbieEngine::playMovie(const char *name, const char *sound) {
	debug("Movie %s with %s", name, sound);
	if (shouldQuit() || _leaving || _script->skipsMovies())
		return;
	Video::BinkDecoder movie(true);
	if (!movie.loadFile(Common::Path(Common::String::format("%s.bik", name)))) {
		warning("Can't play the movie %s", name);
		return;
	}
	movie.setOutputPixelFormat(movieFormat());
	_movie = &movie;
	_anyInput = _clicked = false;
	_dark = false;
	bool first = true;
	movie.start();
	while (!movie.endOfVideo() && !_anyInput && !_clicked && !_leaving && !shouldQuit()) {
		if (movie.needsUpdate()) {
			if (const Graphics::Surface *frame = movie.decodeNextFrame())
				_screen.copyRectToSurface(frame->getPixels(), frame->pitch, 0, 0, MIN<int>(frame->w, kScreenWidth), MIN<int>(frame->h, kScreenHeight));
			if (first)
				_sound.playSpeech(Common::String::format("%s.wpk", sound).c_str());
			first = false;
			_system->copyRectToScreen(_screen.getPixels(), _screen.pitch, 0, 0, kScreenWidth, kScreenHeight);
		}
		_now = _system->getMillis();
		handleEvents();
		if (_script->active())
			_script->run();
		_system->updateScreen();
		_system->delayMillis(MIN<uint32>(10, movie.getTimeToNextFrame()));
	}
	_movie = nullptr;
	debug("Movie %s ended at picture %d", name, movie.getCurFrame() + 1);
	_sound.stopSpeech();
	wipe(false);
	_keys.clear();
	_clicked = false;
}

void DetectiveBarbieEngine::pauseEngineIntern(bool pause) {
	if (_movie)
		_movie->pauseVideo(pause);
	Engine::pauseEngineIntern(pause);
}

// Who made it, each for three seconds or until there's a key or a click
void DetectiveBarbieEngine::showLogos() {
	enum { kTime = 3000 };
	static const char *const kLogos[] = { "detect", "mmedia", "gorilla", "sfg" };
	if (_script->skipsMovies())
		return;
	for (const char *logo : kLogos) {
		Bytes pixels;
		const Common::String name = Common::String::format("%s.c16", logo);
		if (logo == kLogos[0])
			loadPicture(Common::Path(name), kScreenWidth, kScreenHeight, pixels);
		else
			loadPicture(Common::Path(name), Common::Path(Common::String::format("%s.pal", logo)), kScreenWidth, kScreenHeight, pixels);
		_screen.copyRectToSurface(&pixels[0], kScreenWidth * 2, 0, 0, kScreenWidth, kScreenHeight);
		wipe(true);
		_anyInput = _clicked = false;
		const uint32 end = _system->getMillis() + kTime;
		while (_system->getMillis() < end && !_anyInput && !_clicked && !shouldQuit()) {
			_now = _system->getMillis();
			handleEvents();
			if (_script->active())
				_script->run();
			_system->updateScreen();
			_system->delayMillis(10);
		}
		wipe(false);
		if (shouldQuit())
			return;
	}
}

// The three places where she looks out from high up. She may see where to go next.
void DetectiveBarbieEngine::lookOut(int place) {
	static const struct {
		int place;
		const char *hint, *view, *nothing;
		int to, entrance;
	} kLookouts[] = {
		{ kPlaceSpyglass, "spy1", "spy2", "husggn", kPlaceLighthouseInside, 0 },
		{ kPlaceAtticWindow, "attic1", "attic2", "huwign", kPlaceAttic, 0 },
		{ kPlaceBalloon, "balloo1", "balloo2", "hubagn", kPlaceBoathouse, 2 }
	};
	for (const auto &l : kLookouts) {
		if (l.place != place)
			continue;
		const Common::String hint = _state.lookOut(_random, place);
		if (hint.empty())
			playMovie(l.view, l.nothing);
		else
			playMovie(l.hint, hint.c_str());
		if (!_leaving)
			leaveTo(l.to, l.entrance);
	}
}

void DetectiveBarbieEngine::playEnding() {
	static const char *const kEndings[3] = { "endl", "endz", "endp" };
	playMovie(kEndings[CLIP(_state.culprit, 0, 2)]);
	playMovie("endb");
	if (_leaving || shouldQuit())
		return;
	const bool again = Final(this).run();
	if (_leaving || shouldQuit())
		return;
	if (again)
		_signInNext = true;
	else
		quitGame();
}

Final::Final(DetectiveBarbieEngine *vm) : FlatScreen(vm, "final.c16", "final.s16") {
}

void Final::draw() {
	enum { kQuestion = 3 };
	Actor a;
	a.sprites = &_sprites;
	a.x = 320;
	a.y = 240;
	a.show(kQuestion);
	for (int i = 0; i < _answer; i++)
		a.step();
	drawActor(a);
}

bool Final::run() {
	static const Common::Rect kAnswers(197, 238, 446, 311);
	enum { kLastYes = 321 };
	_vm->_mouse = Common::Point(320, 240);
	g_system->warpMouse(320, 240);
	_sound.playMusic("bd2mus04.wav");
	show();
	_sound.playSpeech("fquit.wpk");
	while (frame()) {
		Common::Point at;
		if (!takeClick(at) || !kAnswers.contains(at))
			continue;
		_answer = at.x > kLastYes ? 2 : 1;
		wait(1000);
		break;
	}
	hide();
	_sound.stopAll();
	return _answer == 1;
}

} // End of namespace DetectiveBarbie
