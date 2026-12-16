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

#ifndef TERRAGLYPH_MMFW_TEXT_H
#define TERRAGLYPH_MMFW_TEXT_H

#include "common/array.h"
#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

#include "terraglyph/mmfw/script.h"

namespace Terraglyph {

class TerraglyphEngine;

/**
 * A font of the Gen 2 games: a Letter object, one picture for each letter's
 * ID (WP-155). No font comes from the system. See
 * docs/formats/mmfw-scripts.md in the TerraGlyph repository.
 */
class MmfwFont {
public:
	struct Glyph {
		uint32 id;
		MmfwScripts::Resource picture;
		Common::SharedPtr<Graphics::ManagedSurface> surface;
		bool blend;
	};

	/**
	 * Read Letter object @p index and decode each letter's picture. A letter
	 * whose picture doesn't decode is warned of, naming the font and the
	 * letter, and left out: the text then skips it, as the game skips a
	 * letter its font lacks. Returns what is wrong with the object itself (not
	 * a Letter), or an empty string.
	 */
	Common::String load(const MmfwScripts &scripts, int index, const TerraglyphEngine &engine);
	bool isLoaded() const { return _loaded; }
	int getIndex() const { return _index; }
	/** The letters that decoded */
	const Common::Array<Glyph> &getGlyphs() const { return _glyphs; }
	/** The letters left out */
	uint getFailed() const { return _failed; }
	/** A letter by its ID, or nullptr */
	const Glyph *find(uint32 id) const;

private:
	int _index = -1;
	bool _loaded = false;
	uint _failed = 0;
	Common::Array<Glyph> _glyphs;
};

/** A letter of a line, placed */
struct MmfwTextSprite {
	Common::Point at;
	const Graphics::ManagedSurface *surface;
	bool blend;
};

/**
 * Place a line of letters as TextDisplay's draw does (0x432440): left to
 * right from @p at, each a sprite at the line's y, x then growing by the
 * letter picture's width (0x412D30). There is no spacing; a letter the font
 * lacks is skipped and doesn't move x.
 */
void layoutText(const MmfwFont &font, const Common::Array<uint32> &ids, const Common::Point &at, Common::Array<MmfwTextSprite> &out);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_TEXT_H
