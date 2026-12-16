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

#include "common/util.h"

#include "terraglyph/formats/lzo1x.h"

namespace Terraglyph {

// A stream is a list of instructions, each a byte that may have more after
// it. An instruction copies literals, or copies a match from earlier output
// and then 0 to 3 literals. The first byte may be a run of literals instead.
//
//   0-15    after a match without literals: 3 + t literals, 0 for longer
//           after a match with 1 to 3 literals: 2 bytes from 1 to 1024 back
//           after a run of literals: 3 bytes from 2049 to 3072 back
//   16-31   2 + (t & 7) bytes from 16385 to 49151 back; 16384 back is the end
//   32-63   2 + (t & 31) bytes from 1 to 16384 back
//   64-255  1 + (t >> 5) bytes from 1 to 2048 back
//
// A length field of 0 means the length goes on: 255 for each zero byte, then
// the first byte that isn't.

namespace {

const char *const kCutShort = "the LZO1X stream is cut short";
const char *const kTooLong = "the LZO1X stream makes more than its size";

struct Decoder {
	const byte *src, *srcEnd;
	byte *dst, *dstStart, *dstEnd;
	const char *fault;

	uint32 readByte() {
		if (src == srcEnd) {
			fault = kCutShort;
			return 1; // not 0, so that readLength() ends
		}
		return *src++;
	}

	uint32 readLength(uint32 field, uint32 max) {
		if (field)
			return field;
		uint32 length = max, b;
		while ((b = readByte()) == 0)
			length += 255; // at most 255 a source byte, so it can't overflow
		return length + b;
	}

	bool copyLiterals(uint32 count) {
		if (fault)
			return false;
		if (count > (uint32)(srcEnd - src))
			fault = kCutShort;
		else if (count > (uint32)(dstEnd - dst))
			fault = kTooLong;
		if (fault)
			return false;
		memcpy(dst, src, count);
		src += count;
		dst += count;
		return true;
	}

	bool copyMatch(uint32 distance, uint32 count) {
		if (fault)
			return false;
		if (distance > (uint32)(dst - dstStart))
			fault = "an LZO1X match starts before the output";
		else if (count > (uint32)(dstEnd - dst))
			fault = kTooLong;
		if (fault)
			return false;
		// Byte by byte: a match may overlap what it writes.
		for (const byte *from = dst - distance; count > 0; count--)
			*dst++ = *from++;
		return true;
	}
};

} // End of anonymous namespace

const char *decompressLzo1x(const byte *src, uint32 srcSize, byte *dst, uint32 dstSize) {
	// Below this source size a length can't reach 4 GB. The Gen 2 archives
	// themselves are far smaller.
	if (srcSize > 0x1000000)
		return "the LZO1X stream is over 16 MB";

	Decoder d = { src, src + srcSize, dst, dst, dst + dstSize, nullptr };

	// How many literals followed the last match, or 4 after a run of them.
	uint32 state = 0;
	if (srcSize > 0 && *src > 17) {
		const uint32 count = d.readByte() - 17;
		if (!d.copyLiterals(count))
			return d.fault;
		state = MIN<uint32>(count, 4);
	}

	for (;;) {
		const uint32 t = d.readByte();
		if (d.fault)
			return d.fault;

		uint32 distance, count, literals;
		if (t < 16 && state == 0) {
			if (!d.copyLiterals(3 + d.readLength(t, 15)))
				return d.fault;
			state = 4;
			continue;
		} else if (t < 16) {
			distance = (d.readByte() << 2) + (t >> 2) + (state == 4 ? 2049 : 1);
			count = state == 4 ? 3 : 2;
			literals = t & 3;
		} else if (t < 64) {
			const uint32 max = t < 32 ? 7 : 31;
			count = 2 + d.readLength(t & max, max);
			uint32 v = d.readByte();
			v |= d.readByte() << 8;
			distance = (v >> 2) + 1;
			literals = v & 3;
			if (t < 32) {
				distance += 16383 + ((t & 8) << 11);
				if (distance == 16384 && !d.fault) {
					// The end marker, always the same three bytes.
					if (count != 3 || literals != 0)
						return "the LZO1X end marker is malformed";
					break;
				}
			}
		} else {
			distance = (d.readByte() << 3) + ((t >> 2) & 7) + 1;
			count = 1 + (t >> 5);
			literals = t & 3;
		}

		if (!d.copyMatch(distance, count) || !d.copyLiterals(literals))
			return d.fault;
		state = literals;
	}

	if (d.dst != d.dstEnd)
		return "the LZO1X stream makes less than its size";
	if (d.src != d.srcEnd)
		return "bytes follow the LZO1X stream's end marker";
	return nullptr;
}

} // End of namespace Terraglyph
