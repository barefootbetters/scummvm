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

#ifndef DETECTIVEBARBIE_FORMATS_H
#define DETECTIVEBARBIE_FORMATS_H

#include "common/array.h"
#include "common/hashmap.h"
#include "common/path.h"
#include "common/rect.h"
#include "common/stream.h"

namespace DetectiveBarbie {

typedef Common::Array<byte> Bytes;

/** Reads a whole file. An error if it's missing. */
void loadFile(const Common::Path &name, Bytes &out);

/** Reads a file and unpacks it if it's DIF1 (.c16, .s16, .cmp). */
void loadUnpacked(const Common::Path &name, Bytes &out);

/** Loads a .c16 picture in the screen's format, one row after another. */
void loadPicture(const Common::Path &name, int width, int height, Bytes &out);
/** The same for one with a palette (.pal). */
void loadPicture(const Common::Path &name, const Common::Path &palette, int width, int height, Bytes &out);

/** Unpacks a .wpk sound to a whole WAV file. The caller owns the stream. */
Common::SeekableReadStream *unpackWpk(const Bytes &data);

/** A .gsc or .gss map, one byte a pixel. */
struct PixelMap {
	int width = 0;
	int height = 0;
	Bytes pixels;

	void load(const Common::Path &name);
	const byte *row(int y) const { return &pixels[y * width]; }
};

/** A room's solid objects (.bbw), and whatever the room adds to them. */
struct SolidCells {
	int nx = 0, ny = 0, nz = 0;
	Bytes data;

	void load(const Common::Path &name);
	/** 0 for empty, 1 for solid, otherwise where a list of boxes starts. */
	uint32 cell(int x, int y, int z) const {
		return READ_LE_UINT32(&data[40 + 4 * (x + nx * (y + ny * z))]);
	}
};

/** How far a mouth is open, from 0 to 100, for each step of a recording. */
struct LipSync {
	int msPerStep = 0;
	Bytes open;

	void load(const Common::Path &name);
	void clear() { open.clear(); }
	bool empty() const { return open.empty(); }
	/** One of five mouths for a time, or -1 when there's nothing to show. A start of 0 is not talking. */
	int mouth(uint32 start, uint32 now) const;
};

/**
 * A sprite file. The game's code names frames by their position in the table, so
 * the table is kept as it is. Its commands are 1 jump, 2 wait, 3 end and 4 mirror.
 */
class SpriteFile {
public:
	~SpriteFile();

	void load(const Common::Path &name);

	uint32 command(int pos) const { return READ_LE_UINT32(&_data[0x10c + 4 * pos]); }
	const byte *block(int pos) const { return &_data[_base + command(pos)]; }
	bool isPalette(int pos) const;
	/** A picture laid out like the frame after it, with how solid each pixel is. */
	bool isMask(int pos) const;
	/** The colors of the palette at a table position, in the screen's format. */
	const uint16 *palette(int pos) const { return _palettes.getValOrDefault(_base + command(pos), nullptr); }
	/** The table position after this one. The same position means the animation has ended. */
	int next(int pos) const;

private:
	Bytes _data;
	uint32 _base = 0;
	Common::HashMap<uint32, uint16 *> _palettes;
};

} // End of namespace DetectiveBarbie

#endif
