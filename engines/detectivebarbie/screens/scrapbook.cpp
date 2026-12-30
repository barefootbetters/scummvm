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
#include "common/file.h"
#include "common/savefile.h"
#include "common/system.h"
#include "common/translation.h"
#include "gui/browser.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

/**
 * The scrapbook of pictures for the badge, the hotel's walls and the postcards. It was another program,
 * with a file (gus.wad) for its own art. That one also ran a camera. Here pictures come from files.
 */

enum {
	kColumns = 6,
	kRows = 4,
	kPhotosPerPage = kColumns * kRows,
	kMaxPhotos = kPhotosPerPage * 4,
	kPhotoWidth = 60,
	kPhotoHeight = 44
};

/** What can be clicked on, with the picture for when the pointer is on it and what it says about itself. */
static const struct {
	const char *picture;
	int help;
} kButtons[] = {
	{ "bookimportroll", 6 },
	{ "bookexportroll", 7 },
	{ "bookreturnroll", 9 },
	{ "booktrashroll", 8 },
	{ "bookhelproll", 0 },
	{ "bookleftroll", 10 },
	{ "bookrightroll", 10 }
};

enum Line {
	kLineHelp = 0,
	kLineExport = 7,          ///< Also for when there's no picture to take out
	kLineCantImport = 16,
	kLinePhoto = 21,
	kLineImported = 28
};

bool DetectiveBarbieEngine::choosePhoto(PhotoFrame frame) {
	Graphics::ManagedSurface photo;
	if (!Scrapbook(this).run(photo))
		return false;
	return Photos::save(frame, photo);
}

Scrapbook::Scrapbook(DetectiveBarbieEngine *vm) : FlatScreen(vm, "back2.c16", "postcard.s16") {
	loadFile("gus.wad", _wad);
	loadArt("bookback", _back);
	loadArt("cursor", _arrow);
	loadArt("help", _question);
	for (int i = 0; i < kScrapbookButtons; i++)
		loadArt(kButtons[i].picture, _buttons[i]);
	_wad.clear();
	_pointer = false;
	_files = g_system->getSavefileManager()->listSavefiles(fileName("??"));
	Common::sort(_files.begin(), _files.end());
	loadPage();
}

Common::String Scrapbook::fileName(const char *number) {
	return Common::String::format("%s-album%s.bmp", ConfMan.getActiveDomainName().c_str(), number);
}

// The file has records with their size, a name and a kind. A picture with a palette is after the palette.
void Scrapbook::loadArt(const char *name, Art &art) {
	enum { kHeader = 84, kColors = 120, kPixels = 200, kTruePixels = 156 };
	const byte *colors = nullptr;
	for (uint32 at = 0; at + kPixels < _wad.size();) {
		const byte *record = &_wad[at];
		const uint32 size = READ_LE_UINT32(record);
		if (size < kColors || at + size > _wad.size())
			break;
		at += size;
		const Common::String entry((const char *)record + 4);
		if (entry.equalsIgnoreCase(Common::String(name) + ".plt"))
			colors = record + kColors;
		if (!entry.equalsIgnoreCase(Common::String(name) + ".sp5"))
			continue;

		const int w = READ_LE_UINT32(record + kHeader + 16), h = READ_LE_UINT32(record + kHeader + 20);
		const int x = kScreenWidth / 2 + (int32)READ_LE_UINT32(record + kHeader + 4);
		const int y = kScreenHeight / 2 + (int32)READ_LE_UINT32(record + kHeader + 8);
		art.at = Common::Rect(x - w / 2, y - h / 2, x - w / 2 + w, y - h / 2 + h);
		art.picture.create(w, h, _vm->_screen.format);
		const byte *in = record + kPixels, *const end = record + size;
		if (!colors) {
			in = record + kTruePixels;
			for (int i = 0; i < w * h && in + 4 <= end; i++, in += 4)
				art.picture.setPixel(i % w, i / w, art.picture.format.RGBToColor(in[2], in[1], in[0]));
			return;
		}
		// Every row switches between empty and drawn
		art.drawn.resize(w * h);
		for (int row = 0; row < h; row++) {
			bool drawn = false;
			for (int column = 0; column < w && in < end; drawn = !drawn) {
				for (int n = *in++; n && column < w; n--, column++) {
					if (!drawn)
						continue;
					if (in >= end)
						return;
					const byte *c = colors + 4 * *in++;
					art.picture.setPixel(column, row, art.picture.format.RGBToColor(c[0], c[1], c[2]));
					art.drawn[row * w + column] = true;
				}
			}
		}
		return;
	}
	error("There's no %s in gus.wad", name);
}

void Scrapbook::drawArt(const Art &art, int x, int y) {
	Graphics::Surface &screen = _vm->_screen;
	for (int row = MAX(0, -y); row < art.picture.h && y + row < kScreenHeight; row++) {
		for (int column = MAX(0, -x); column < art.picture.w && x + column < kScreenWidth; column++) {
			if (art.drawn.empty() || art.drawn[row * art.picture.w + column])
				screen.setPixel(x + column, y + row, art.picture.getPixel(column, row));
		}
	}
}

void Scrapbook::loadPage() {
	for (int i = 0; i < kPhotosPerPage; i++) {
		_shown[i].free();
		const uint at = _page * kPhotosPerPage + i;
		if (at >= _files.size())
			continue;
		Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(_files[at]));
		if (!file || !Photos::read(*file, _shown[i])) {
			warning("Can't show %s", _files[at].c_str());
			_shown[i].create(1, 1, _vm->_screen.format);
		}
		Photos::shrink(_shown[i], kPhotoWidth, kPhotoHeight);
	}
}

Common::Rect Scrapbook::spot(int i) const {
	static const int16 kX[kColumns] = { 84, 166, 248, 330, 412, 494 }, kY[kRows] = { 64, 133, 204, 272 };
	return Common::Rect::center(kX[i / kRows], kY[i % kRows], kPhotoWidth, kPhotoHeight);
}

void Scrapbook::draw() {
	enum { kFrame = 3 };
	Graphics::Surface &screen = _vm->_screen;
	drawArt(_back, 0, 0);
	for (int i = 0; i < kPhotosPerPage; i++) {
		if (!_shown[i].w)
			continue;
		Common::Rect area = spot(i);
		if (_page * kPhotosPerPage + i == _selected) {
			area.grow(kFrame);
			screen.fillRect(area, screen.format.RGBToColor(255, 216, 0));
			area.grow(-kFrame);
		}
		Photos::pasteOver(_shown[i], screen, area);
	}
	const Common::Point &mouse = _vm->_mouse;
	for (int i = 0; i < kScrapbookButtons; i++) {
		if (_buttons[i].at.contains(mouse))
			drawArt(_buttons[i], _buttons[i].at.left, _buttons[i].at.top);
	}
	drawArt(_helping ? _question : _arrow, mouse.x, mouse.y);
}

void Scrapbook::say(int line) {
	_sound.playScrapbook(Common::String::format("gus%02d", line).c_str());
}

// Finds a picture on this computer
void Scrapbook::import() {
	Common::FSNode node;
	if (_vm->_script->active()) {
		node = _vm->_script->photo();
	} else {
		GUI::BrowserDialog browser(_("Select a photo to import"), false);
		if (browser.runModal() > 0)
			node = browser.getResult();
		_vm->_clicked = false;
		if (node.getPath().empty())
			return;
	}

	Common::ScopedPtr<Common::SeekableReadStream> file(node.exists() ? node.createReadStream() : nullptr);
	Graphics::ManagedSurface photo;
	if (_files.size() >= kMaxPhotos || !file || !Photos::read(*file, photo)) {
		say(kLineCantImport);
		return;
	}
	Photos::shrink(photo, kScreenWidth, kScreenHeight);
	Common::String name;
	for (int i = 1; name.empty() || Common::find(_files.begin(), _files.end(), name) != _files.end(); i++)
		name = fileName(Common::String::format("%02d", i).c_str());
	Common::ScopedPtr<Common::OutSaveFile> out(g_system->getSavefileManager()->openForSaving(name, false));
	if (!out || !Photos::write(*out, photo)) {
		say(kLineCantImport);
		return;
	}
	out->finalize();
	_files.push_back(name);
	_selected = _files.size() - 1;
	_page = _selected / kPhotosPerPage;
	loadPage();
	say(kLineImported);
}

bool Scrapbook::loadSelected(Graphics::ManagedSurface &photo) const {
	if (_selected < 0)
		return false;
	Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(_files[_selected]));
	return file && Photos::read(*file, photo);
}

void Scrapbook::click(const Common::Point &at) {
	int button = -1, photo = -1;
	for (int i = 0; i < kScrapbookButtons; i++) {
		if (_buttons[i].at.contains(at))
			button = i;
	}
	for (int i = 0; i < kPhotosPerPage; i++) {
		if (_shown[i].w && spot(i).contains(at))
			photo = _page * kPhotosPerPage + i;
	}
	if (button >= 0)
		_sound.playScrapbook("tap", true);

	if (_helping) {
		// The question mark explains one thing
		_helping = false;
		if (button >= 0)
			say(kButtons[button].help);
		else if (photo >= 0)
			say(kLinePhoto);
		return;
	}

	Graphics::ManagedSurface picture;
	switch (button) {
	case kScrapbookImport:
		import();
		break;
	case kScrapbookExport:
		if (loadSelected(picture))
			_vm->print(picture);
		else
			say(kLineExport);
		_vm->_clicked = false;
		break;
	case kScrapbookReturn:
		_done = true;
		break;
	case kScrapbookTrash:
		if (_selected < 0)
			break;
		_sound.playScrapbook("trash", true);
		g_system->getSavefileManager()->removeSavefile(_files[_selected]);
		_files.remove_at(_selected);
		_selected = -1;
		_page = MIN<int>(_page, _files.empty() ? 0 : (_files.size() - 1) / kPhotosPerPage);
		loadPage();
		break;
	case kScrapbookHelp:
		_helping = true;
		say(kLineHelp);
		break;
	case kScrapbookLeft:
	case kScrapbookRight: {
		const int page = _page + (button == kScrapbookRight ? 1 : -1);
		if (page < 0 || page * kPhotosPerPage >= (int)_files.size())
			break;
		_page = page;
		_selected = -1;
		loadPage();
		break;
	}
	default:
		_selected = photo;
		break;
	}
}

// The picture that's selected when she leaves is the one
bool Scrapbook::run(Graphics::ManagedSurface &photo) {
	_vm->_clicked = false;
	show();
	while (!_done && frame()) {
		Common::Point at;
		if (takeClick(at))
			click(at);
	}
	_sound.stopSpeech();
	hide();
	return !closing() && loadSelected(photo);
}

} // End of namespace DetectiveBarbie
