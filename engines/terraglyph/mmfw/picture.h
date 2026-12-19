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

#ifndef TERRAGLYPH_MMFW_PICTURE_H
#define TERRAGLYPH_MMFW_PICTURE_H

#include "common/array.h"
#include "common/str.h"

namespace Graphics {
class ManagedSurface;
struct Surface;
}

namespace Terraglyph {

class MmfwArchive;

/**
 * The pictures of a Gen 2 MMFW Pictures archive (.MMP). The archive's type
 * block gives each member's size, flags and palette; a member's bytes are its
 * palette and pixels, often as one LZO1X stream.
 *
 * Pixels are 8-bit or 32-bit, stored flat or as runs by row. Despite the
 * members' .PICT names, this is not the Macintosh PICT format. See
 * docs/formats/mmfw-pictures.md in the TerraGlyph repository.
 */
class MmfwPictures {
public:
	enum Flags {
		kFlag8Bit = 0x01,
		kFlagAlphaMask = 0x0C, // 0 opaque, 0x04 on or off, 0x08 partial
		kFlagRowTable = 0x10
	};

	struct Info {
		uint16 width;
		uint16 height;
		byte flags;
		byte palette;        // 0 none, 1 its own, n >= 2 the archive's palette n - 2
		uint32 unpackedSize; // once decompressed, or 0 if not compressed
	};

	/** @p archive must stay open as long as this is used. */
	explicit MmfwPictures(const MmfwArchive &archive) : _archive(archive) {}

	/**
	 * Read and check the type block. Returns false, after a warning naming
	 * the fault, if the archive doesn't hold pictures or the block is
	 * malformed.
	 */
	bool open();

	const MmfwArchive &getArchive() const { return _archive; }
	uint getCount() const { return _infos.size(); }
	const Info &getInfo(uint index) const { return _infos[index]; }

	/**
	 * Decode a picture into @p dst, as RGBA32 with 255 opaque; a pixel a row
	 * table leaves out is 0. Returns false, after a warning naming the
	 * fault, if the picture is malformed.
	 */
	bool decode(uint index, Graphics::ManagedSurface &dst) const;

	/**
	 * Decode every picture and log its MD5 on the graphics channel at level
	 * 3, as tools/Get-MmfwPicture.ps1 writes it. Returns the number that
	 * failed.
	 */
	uint checkPictures() const;

private:
	// Each returns what is wrong, or an empty string.
	Common::String readPicture(uint index, Common::Array<byte> &data) const;
	Common::String decodeFlat(const Info &info, const byte *pixels, uint32 size, const byte *palette, Graphics::ManagedSurface &dst) const;
	Common::String decodeRowTable(const Info &info, const byte *table, uint32 size, const byte *palette, Graphics::ManagedSurface &dst) const;

	const MmfwArchive &_archive;
	Common::Array<Info> _infos;
	Common::Array<byte> _palettes; // the archive's shared palettes, 1024 bytes each
};

/**
 * MD5 of an RGBA32 surface's pixels, row by row: the bytes
 * tools/Get-MmfwPicture.ps1 hashes.
 */
Common::String hashRgba(const Graphics::Surface &s);

/**
 * Whether a sprite showing decoded picture @p surface takes the mouse at
 * its pixel (@p x, @p y): the game's hit test (0x425040), for every Gen 2
 * scene. The point must be inside the picture, on a pixel whose
 * transparency (0x412E70) is at most the sprite's threshold. The stage sets
 * that threshold to 0xFE (0x43C650 -> 0x4251C0) before any sprite is made,
 * so any pixel not wholly clear hits: alpha 1 and up. 0x412E70 returns 0, opaque,
 * for a picture whose alpha flags are 0, so a picture without
 * @p masked hits anywhere in it. See docs/formats/mmfw-scripts.md in the
 * TerraGlyph repository.
 */
bool mmfwPixelHits(const Graphics::ManagedSurface &surface, bool masked, int x, int y);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_PICTURE_H
