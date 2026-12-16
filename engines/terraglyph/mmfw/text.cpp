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

#include "common/textconsole.h"

#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/input.h"
#include "terraglyph/mmfw/text.h"

namespace Terraglyph {

Common::String MmfwFont::load(const MmfwScripts &sc, int index, const TerraglyphEngine &engine) {
	_glyphs.clear();
	_index = index;
	_loaded = false;
	_failed = 0;
	Common::Array<MmfwScripts::Letter> letters;
	if (index < 0 || !sc.getLetters(index, letters))
		return index < 0 ? Common::String("no font") : Common::String::format("object %d %s is a %s, not a Letter", index,
		                                                                      sc.getObject(index).name.c_str(),
		                                                                      sc.getTypeName(sc.getObject(index).type).c_str());
	// 0x432100 keeps each record's picture under its ID.
	for (const MmfwScripts::Letter &l : letters) {
		Glyph g;
		g.id = l.id;
		g.picture = l.picture;
		g.blend = false;
		const Common::String wrong = decodeScenePicture(engine, l.picture, g.surface, g.blend);
		if (!wrong.empty()) {
			warning("MMFW %s: font %s, letter %u: %s; it is left out", sc.getArchive().getFileName().c_str(), sc.getObject(index).name.c_str(),
			        l.id, wrong.c_str());
			_failed++;
			continue;
		}
		_glyphs.push_back(g);
	}
	_loaded = true;
	return Common::String();
}

const MmfwFont::Glyph *MmfwFont::find(uint32 id) const {
	for (const Glyph &g : _glyphs) {
		if (g.id == id)
			return &g;
	}
	return nullptr;
}

void layoutText(const MmfwFont &font, const Common::Array<uint32> &ids, const Common::Point &at, Common::Array<MmfwTextSprite> &out) {
	int x = at.x;
	for (uint32 id : ids) {
		const MmfwFont::Glyph *g = font.find(id);
		if (!g)
			continue;
		MmfwTextSprite s;
		s.at = Common::Point(x, at.y);
		s.surface = g->surface.get();
		s.blend = g->blend;
		out.push_back(s);
		x += g->surface->w;
	}
}

} // End of namespace Terraglyph
