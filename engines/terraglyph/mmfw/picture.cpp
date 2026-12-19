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

#include "common/debug.h"
#include "common/endian.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/textconsole.h"
#include "graphics/managed_surface.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/lzo1x.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/picture.h"

namespace Terraglyph {

// The type block, as Jinx's Scooby.exe reads it (0x413E70), big-endian, for
// N members:
//   u16       version, 12
//   u8  x N   flags nothing in the game uses
//   u8  x N   flags (MmfwPictures::Flags)
//   u16 x 2N  height, then width
//   u32 x N   size once decompressed, 0 if not compressed
//   u8  x N   palette
//   u16       number of shared palettes, then 1024 bytes each
static const uint16 kBlockVersion = 12;
static const uint32 kPaletteSize = 1024;

bool MmfwPictures::open() {
	_infos.clear();
	_palettes.clear();
	const char *fn = _archive.getFileName().c_str();
	if (_archive.getTag() != "Pictures") {
		warning("MMFW %s: a %s archive, not a Pictures one", fn, _archive.getTag().c_str());
		return false;
	}

	const uint32 count = _archive.getMemberCount();
	const uint32 fixedSize = 2 + 11 * count + 2;
	Common::Array<byte> block;
	if (!_archive.readTypeBlock(block)) {
		warning("MMFW %s: cannot read the type block", fn);
		return false;
	}
	if (block.size() < fixedSize) {
		warning("MMFW %s: the type block is %u bytes, too few for %u pictures", fn, block.size(), count);
		return false;
	}
	const uint16 version = READ_BE_UINT16(&block[0]);
	if (version != kBlockVersion) {
		warning("MMFW %s: the type block's version is %u, not %u", fn, version, kBlockVersion);
		return false;
	}
	const uint32 palettes = READ_BE_UINT16(&block[fixedSize - 2]);
	if (block.size() != fixedSize + kPaletteSize * palettes) {
		warning("MMFW %s: the type block is %u bytes, not the %u that %u pictures and %u palettes take", fn,
		        block.size(), fixedSize + kPaletteSize * palettes, count, palettes);
		return false;
	}

	_infos.resize(count);
	const uint32 flags = 2 + count, sizes = flags + count, unpacked = sizes + 4 * count, palette = unpacked + 4 * count;
	for (uint32 i = 0; i < count; i++) {
		Info &info = _infos[i];
		info.flags = block[flags + i];
		info.height = READ_BE_UINT16(&block[sizes + 4 * i]);
		info.width = READ_BE_UINT16(&block[sizes + 4 * i + 2]);
		info.unpackedSize = READ_BE_UINT32(&block[unpacked + 4 * i]);
		info.palette = block[palette + i];
	}
	_palettes.resize(kPaletteSize * palettes);
	if (palettes)
		memcpy(&_palettes[0], &block[fixedSize], _palettes.size());

	debugC(1, kDebugResource, "MMFW %s: %u pictures, %u shared palettes", fn, count, palettes);
	return true;
}

Common::String MmfwPictures::readPicture(uint index, Common::Array<byte> &data) const {
	Common::SeekableReadStream *stream = _archive.createReadStreamAt(index);
	if (!stream)
		return "cannot open the archive";
	Common::Array<byte> packed(stream->size());
	const bool ok = packed.empty() || stream->read(&packed[0], packed.size()) == packed.size();
	delete stream;
	if (!ok)
		return "cannot read the member";

	const uint32 size = _infos[index].unpackedSize;
	if (size == 0) {
		data.swap(packed);
		return Common::String();
	}
	// A source byte makes at most 255 bytes, so refuse a size the stream
	// can't reach before making room for it.
	if (packed.empty() || size / 256 > packed.size())
		return Common::String::format("%u bytes cannot decompress to %u", packed.size(), size);
	data.resize(size);
	const char *fault = decompressLzo1x(&packed[0], packed.size(), &data[0], size);
	return fault ? Common::String(fault) : Common::String();
}

/**
 * Write @p count pixels as RGBA32. A colour is stored as alpha, red, green
 * and blue, the alpha inverted: 0 is opaque.
 */
static void convertPixels(const byte *src, uint count, const byte *palette, byte *dst) {
	for (uint i = 0; i < count; i++, dst += 4) {
		const byte *color = palette ? palette + 4 * src[i] : src + 4 * i;
		dst[0] = color[1];
		dst[1] = color[2];
		dst[2] = color[3];
		dst[3] = 255 - color[0];
	}
}

Common::String MmfwPictures::decodeFlat(const Info &info, const byte *pixels, uint32 size, const byte *palette, Graphics::ManagedSurface &dst) const {
	// 8-bit rows are padded to a multiple of 4 bytes.
	const uint32 stride = palette ? (info.width + 3) & ~3 : 4 * info.width;
	if ((uint64)stride * info.height != size)
		return Common::String::format("%u bytes of pixels, not the %u of %ux%u", size, stride * info.height, info.width, info.height);

	dst.create(info.width, info.height, Graphics::PixelFormat::createFormatRGBA32());
	for (uint y = 0; y < info.height; y++)
		convertPixels(pixels + y * stride, info.width, palette, (byte *)dst.getBasePtr(0, y));
	return Common::String();
}

Common::String MmfwPictures::decodeRowTable(const Info &info, const byte *table, uint32 size, const byte *palette, Graphics::ManagedSurface &dst) const {
	// u16 offsets from the table's start: each row's runs, then each row's
	// pixels, the last being the end. A row's runs are bytes that alternate
	// transparent and drawn widths, transparent first; only drawn pixels are
	// stored. Check it all before drawing, as the original does (0x4107C0).
	const uint height = info.height, width = info.width;
	const uint bytesPerPixel = palette ? 1 : 4;
	const uint32 tableSize = 2 * (2 * height + 1);
	if (size < tableSize)
		return Common::String::format("%u bytes are too few for the row table of %u rows", size, height);
	for (uint i = 0; i <= 2 * height; i++) {
		const uint32 offset = READ_BE_UINT16(table + 2 * i);
		const uint32 last = i ? READ_BE_UINT16(table + 2 * i - 2) : tableSize;
		if (offset > size)
			return Common::String::format("row table offset %u (0x%x) is past the end 0x%x", i, offset, size);
		// The rows' offsets ascend; the pixels' may repeat, for an empty row.
		if (offset < last || (offset == last && i > 0 && i <= height))
			return Common::String::format("row table offset %u (0x%x) is out of order after 0x%x", i, offset, last);
	}
	if (READ_BE_UINT16(table + 4 * height) != size)
		return Common::String::format("the row table ends at 0x%x, not 0x%x", READ_BE_UINT16(table + 4 * height), size);

	for (uint y = 0; y < height; y++) {
		// The last row's runs end where the pixels start.
		const byte *run = table + READ_BE_UINT16(table + 2 * y);
		const byte *runEnd = table + READ_BE_UINT16(table + 2 * y + 2);
		const uint32 stored = READ_BE_UINT16(table + 2 * (height + y) + 2) - READ_BE_UINT16(table + 2 * (height + y));
		uint32 x = 0, drawn = 0;
		for (bool draw = false; x < width; draw = !draw) {
			if (run == runEnd)
				return Common::String::format("row %u's runs stop at %u of %u", y, x, width);
			x += *run;
			if (draw)
				drawn += *run;
			run++;
		}
		// The list may be padded, so stop at the width and not at its end.
		if (x != width)
			return Common::String::format("row %u's runs are %u wide, past the width %u", y, x, width);
		if (drawn * bytesPerPixel != stored)
			return Common::String::format("row %u draws %u pixels but has %u bytes of them", y, drawn, stored);
	}

	dst.create(width, height, Graphics::PixelFormat::createFormatRGBA32());
	dst.clear();
	for (uint y = 0; y < height; y++) {
		const byte *run = table + READ_BE_UINT16(table + 2 * y);
		const byte *pixels = table + READ_BE_UINT16(table + 2 * (height + y));
		byte *out = (byte *)dst.getBasePtr(0, y);
		uint x = 0;
		for (bool draw = false; x < width; draw = !draw) {
			if (draw) {
				convertPixels(pixels, *run, palette, out + 4 * x);
				pixels += *run * bytesPerPixel;
			}
			x += *run++;
		}
	}
	return Common::String();
}

bool MmfwPictures::decode(uint index, Graphics::ManagedSurface &dst) const {
	const Info &info = _infos[index];
	Common::Array<byte> data;
	Common::String fault;

	// A surface's sizes are int16, as the original's are.
	if (info.width == 0 || info.height == 0 || info.width > 0x7FFF || info.height > 0x7FFF)
		fault = Common::String::format("the size is %ux%u", info.width, info.height);
	else
		fault = readPicture(index, data);

	const byte *palette = nullptr;
	uint32 start = 0;
	if (fault.empty() && (info.flags & kFlag8Bit)) {
		const uint32 shared = kPaletteSize * (info.palette - 2);
		if (info.palette == 0) {
			// Case File #1 has one, a mask; none of Gen 2's lacks a palette.
			fault = "8-bit with no palette";
		} else if (info.palette >= 2) {
			if (shared >= _palettes.size())
				fault = Common::String::format("shared palette %u of %u", info.palette - 2, _palettes.size() / kPaletteSize);
			else
				palette = &_palettes[shared];
		}
	}
	if (fault.empty() && info.palette == 1) {
		if (data.size() < kPaletteSize)
			fault = Common::String::format("%u bytes are too few for the palette", data.size());
		else if (info.flags & kFlag8Bit)
			palette = &data[0];
		start = kPaletteSize;
	}
	if (fault.empty() && start >= data.size())
		fault = "no pixels";

	if (fault.empty()) {
		if (info.flags & kFlagRowTable)
			fault = decodeRowTable(info, &data[start], data.size() - start, palette, dst);
		else
			fault = decodeFlat(info, &data[start], data.size() - start, palette, dst);
	}
	if (fault.empty())
		return true;
	warning("MMFW %s: picture %u, %s: %s", _archive.getFileName().c_str(), index,
	        _archive.getMemberAt(index).name.c_str(), fault.c_str());
	return false;
}

uint MmfwPictures::checkPictures() const {
	const char *fn = _archive.getFileName().c_str();
	Graphics::ManagedSurface surface;
	uint failed = 0;
	for (uint i = 0; i < _infos.size(); i++) {
		const Info &info = _infos[i];
		const bool ok = decode(i, surface);
		debugC(3, kDebugGraphics, "picture %s %u %s %ux%u flags 0x%02x palette %u %s", fn, i, _archive.getMemberAt(i).name.c_str(),
		       info.width, info.height, info.flags, info.palette, ok ? hashRgba(surface.rawSurface()).c_str() : "FAIL");
		if (!ok)
			failed++;
	}
	debugC(3, kDebugGraphics, "picture check %s: %u pictures, %u failed", fn, _infos.size(), failed);
	return failed;
}

Common::String hashRgba(const Graphics::Surface &s) {
	assert(s.format == Graphics::PixelFormat::createFormatRGBA32());
	Common::Array<byte> rows(4 * s.w * s.h);
	for (int y = 0; y < s.h; y++)
		memcpy(&rows[4 * s.w * y], s.getBasePtr(0, y), 4 * s.w);
	Common::MemoryReadStream stream(rows.data(), rows.size());
	return Common::computeStreamMD5AsString(stream);
}

bool mmfwPixelHits(const Graphics::ManagedSurface &surface, bool masked, int x, int y) {
	if (x < 0 || y < 0 || x >= surface.w || y >= surface.h)
		return false;
	if (!masked)
		return true;
	uint8 a, r, g, b;
	surface.format.colorToARGB(surface.getPixel(x, y), a, r, g, b);
	return a != 0;
}

} // End of namespace Terraglyph
