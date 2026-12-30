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
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

/** The front desk's postcards. She earns them in the places and events they show. */

enum { kArrow = 102, kPrintButton = 105, kPhotoCard = 13 };
static const Common::Rect kGoBack(533, 19, 636, 81);

void DetectiveBarbieEngine::showPostcards() {
	_sound.playMusic("bd2mus01.wav");
	int card;
	while ((card = PostcardRack(this).run()) >= 0)
		PostcardPrinter(this, card).run();
	_sound.stopAll();
}

PostcardRack::PostcardRack(DetectiveBarbieEngine *vm) : FlatScreen(vm, "back1.c16", "postcard.s16") {
	_pointerSprites = &vm->_general;
	for (int i = 0; i < 3; i++)
		Photos::load((PhotoFrame)(kPhotoPostcard + i), _photos[i]);
}

// Four sides with four cards each. The last three cards are the player's pictures.
void PostcardRack::draw() {
	static const byte kCards[4][4] = {
		{ 15, 24, 21, 18 }, { 27, 36, 33, 30 }, { 39, 48, 45, 42 }, { 51, 60, 57, 54 }
	};
	static const byte kOrder[4] = { 0, 3, 2, 1 };
	static const Common::Point kPhotos[3] = { Common::Point(290, 150), Common::Point(293, 227), Common::Point(297, 299) };
	enum { kPhotoSize = 80 };
	const int side = _vm->_postcardSide;
	auto photo = [&](int i) {
		if (side == 3 && _photos[i].w)
			Photos::pasteOver(_photos[i], _vm->_screen, Common::Rect::center(kPhotos[i].x, kPhotos[i].y, kPhotoSize, kPhotoSize));
	};
	for (int i : kOrder) {
		if (_state.hasPostcard(side * 4 + i))
			drawSprite(kCards[side][i], 293, 185);
		if (i == 3)
			photo(0);
		else if (i == 2)
			photo(1);
		else if (i == 1)
			photo(2);
	}
	if (_pressed == 0)
		drawSprite(0, 142, 404);
	else if (_pressed == 3)
		drawSprite(3, 460, 404);
	else if (_pressed == kArrow)
		drawSprite(kArrow, 573, 42);
}

int PostcardRack::run() {
	enum { kLeft = 0, kRight = 3 };
	static const Common::Rect kTurnLeft(102, 377, 190, 459), kTurnRight(418, 369, 510, 460);
	static const Common::Rect kCards[4] = {
		Common::Rect(221, 39, 360, 115), Common::Rect(231, 117, 364, 191), Common::Rect(231, 196, 365, 265), Common::Rect(236, 268, 372, 353)
	};
	int &side = _vm->_postcardSide;
	int card = -1;
	_vm->_mouse = Common::Point(320, 240);
	g_system->warpMouse(320, 240);
	show();
	while (card < 0 && frame()) {
		Common::Point at;
		if (!takeClick(at))
			continue;
		_pressed = kTurnLeft.contains(at) ? (int)kLeft : kTurnRight.contains(at) ? (int)kRight : kGoBack.contains(at) ? (int)kArrow : -1;
		if (_pressed >= 0) {
			wait(500);
			if (_pressed == kArrow)
				break;
			side = (side + (_pressed == kRight ? 1 : 3)) % 4;
			_pressed = -1;
			_vm->_clicked = false;
			continue;
		}
		for (int i = 0; i < 4; i++) {
			if (kCards[i].contains(at) && _state.hasPostcard(side * 4 + i))
				card = side * 4 + i;
		}
	}
	hide();
	return closing() ? -1 : card;
}

PostcardPrinter::PostcardPrinter(DetectiveBarbieEngine *vm, int card) : FlatScreen(vm, "back2.c16", "postcard.s16"), _card(card) {
	_pointerSprites = &vm->_general;
	loadPhoto();
}

void PostcardPrinter::loadPhoto() {
	_photo.free();
	if (_card >= kPhotoCard)
		Photos::load(photoFrame(), _photo);
}

PhotoFrame PostcardPrinter::photoFrame() const {
	return (PhotoFrame)(kPhotoPostcard + _card - kPhotoCard);
}

void PostcardPrinter::draw() {
	static const byte kCards[16] = { 63, 72, 69, 66, 75, 84, 81, 78, 87, 96, 93, 90, 99, 12, 12, 12 };
	static const Common::Rect kPaper(162, 232, 490, 461), kPicture(162, 232, 491, 461);
	enum { kWhite = 0xffffff };
	if (_card >= kPhotoCard) {
		_vm->_screen.fillRect(kPaper, _vm->_screen.format.RGBToColor(255, 255, 255));
		if (_photo.w)
			Photos::paste(_photo, _vm->_screen, kPicture, kWhite);
		drawSprite(kCards[_card], 74, 264);
	} else {
		drawSprite(kCards[_card], 326, 346);
	}
	if (_pressed == 6)
		drawSprite(6, 69, 412);
	else if (_pressed == 9)
		drawSprite(9, 578, 412);
	else if (_pressed == kArrow)
		drawSprite(kArrow, 573, 42);
	else if (_pressed == kPrintButton)
		drawSprite(kPrintButton, 574, 123);
}

void PostcardPrinter::turn(int by) {
	do
		_card = (_card + by + GameState::kPostcards) % GameState::kPostcards;
	while (!_state.hasPostcard(_card));
	loadPhoto();
}

// The page has the card twice as high as it's wide, for folding
void PostcardPrinter::print() {
	enum { kEmptyPage = 14 };
	static const Common::Rect kPicture(50, 61, 429, 322);
	Graphics::ManagedSurface page;
	const bool own = _card >= kPhotoCard;
	if (!_vm->loadPage(Common::Path(Common::String::format("print%03d.bmp", own ? (int)kEmptyPage : _card + 1)), page))
		return;
	if (_photo.w) {
		// The card's picture is upright in the lower half of the page
		Common::Rect area(kPicture.left, page.h - kPicture.bottom, kPicture.right, page.h - kPicture.top);
		Photos::paste(_photo, *page.surfacePtr(), area, 0xffffff);
	}
	_vm->print(page);
}

void PostcardPrinter::run() {
	enum { kPrevious = 6, kNext = 9 };
	static const Common::Rect kTurnLeft(33, 389, 123, 464), kTurnRight(531, 374, 630, 465);
	static const Common::Rect kPrint(533, 101, 636, 168), kOwnPicture(13, 251, 140, 300);
	_vm->_mouse = Common::Point(320, 240);
	g_system->warpMouse(320, 240);
	show();
	while (frame()) {
		Common::Point at;
		if (!takeClick(at))
			continue;
		if (_card >= kPhotoCard && kOwnPicture.contains(at)) {
			hide();
			if (_vm->choosePhoto(photoFrame()))
				loadPhoto();
			if (closing())
				return;
			show();
			continue;
		}
		_pressed = kTurnLeft.contains(at) ? (int)kPrevious : kTurnRight.contains(at) ? (int)kNext :
			kGoBack.contains(at) ? (int)kArrow : kPrint.contains(at) ? (int)kPrintButton : -1;
		if (_pressed < 0)
			continue;
		wait(500);
		_vm->_clicked = false;
		if (_pressed == kArrow)
			break;
		if (_pressed == kPrintButton)
			print();
		else
			turn(_pressed == kNext ? 1 : -1);
		_pressed = -1;
	}
	hide();
}

} // End of namespace DetectiveBarbie
