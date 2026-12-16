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

#ifndef TERRAGLYPH_MMFW_CODEC_H
#define TERRAGLYPH_MMFW_CODEC_H

#include "common/array.h"
#include "common/str.h"

namespace Terraglyph {

/**
 * Decode @p size bytes of a DPCM sound, one sample each, its channels
 * alternating. A byte is a sample, or a step from the channel's last one.
 */
void decodeDpcm(const byte *data, uint32 size, uint channels, int16 *samples);

/**
 * Decode a compressed sound of @p count samples, its channels alternating.
 * Returns what is wrong, or an empty string.
 *
 * The codec is much like AAC: Huffman-coded coefficients, scaled by band,
 * through an inverse MDCT. But the power law, the codes, the bands, the
 * header and the long window are its own, so an AAC decoder can't read it.
 * Nothing in the game names it. A frame is 1,024 samples a channel.
 *
 * The arithmetic is in double precision throughout, so that every sample is
 * the one tools/Get-MmfwSound.ps1 gives.
 */
Common::String decodeCompressed(const byte *data, uint32 size, uint channels, uint32 count, Common::Array<int16> &samples);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_MMFW_CODEC_H
