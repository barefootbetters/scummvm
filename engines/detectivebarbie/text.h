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
#ifndef DETECTIVEBARBIE_TEXT_H
#define DETECTIVEBARBIE_TEXT_H

#include "common/str.h"
#include "graphics/surface.h"

namespace Graphics {
class Font;
}

namespace DetectiveBarbie {

enum FontId {
	kFontName,           ///< Arial Bold, for the player's name
	kFontNumber,         ///< Smaller, for the number on the badge
	kFontClue,           ///< Times New Roman
	kFontSaveName,       ///< Courier New Bold, which is as thin as other fonts that aren't bold
	kFontSaveDate,
	kFontCount
};

/** The game writes with Windows' fonts. These have letters of the same width. */
class Text {
public:
	~Text();

	/** Draws text with its top left corner at x, y. */
	void draw(Graphics::Surface &screen, FontId font, const Common::String &text, int x, int y, byte r, byte g, byte b);
	int width(FontId font, const Common::String &text);

private:
	const Graphics::Font *get(FontId id);

	Graphics::Font *_fonts[kFontCount] = {};
};

} // End of namespace DetectiveBarbie

#endif
