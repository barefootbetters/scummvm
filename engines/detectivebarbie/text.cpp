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
#include "common/ustr.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/fonts/ttf.h"
#include "detectivebarbie/room.h"
#include "detectivebarbie/text.h"

namespace DetectiveBarbie {

Text::~Text() {
	for (auto *font : _fonts)
		delete font;
}

const Graphics::Font *Text::get(FontId id) {
#ifdef USE_FREETYPE2
	static const struct {
		const char *file;
		int height;
	} kFonts[kFontCount] = {
		{ "LiberationSans-Bold.ttf", 18 },
		{ "LiberationSans-Bold.ttf", 15 },
		{ "LiberationSerif-Regular.ttf", 20 },
		{ "LiberationMono-Regular.ttf", 18 },
		{ "LiberationMono-Regular.ttf", 14 }
	};
	if (!_fonts[id])
		_fonts[id] = Graphics::loadTTFFontFromArchive(kFonts[id].file, kFonts[id].height, Graphics::kTTFSizeModeCell, 0, 0,
		                                              Graphics::kTTFRenderModeNormalWithGridFitting);
#endif
	return _fonts[id] ? _fonts[id] : FontMan.getFontByUsage(Graphics::FontManager::kBigGUIFont);
}

void Text::draw(Graphics::Surface &screen, FontId font, const Common::String &text, int x, int y, byte r, byte g, byte b) {
	get(font)->drawString(&screen, Common::U32String(text, Common::kWindows1252), x, y, kScreenWidth - x,
	                      screen.format.RGBToColor(r, g, b));
}

int Text::width(FontId font, const Common::String &text) {
	return get(font)->getStringWidth(Common::U32String(text, Common::kWindows1252));
}

} // End of namespace DetectiveBarbie
