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
#include "common/system.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

FlatScreen::FlatScreen(DetectiveBarbieEngine *vm, const char *background, const char *sprites)
	: _vm(vm), _pointerSprites(&_sprites), _state(vm->_state), _sound(vm->_sound) {
	setBackground(background);
	_sprites.load(sprites);
	_vm->_keys.clear();
	_vm->_controlsOff = false;
	_vm->_flatScreens++;
}

FlatScreen::~FlatScreen() {
	_vm->_flatScreens--;
}

void FlatScreen::setBackground(const char *name) {
	loadPicture(name, kScreenWidth, kScreenHeight, _pixels);
}

bool FlatScreen::closing() const {
	return _vm->shouldQuit() || _vm->_leaving;
}

void FlatScreen::compose() {
	_vm->_screen.copyRectToSurface(&_pixels[0], kScreenWidth * 2, 0, 0, kScreenWidth, kScreenHeight);
	draw();
	if (_pointer)
		drawPointer();
	drawOver();
}

// At the left and the bottom the whole arrow is off the screen. With a remote, that's easily reached and looks as
// if it's gone, so there it stays in view, as it does in the rooms.
void FlatScreen::drawPointer() {
	enum { kSide = 30, kBottom = 450 };
	const Common::Point &at = _vm->_mouse;
	if (_vm->_remote)
		drawSprite(0, MAX<int>(at.x, kSide), MIN<int>(at.y, kBottom), 256, _pointerSprites);
	else
		drawSprite(0, at.x, at.y, 256, _pointerSprites);
}

void FlatScreen::show() {
	compose();
	_vm->wipe(true);
}

void FlatScreen::hide() {
	_vm->wipe(false);
}

bool FlatScreen::frame() {
	enum { kFrameTime = 30 };
	_vm->_now = g_system->getMillis();
	_vm->handleEvents();
	compose();
	if (_vm->_script->active())
		_vm->_script->run();
	g_system->copyRectToScreen(_vm->_screen.getPixels(), _vm->_screen.pitch, 0, 0, kScreenWidth, kScreenHeight);
	g_system->updateScreen();
	const uint32 spent = g_system->getMillis() - _vm->_now;
	if (spent < kFrameTime)
		g_system->delayMillis(kFrameTime - spent);
	return !closing();
}

bool FlatScreen::wait(uint32 ms, bool clickEnds) {
	const uint32 until = g_system->getMillis() + ms;
	Common::Point at;
	do {
		if (!frame())
			return false;
		if (clickEnds && takeClick(at))
			return false;
	} while (g_system->getMillis() < until);
	return true;
}

bool FlatScreen::waitForSpeech() {
	Common::Point at;
	while (_sound.isTalking()) {
		if (!frame() || takeClick(at)) {
			_sound.stopSpeech();
			return false;
		}
	}
	return !closing();
}

bool FlatScreen::takeClick(Common::Point &at) {
	const bool clicked = _vm->_clicked;
	_vm->_clicked = false;
	at = _vm->_mouse;
	return clicked;
}

void FlatScreen::drawActor(Actor &a) {
	Blit blit;
	const byte *frame = a.frame(blit.mirror);
	if (!frame || !a.palette)
		return;
	blit.x = a.x;
	blit.y = a.y;
	blit.scale = a.scale;
	blit.palette = a.palette;
	_vm->_room.drawSprite(_vm->_screen, frame, blit);
}

void FlatScreen::grab(Graphics::ManagedSurface &picture) {
	const bool pointer = _pointer;
	_pointer = false;
	compose();
	_pointer = pointer;
	picture.copyFrom(_vm->_screen);
}

void FlatScreen::drawSprite(int table, int x, int y, int scale, const SpriteFile *sprites) {
	Actor a;
	a.sprites = sprites ? sprites : &_sprites;
	a.x = x;
	a.y = y;
	a.scale = scale;
	a.show(table);
	drawActor(a);
}

} // End of namespace DetectiveBarbie
