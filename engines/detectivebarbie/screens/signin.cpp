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
#include "common/keyboard.h"
#include "common/system.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

static const Common::Rect kList(195, 194, 344, 390);
static const Common::Rect kName(248, 161, 398, 183);
static const Common::Rect kUp(346, 194, 366, 221);
static const Common::Rect kDown(346, 363, 366, 390);
static const Common::Rect kAccept(225, 421, 271, 471);
static const Common::Rect kSayName(277, 415, 356, 461);
static const Common::Rect kDisk(370, 400, 451, 451);
enum { kRowHeight = 18 };

SignIn::SignIn(DetectiveBarbieEngine *vm) : FlatScreen(vm, "signin.c16", "signin.s16") {
	if (!vm->_names.count())
		vm->_names.load();
	_typed = vm->_names.name(0);
}

int SignIn::top() const {
	return MAX(0, _vm->_names.find(_typed)) + _scroll;
}

Common::String SignIn::picked() const {
	return _vm->_names.name(top() + _row);
}

void SignIn::type(uint16 key) {
	if (key == Common::KEYCODE_BACKSPACE || key == '.') {
		if (_typed.empty())
			return;
		_typed.deleteLastChar();
	} else if (key == '\r') {
		showKeyboard(false);
		return;
	} else {
		// Without this, the name it starts with has to be erased first
		if (_untouched && Common::isAlpha(key))
			_typed.clear();
		// Only what a name in the list can go on with
		const Common::String longer = _typed + (char)tolower(key);
		if (key < 32 || key > 255 || _typed.size() >= Names::kLongest || _vm->_names.find(longer) < 0)
			return;
		_typed = longer;
	}
	_untouched = false;
	_row = _scroll = 0;
}

// On a TV or a phone. It covers the buttons, so Enter puts it away and a click on the name brings it back.
void SignIn::showKeyboard(bool show) {
	g_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, show);
}

void SignIn::move(int by) {
	const int to = top() + _row + by;
	if (to < 0 || to >= _vm->_names.count())
		return;
	if (_row + by >= 0 && _row + by < kRows)
		_row += by;
	else
		_scroll += by;
}

void SignIn::draw() {
	enum { kBar = 3, kBarX = 272, kBarY = 208, kNameX = 252, kNameY = 164, kListX = 200, kListY = 199 };
	Graphics::Surface &screen = _vm->_screen;
	drawSprite(kBar, kBarX, kBarY + _row * kRowHeight);
	const int first = top();
	for (int i = 0; i < kRows && first + i < _vm->_names.count(); i++)
		_vm->_text.draw(screen, kFontName, Names::display(_vm->_names.name(first + i)), kListX, kListY + i * kRowHeight, 0, 0, 0);
	const Common::String name = Names::display(_typed);
	_vm->_text.draw(screen, kFontName, _done ? name : name + "_", kNameX, kNameY, 0, 0, 0);
}

SignIn::Result SignIn::run() {
	enum { kPromptDelay = 1000, kHoldDelay = 250 };
	Result result = kClosed;
	show();
	_sound.playMusic("bd2mus04.wav");
	showKeyboard(true);
	if (g_system->hasFeature(OSystem::kFeatureVirtualKeyboard))
		_vm->placeMouse(320, 240);
	const uint32 prompt = g_system->getMillis() + kPromptDelay;
	bool prompted = false;
	uint32 repeat = 0;

	while (result == kClosed && frame()) {
		if (!prompted && _vm->_now > prompt) {
			prompted = true;
			_sound.playSpeech("d2x411.wpk");
		}
		for (uint16 key : _vm->_keys)
			type(key);
		_vm->_keys.clear();

		if (_vm->_buttonDown && repeat && _vm->_now > repeat)
			move(kUp.contains(_vm->_mouse) ? -1 : kDown.contains(_vm->_mouse) ? 1 : 0);
		Common::Point at;
		if (!takeClick(at))
			continue;
		repeat = 0;
		if (kUp.contains(at) || kDown.contains(at)) {
			move(kUp.contains(at) ? -1 : 1);
			repeat = _vm->_now + kHoldDelay;
		} else if (kList.contains(at)) {
			const int row = MAX(0, at.y - kList.top - 5) / kRowHeight;
			if (row < kRows && top() + row < _vm->_names.count()) {
				_typed = _vm->_names.name(top() + row);
				_untouched = false;
				_row = _scroll = 0;
			}
		} else if (kName.contains(at)) {
			showKeyboard(true);
		} else if (kSayName.contains(at)) {
			if (!_typed.empty())
				_vm->sayName(picked());
		} else if (kDisk.contains(at)) {
			result = kLoadGame;
		} else if (kAccept.contains(at)) {
			_vm->_playerName = _typed = picked();
			_row = _scroll = 0;
			_done = true;
			_vm->sayName(_typed);
			if (wait(1000))
				result = kAccepted;
		}
	}
	showKeyboard(false);
	hide();
	_sound.stopAll();
	return result;
}

Badge::Badge(DetectiveBarbieEngine *vm) : FlatScreen(vm, "badge.c16", "badge.s16") {
	enum { kLowest = 1000000 };
	_number = Common::String::format("%d", kLowest + vm->_random.getRandomNumber(kLowest * 9 - 1));
}

void Badge::draw() {
	enum { kLeftHalf = 9, kRightHalf = 12 };
	if (_photo.w)
		Photos::paste(_photo, _vm->_screen, Common::Rect(298, 104, 456, 222), 0x7473a7);
	drawSprite(kLeftHalf, 160, 240);
	drawSprite(kRightHalf, 480, 240);
	_vm->_text.draw(_vm->_screen, kFontName, Names::display(_vm->_playerName), 197, 230, 127, 1, 125);
	_vm->_text.draw(_vm->_screen, kFontNumber, _number, 402, 87, 70, 70, 70);
	if (_pressed == 3)
		drawSprite(3, 558, 430);
	else if (_pressed == 6)
		drawSprite(6, 76, 424);
}

// The page is the badge on its side
void Badge::print() {
	Graphics::ManagedSurface badge, page;
	const int pressed = _pressed;
	_pressed = -1;
	grab(badge);
	_pressed = pressed;
	page.create(badge.h, badge.w, badge.format);
	for (int y = 0; y < badge.h; y++) {
		for (int x = 0; x < badge.w; x++)
			page.setPixel(y, badge.w - 1 - x, badge.getPixel(x, y));
	}
	_vm->print(page);
}

void Badge::run() {
	enum { kArrow = 3, kPrinter = 6 };
	static const Common::Rect kGoOn(497, 394, 619, 464), kPrint(12, 394, 135, 464), kPhoto(214, 394, 423, 464);
	_vm->placeMouse(320, 240);
	show();
	_sound.playEffect("printer.wpk");
	while (frame()) {
		Common::Point at;
		if (!takeClick(at))
			continue;
		if (kPhoto.contains(at)) {
			hide();
			if (_vm->choosePhoto(kPhotoBadge))
				Photos::load(kPhotoBadge, _photo);
			if (closing())
				return;
			show();
			continue;
		}
		_pressed = kGoOn.contains(at) ? kArrow : kPrint.contains(at) ? kPrinter : -1;
		if (_pressed < 0)
			continue;
		wait(250);
		if (_pressed == kPrinter)
			print();
		break;
	}
	hide();
	_sound.stopAll();
}

} // End of namespace DetectiveBarbie
