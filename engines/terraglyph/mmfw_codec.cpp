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

#include "common/endian.h"
#include "common/ptr.h"
#include "common/util.h"

#include "terraglyph/mmfw_codec.h"
#include "terraglyph/mmfw_codec_tables.h"

namespace Terraglyph {

void decodeDpcm(const byte *data, uint32 size, uint channels, int16 *samples) {
	// 0x42C5F0: a byte whose low 7 bits are 0x30 or more is a step, but for
	// 0xF8.
	for (uint32 i = 0; i < size; i++) {
		int value = kDpcmValues[data[i]];
		if ((data[i] & 0x7F) >= 0x30 && data[i] != 0xF8 && i >= channels)
			value += samples[i - channels];
		samples[i] = (int16)value;
	}
}

static const uint kFrameSize = 1024;          // samples a channel, and coefficients
static const uint kHalf = kFrameSize / 2;
static const uint kShortSize = 128;           // a short block; eight make a frame
static const uint kShortHalf = kShortSize / 2;
static const uint kShortCount = kFrameSize / kShortSize;
static const uint kFlat = kHalf - kShortHalf; // copied beside a short overlap
static const uint kMaxBands = kShortCount * ARRAYSIZE(kShortBands); // more than a long block's
static const int kGainCount = 97;
static const uint kMaxEscapeBits = 16;        // ours: the sounds on hand need 11 at most

enum BlockType {
	kLong = 0,
	kLongBeforeShort = 1,
	kLongAfterShort = 2,
	kShort = 3,
	// 4 to 6 look like a wavelet transform. No sound uses them.
	kLongBetweenShorts = 7
};

/**
 * The bits of one frame, from the top of each byte. Past the frame's end
 * they are 0, and isOverrun() says so.
 */
class FrameBits {
public:
	FrameBits(const byte *data, uint size) : _data(data), _size(8 * size), _pos(0), _overrun(false) {}

	uint getBit() {
		if (_pos >= _size) {
			_overrun = true;
			return 0;
		}
		const uint bit = (_data[_pos >> 3] >> (7 - (_pos & 7))) & 1;
		_pos++;
		return bit;
	}

	uint getBits(uint count) {
		uint value = 0;
		while (count--)
			value = value << 1 | getBit();
		return value;
	}

	/** A value from one of the trees. */
	uint32 getCode(const uint32 *tree) {
		while (*tree & 0x10000)
			tree += getBit() ? 1 : (*tree & 0xFFFF);
		return *tree;
	}

	bool isOverrun() const { return _overrun; }
	uint getLeft() const { return _size - _pos; }

private:
	const byte *_data;
	uint _size, _pos; // in bits
	bool _overrun;
};

/**
 * The inverse transform of a block of N coefficients, in place: y[k] is the
 * sum over n of x[n] cos(pi / N (n + 1/2)(k + 1/2)). It is a complex FFT of
 * half the size between two rotations.
 */
template<uint N>
class Transform {
public:
	Transform() {
		for (uint i = 0; i < N / 2; i++) {
			const double pre = -M_PI * (i + 0.25) / N, post = -M_PI * i / N;
			_preCos[i] = cos(pre);
			_preSin[i] = sin(pre);
			_postCos[i] = cos(post);
			_postSin[i] = sin(post);
		}
		for (uint i = 0; i < N / 4; i++) {
			_fftCos[i] = cos(-2 * M_PI * i / (N / 2));
			_fftSin[i] = sin(-2 * M_PI * i / (N / 2));
		}
	}

	void run(double *x) {
		const uint n = N / 2;
		for (uint i = 0, j = 0; i < n; i++) {
			const double a = x[2 * i], b = x[N - 1 - 2 * i];
			_re[j] = a * _preCos[i] - b * _preSin[i];
			_im[j] = a * _preSin[i] + b * _preCos[i];
			uint bit = n >> 1; // the next place in bit-reversed order
			for (; j & bit; bit >>= 1)
				j ^= bit;
			j |= bit;
		}
		for (uint length = 2; length <= n; length *= 2) {
			const uint half = length / 2, step = n / length;
			for (uint k = 0; k < half; k++) {
				const double c = _fftCos[k * step], s = _fftSin[k * step];
				for (uint i = k; i < n; i += length) {
					const uint m = i + half;
					const double a = _re[m] * c - _im[m] * s, b = _re[m] * s + _im[m] * c;
					_re[m] = _re[i] - a;
					_im[m] = _im[i] - b;
					_re[i] += a;
					_im[i] += b;
				}
			}
		}
		for (uint i = 0; i < n; i++) {
			x[2 * i] = _re[i] * _postCos[i] - _im[i] * _postSin[i];
			x[N - 1 - 2 * i] = -(_re[i] * _postSin[i] + _im[i] * _postCos[i]);
		}
	}

private:
	double _preCos[N / 2], _preSin[N / 2], _postCos[N / 2], _postSin[N / 2];
	double _fftCos[N / 4], _fftSin[N / 4];
	double _re[N / 2], _im[N / 2];
};

/** One compressed sound's decoder: each frame overlaps the one before it. */
class SoundDecoder {
public:
	explicit SoundDecoder(uint channels);

	/**
	 * Decode the next frame into @p samples, kFrameSize a channel. Returns
	 * what is wrong with it, or an empty string.
	 */
	Common::String decodeFrame(const byte *data, uint size, int16 *samples);

private:
	Common::String readSections(FrameBits &bits, bool isShort, uint total);
	Common::String readCoefficients(FrameBits &bits, bool isShort, const uint *groupEnds, uint groupCount, double *x);
	void synthesize(BlockType type, double *x, double *last);

	const uint _channels;
	double _gains[kGainCount];
	Transform<kFrameSize> _longTransform;
	Transform<kShortSize> _shortTransform;

	byte _books[kMaxBands]; // each band's codebook, 0 for silence
	byte _bandGains[kMaxBands];
	bool _mask[kMaxBands];  // the bands stored as mid and side
	double _coefficients[2][kFrameSize];
	double _last[2][kHalf]; // each channel's second half of the last block
	double _blocks[kFrameSize];
	double _out[kFrameSize];
};

SoundDecoder::SoundDecoder(uint channels) : _channels(channels) {
	for (int i = 0; i < kGainCount; i++) {
		const double power = pow(10.0, i / 10.0);
		_gains[i] = i < 20 ? floor(power * 16 + 0.5) / 32 : floor(power / 2 + 0.5);
	}
	for (uint c = 0; c < 2; c++) {
		for (uint i = 0; i < kHalf; i++)
			_last[c][i] = 0;
	}
}

static uint getBandStart(const uint16 *bands, uint band) {
	return band ? bands[band - 1] : 0;
}

/** A stored value to the power 3/2, with its sign. */
static double expandValue(int value) {
	const double a = ABS(value);
	return value < 0 ? -(a * sqrt(a)) : a * sqrt(a);
}

/** To the nearest, halves to even, within 16 bits. */
static int16 roundSample(double value) {
	if (value >= 32767)
		return 32767;
	if (value <= -32768)
		return -32768;
	int whole = (int)floor(value);
	const double rest = value - whole;
	if (rest > 0.5 || (rest == 0.5 && (whole & 1)))
		whole++;
	return (int16)whole;
}

/**
 * The size of a value too big for codebook 15: a run of ones gives its
 * length in bits. Returns false if it's longer than any sound needs.
 */
static bool readEscape(FrameBits &bits, int &value) {
	uint count = 4;
	while (bits.getBit()) {
		if (++count > kMaxEscapeBits)
			return false;
	}
	const int size = (1 << count) + bits.getBits(count);
	value = value < 0 ? -size : size;
	return true;
}

Common::String SoundDecoder::readSections(FrameBits &bits, bool isShort, uint total) {
	// Runs of bands that share a codebook (0x462580). A run of all ones goes
	// on in the next one, even when it has reached the last band.
	const uint runBits = isShort ? 3 : 5, more = (1 << runBits) - 1;
	for (uint band = 0; band < total;) {
		const byte book = bits.getBits(4);
		uint run;
		do {
			run = bits.getBits(runBits);
			if (bits.isOverrun())
				return "is cut short";
			if (run > total - band)
				return "has a section that runs past the last band";
			for (uint i = 0; i < run; i++)
				_books[band++] = book;
		} while (run == more);
	}
	return Common::String();
}

Common::String SoundDecoder::readCoefficients(FrameBits &bits, bool isShort, const uint *groupEnds, uint groupCount, double *x) {
	for (uint i = 0; i < kFrameSize; i++)
		x[i] = 0;
	const uint16 *bands = isShort ? kShortBands : kLongBands;
	const uint bandCount = isShort ? ARRAYSIZE(kShortBands) : ARRAYSIZE(kLongBands);
	const uint total = isShort ? kShortCount * bandCount : bandCount;

	const Common::String fault = readSections(bits, isShort, total);
	if (!fault.empty())
		return fault;

	// Scale factors (0x462880): one a band a group, where the group has
	// anything but silence in the band. The first is whole, the rest steps.
	int gain = -1;
	for (uint group = 0, first = 0; group < groupCount; first = groupEnds[group++]) {
		for (uint band = 0; band < bandCount; band++) {
			bool used = false;
			for (uint block = first; block < groupEnds[group]; block++)
				used |= _books[block * bandCount + band] != 0;
			if (!used)
				continue;
			gain = gain < 0 ? (int)bits.getBits(7) : gain + (int)bits.getCode(kScaleFactorBook) - 60;
			if (bits.isOverrun())
				return "is cut short";
			if (gain < 0 || gain >= kGainCount)
				return Common::String::format("has the scale factor %d", gain);
			for (uint block = first; block < groupEnds[group]; block++)
				_bandGains[block * bandCount + band] = gain;
		}
	}

	// Coefficients (0x462E10). Every band is a multiple of 4 wide, so a code
	// never runs into the next.
	for (uint i = 0; i < total; i++) {
		const uint book = _books[i];
		if (!book)
			continue;
		const uint start = kShortSize * (i / bandCount), band = i % bandCount;
		const double scale = _gains[_bandGains[i]];
		for (uint at = start + getBandStart(bands, band); at < start + bands[band];) {
			const uint32 code = bits.getCode(kBooks[book]);
			if (book <= 8) { // four signed 4-bit values
				for (int shift = 12; shift >= 0; shift -= 4)
					x[at++] = expandValue((int)(((code >> shift) & 15) ^ 8) - 8) * scale;
				continue;
			}
			for (int shift = 8; shift >= 0; shift -= 8) { // two signed 7-bit values
				int value = (int)(((code >> shift) & 127) ^ 64) - 64;
				if (book == 15 && ABS(value) == 16 && !readEscape(bits, value))
					return Common::String::format("has an escape of more than %u bits", kMaxEscapeBits);
				x[at++] = expandValue(value) * scale;
			}
		}
		if (bits.isOverrun())
			return "is cut short";
	}
	return Common::String();
}

Common::String SoundDecoder::decodeFrame(const byte *data, uint size, int16 *samples) {
	// The header (0x461830).
	FrameBits bits(data, size);
	if (bits.getBit())
		return "starts with a 1 bit";
	const uint type = bits.getBits(3);
	if (type > kShort && type < kLongBetweenShorts)
		return Common::String::format("has block type %u, which is not known", type);
	const bool isShort = type == kShort;
	const uint16 *bands = isShort ? kShortBands : kLongBands;
	const uint bandCount = isShort ? ARRAYSIZE(kShortBands) : ARRAYSIZE(kLongBands);

	// Neighbouring short blocks can share their scale factors and mask
	// (0x462130): a 0 starts a new group.
	uint groupEnds[kShortCount], groupCount = 0;
	for (uint block = 1; isShort && block < kShortCount; block++) {
		if (!bits.getBit())
			groupEnds[groupCount++] = block;
	}
	groupEnds[groupCount++] = isShort ? kShortCount : 1;

	const bool masked = bits.getBit() != 0;
	for (uint i = 0; masked && i < groupCount * bandCount; i++)
		_mask[i] = bits.getBit() != 0;

	for (uint c = 0; c < _channels; c++) {
		const Common::String fault = readCoefficients(bits, isShort, groupEnds, groupCount, _coefficients[c]);
		if (!fault.empty())
			return fault;
	}
	if (bits.getLeft() > 7)
		return Common::String::format("has %u bits left over", bits.getLeft());

	if (masked && _channels == 2) {
		for (uint group = 0, block = 0; group < groupCount; group++) {
			for (; block < groupEnds[group]; block++) {
				for (uint band = 0; band < bandCount; band++) {
					if (!_mask[group * bandCount + band])
						continue;
					for (uint i = kShortSize * block + getBandStart(bands, band); i < kShortSize * block + bands[band]; i++) {
						const double first = _coefficients[0][i], second = _coefficients[1][i];
						_coefficients[0][i] = second - first;
						_coefficients[1][i] = first + second;
					}
				}
			}
		}
	}

	for (uint c = 0; c < _channels; c++) {
		synthesize((BlockType)type, _coefficients[c], _last[c]);
		for (uint i = 0; i < kFrameSize; i++)
			samples[i * _channels + c] = roundSample(_out[i]);
	}
	return Common::String();
}

/** Overlap @p n values of the last block with @p n of this one, into 2n samples. */
static void overlap(double *out, const double *last, const double *now, const float *window, uint n) {
	for (uint i = 0; i < n; i++) {
		const double a = last[n - 1 - i], b = now[i];
		const double rise = window[i], fall = window[2 * n - 1 - i];
		out[i] = b * rise - a * fall;
		out[2 * n - 1 - i] = -a * rise - b * fall;
	}
}

void SoundDecoder::synthesize(BlockType type, double *x, double *last) {
	if (type == kShort) {
		const double scale = 1 / (kShortHalf * M_SQRT2);
		for (uint block = 0; block < kShortCount; block++)
			_shortTransform.run(x + kShortSize * block);
		for (uint i = 0; i < kFrameSize; i++)
			x[i] *= scale;

		// Eight overlaps of 128 samples. The first 576 finish this frame;
		// the other 448 and the last block's half wait for the next one.
		overlap(_blocks, last + kFlat, x + kShortHalf, kShortWindow, kShortHalf);
		for (uint block = 1; block < kShortCount; block++)
			overlap(_blocks + kShortSize * block, x + kShortSize * (block - 1), x + kShortSize * block + kShortHalf, kShortWindow, kShortHalf);
		for (uint i = 0; i < kFlat; i++)
			_out[i] = last[i];
		for (uint i = 0; i < kFrameSize - kFlat; i++)
			_out[kFlat + i] = _blocks[i];
		for (uint i = 0; i < kFlat; i++)
			last[i] = _blocks[kFrameSize - kFlat + i];
		for (uint i = 0; i < kShortHalf; i++)
			last[kFlat + i] = x[kFrameSize - kShortSize + i];
		return;
	}

	const double scale = 1 / (kHalf * M_SQRT2);
	_longTransform.run(x);
	for (uint i = 0; i < kFrameSize; i++)
		x[i] *= scale;

	if (type == kLong || type == kLongBeforeShort) {
		overlap(_out, last, x + kHalf, kLongWindow, kHalf);
	} else { // the block before was short: a short overlap in the middle
		for (uint i = 0; i < kFlat; i++)
			_out[i] = last[i];
		overlap(_out + kFlat, last + kFlat, x + kFrameSize - kShortHalf, kShortWindow, kShortHalf);
		for (uint i = 0; i < kFlat; i++)
			_out[kHalf + kShortHalf + i] = -x[kFrameSize - kShortHalf - 1 - i];
	}

	if (type == kLong || type == kLongAfterShort) {
		for (uint i = 0; i < kHalf; i++)
			last[i] = x[i];
	} else { // the next block is short
		for (uint i = 0; i < kFlat; i++)
			last[i] = -x[kHalf - 1 - i];
		for (uint i = 0; i < kShortHalf; i++)
			last[kFlat + i] = x[i];
	}
}

Common::String decodeCompressed(const byte *data, uint32 size, uint channels, uint32 count, Common::Array<int16> &samples) {
	// A table of big-endian u16 frame sizes, then the frames.
	const uint32 perFrame = kFrameSize * channels;
	if (count % perFrame != 0)
		return Common::String::format("the decoded size, %u bytes, is not whole frames", 2 * count);
	const uint32 frames = count / perFrame;
	if (2 * frames > size)
		return Common::String::format("the frame table is %u bytes, but the sound has %u", 2 * frames, size);
	uint32 sum = 2 * frames;
	for (uint32 i = 0; i < frames; i++)
		sum += READ_BE_UINT16(data + 2 * i);
	if (sum != size)
		return Common::String::format("the frames add up to %u bytes, but the sound has %u", sum, size);

	samples.resize(count);
	Common::ScopedPtr<SoundDecoder> decoder(new SoundDecoder(channels));
	const byte *frame = data + 2 * frames;
	for (uint32 i = 0; i < frames; i++) {
		const uint frameSize = READ_BE_UINT16(data + 2 * i);
		const Common::String fault = decoder->decodeFrame(frame, frameSize, &samples[perFrame * i]);
		if (!fault.empty())
			return Common::String::format("frame %u of %u %s", i, frames, fault.c_str());
		frame += frameSize;
	}
	return Common::String();
}

} // End of namespace Terraglyph
