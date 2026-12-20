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

#include "gui/qrcode.h"

#include "common/util.h"
#include "graphics/pixelformat.h"
#include "graphics/surface.h"

namespace GUI {

namespace {

// Error correction codewords per block, and blocks, at level M, versions 1-10
const int kEccPerBlock[] = { 10, 16, 26, 18, 24, 16, 18, 22, 22, 26 };
const int kNumBlocks[] = { 1, 1, 1, 2, 2, 4, 4, 4, 5, 5 };
const int kMaxVersion = 10;
// The format bits' error correction level: M is 0
const int kFormatEccM = 0;

bool bit(uint32 x, int i) {
	return ((x >> i) & 1) != 0;
}

int numRawDataModules(int ver) {
	int result = (16 * ver + 128) * ver + 64;
	if (ver >= 2) {
		const int numAlign = ver / 7 + 2;
		result -= (25 * numAlign - 10) * numAlign - 55;
		if (ver >= 7)
			result -= 36;
	}
	return result;
}

int numDataCodewords(int ver) {
	return numRawDataModules(ver) / 8 - kEccPerBlock[ver - 1] * kNumBlocks[ver - 1];
}

class BitBuffer {
public:
	explicit BitBuffer(int capacityBits) : _bytes((capacityBits + 7) / 8, 0), _length(0) {}

	void append(uint32 val, int len) {
		for (int i = len - 1; i >= 0; i--, _length++) {
			if (bit(val, i))
				_bytes[_length >> 3] |= (byte)(0x80 >> (_length & 7));
		}
	}

	int length() const { return _length; }
	const Common::Array<byte> &bytes() const { return _bytes; }

private:
	Common::Array<byte> _bytes;
	int _length;
};

// Mode, count, the bytes, the terminator and padding, as codewords
Common::Array<byte> dataCodewords(int ver, const Common::String &data) {
	const int capacityBits = numDataCodewords(ver) * 8;
	BitBuffer bb(capacityBits);
	bb.append(0x4, 4); // byte mode
	bb.append(data.size(), ver <= 9 ? 8 : 16);
	for (uint i = 0; i < data.size(); i++)
		bb.append((byte)data[i], 8);
	bb.append(0, MIN(4, capacityBits - bb.length()));
	bb.append(0, (8 - bb.length() % 8) % 8);
	for (uint32 pad = 0xEC; bb.length() < capacityBits; pad ^= 0xEC ^ 0x11)
		bb.append(pad, 8);
	return bb.bytes();
}

// Multiplication in GF(2^8) modulo x^8 + x^4 + x^3 + x^2 + 1
int gfMultiply(int x, int y) {
	int z = 0;
	for (int i = 7; i >= 0; i--) {
		z = (z << 1) ^ ((z >> 7) * 0x11D);
		z ^= ((y >> i) & 1) * x;
	}
	return z;
}

Common::Array<byte> reedSolomonDivisor(int degree) {
	Common::Array<byte> result(degree, 0);
	result[degree - 1] = 1;
	int root = 1;
	for (int i = 0; i < degree; i++) {
		for (int j = 0; j < degree; j++) {
			result[j] = (byte)gfMultiply(result[j], root);
			if (j + 1 < degree)
				result[j] ^= result[j + 1];
		}
		root = gfMultiply(root, 0x02);
	}
	return result;
}

Common::Array<byte> reedSolomonRemainder(const byte *data, int len, const Common::Array<byte> &divisor) {
	const int degree = divisor.size();
	Common::Array<byte> result(degree, 0);
	for (int n = 0; n < len; n++) {
		const int factor = data[n] ^ result[0];
		for (int i = 0; i + 1 < degree; i++)
			result[i] = result[i + 1];
		result[degree - 1] = 0;
		for (int i = 0; i < degree; i++)
			result[i] ^= (byte)gfMultiply(divisor[i], factor);
	}
	return result;
}

Common::Array<byte> addEccAndInterleave(int ver, const Common::Array<byte> &data) {
	const int numBlocks = kNumBlocks[ver - 1];
	const int blockEccLen = kEccPerBlock[ver - 1];
	const int rawCodewords = numRawDataModules(ver) / 8;
	const int numShortBlocks = numBlocks - rawCodewords % numBlocks;
	const int shortBlockLen = rawCodewords / numBlocks;

	Common::Array<Common::Array<byte> > blocks;
	const Common::Array<byte> divisor = reedSolomonDivisor(blockEccLen);
	for (int i = 0, k = 0; i < numBlocks; i++) {
		const int datLen = shortBlockLen - blockEccLen + (i < numShortBlocks ? 0 : 1);
		Common::Array<byte> block(shortBlockLen + 1, 0);
		for (int j = 0; j < datLen; j++)
			block[j] = data[k + j];
		const Common::Array<byte> ecc = reedSolomonRemainder(&data[k], datLen, divisor);
		k += datLen;
		for (int j = 0; j < blockEccLen; j++)
			block[block.size() - blockEccLen + j] = ecc[j];
		blocks.push_back(block);
	}

	Common::Array<byte> result;
	for (uint i = 0; i < blocks[0].size(); i++) {
		for (int j = 0; j < numBlocks; j++) {
			// A short block has no byte at the last data position
			if ((int)i != shortBlockLen - blockEccLen || j >= numShortBlocks)
				result.push_back(blocks[j][i]);
		}
	}
	return result;
}

Common::Array<int> alignmentPatternPositions(int ver) {
	Common::Array<int> result;
	if (ver == 1)
		return result;
	const int numAlign = ver / 7 + 2;
	const int step = (ver * 4 + numAlign * 2 + 1) / (numAlign * 2 - 2) * 2;
	result.resize(numAlign);
	result[0] = 6;
	for (int i = numAlign - 1, pos = ver * 4 + 17 - 7; i >= 1; i--, pos -= step)
		result[i] = pos;
	return result;
}

} // End of anonymous namespace

QrCode::QrCode(const Common::String &text) : _size(0) {
	int ver = 0;
	for (int v = 1; v <= kMaxVersion; v++) {
		const int countBits = v <= 9 ? 8 : 16;
		if (4 + countBits + 8 * (int)text.size() <= 8 * numDataCodewords(v)) {
			ver = v;
			break;
		}
	}
	if (!ver)
		return;

	_size = ver * 4 + 17;
	_modules.resize(_size * _size);
	_isFunction.resize(_size * _size);
	for (int i = 0; i < _size * _size; i++) {
		_modules[i] = false;
		_isFunction[i] = false;
	}

	drawFunctionPatterns(ver);
	drawCodewords(addEccAndInterleave(ver, dataCodewords(ver, text)));

	int bestMask = 0;
	int bestPenalty = 0x7FFFFFFF;
	for (int mask = 0; mask < 8; mask++) {
		applyMask(mask);
		drawFormatBits(mask);
		const int penalty = penaltyScore();
		if (penalty < bestPenalty) {
			bestMask = mask;
			bestPenalty = penalty;
		}
		applyMask(mask); // XOR again undoes it
	}
	applyMask(bestMask);
	drawFormatBits(bestMask);
}

bool QrCode::isDark(int x, int y) const {
	return x >= 0 && y >= 0 && x < _size && y < _size && module(x, y);
}

Graphics::Surface *QrCode::render(int side, int border, const Graphics::PixelFormat &format) const {
	if (!isValid() || format.bytesPerPixel < 2)
		return nullptr;
	const int modules = _size + 2 * border;
	const int scale = MAX(side / modules, 1);
	const int pixels = modules * scale;

	Graphics::Surface *surf = new Graphics::Surface();
	surf->create(pixels, pixels, format);
	const uint32 light = format.RGBToColor(255, 255, 255);
	const uint32 dark = format.RGBToColor(0, 0, 0);
	for (int y = 0; y < pixels; y++) {
		for (int x = 0; x < pixels; x++)
			surf->setPixel(x, y, isDark(x / scale - border, y / scale - border) ? dark : light);
	}
	return surf;
}

void QrCode::setFunctionModule(int x, int y, bool dark) {
	_modules[y * _size + x] = dark;
	_isFunction[y * _size + x] = true;
}

void QrCode::drawFunctionPatterns(int ver) {
	for (int i = 0; i < _size; i++) {
		setFunctionModule(6, i, i % 2 == 0);
		setFunctionModule(i, 6, i % 2 == 0);
	}

	drawFinderPattern(3, 3);
	drawFinderPattern(_size - 4, 3);
	drawFinderPattern(3, _size - 4);

	const Common::Array<int> align = alignmentPatternPositions(ver);
	const int numAlign = align.size();
	for (int i = 0; i < numAlign; i++) {
		for (int j = 0; j < numAlign; j++) {
			// Not on the three finder patterns
			if ((i == 0 && j == 0) || (i == 0 && j == numAlign - 1) || (i == numAlign - 1 && j == 0))
				continue;
			drawAlignmentPattern(align[i], align[j]);
		}
	}

	drawFormatBits(0); // reserves the area; the real bits come after masking
	drawVersion(ver);
}

void QrCode::drawFinderPattern(int x, int y) {
	for (int dy = -4; dy <= 4; dy++) {
		for (int dx = -4; dx <= 4; dx++) {
			const int dist = MAX(ABS(dx), ABS(dy));
			const int xx = x + dx, yy = y + dy;
			if (xx >= 0 && xx < _size && yy >= 0 && yy < _size)
				setFunctionModule(xx, yy, dist != 2 && dist != 4);
		}
	}
}

void QrCode::drawAlignmentPattern(int x, int y) {
	for (int dy = -2; dy <= 2; dy++) {
		for (int dx = -2; dx <= 2; dx++)
			setFunctionModule(x + dx, y + dy, MAX(ABS(dx), ABS(dy)) != 1);
	}
}

void QrCode::drawFormatBits(int mask) {
	const uint32 data = kFormatEccM << 3 | mask;
	uint32 rem = data;
	for (int i = 0; i < 10; i++)
		rem = (rem << 1) ^ ((rem >> 9) * 0x537);
	const uint32 bits = (data << 10 | rem) ^ 0x5412;

	for (int i = 0; i <= 5; i++)
		setFunctionModule(8, i, bit(bits, i));
	setFunctionModule(8, 7, bit(bits, 6));
	setFunctionModule(8, 8, bit(bits, 7));
	setFunctionModule(7, 8, bit(bits, 8));
	for (int i = 9; i < 15; i++)
		setFunctionModule(14 - i, 8, bit(bits, i));

	for (int i = 0; i < 8; i++)
		setFunctionModule(_size - 1 - i, 8, bit(bits, i));
	for (int i = 8; i < 15; i++)
		setFunctionModule(8, _size - 15 + i, bit(bits, i));
	setFunctionModule(8, _size - 8, true); // the dark module
}

void QrCode::drawVersion(int ver) {
	if (ver < 7)
		return;
	uint32 rem = ver;
	for (int i = 0; i < 12; i++)
		rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
	const uint32 bits = (uint32)ver << 12 | rem;
	for (int i = 0; i < 18; i++) {
		const bool b = bit(bits, i);
		const int a = _size - 11 + i % 3;
		const int c = i / 3;
		setFunctionModule(a, c, b);
		setFunctionModule(c, a, b);
	}
}

void QrCode::drawCodewords(const Common::Array<byte> &data) {
	uint i = 0;
	for (int right = _size - 1; right >= 1; right -= 2) {
		if (right == 6)
			right = 5; // skip the vertical timing pattern
		for (int vert = 0; vert < _size; vert++) {
			for (int j = 0; j < 2; j++) {
				const int x = right - j;
				const bool upward = ((right + 1) & 2) == 0;
				const int y = upward ? _size - 1 - vert : vert;
				if (!_isFunction[y * _size + x] && i < data.size() * 8) {
					_modules[y * _size + x] = bit(data[i >> 3], 7 - (i & 7));
					i++;
				}
			}
		}
	}
}

void QrCode::applyMask(int mask) {
	for (int y = 0; y < _size; y++) {
		for (int x = 0; x < _size; x++) {
			bool invert;
			switch (mask) {
			case 0: invert = (x + y) % 2 == 0; break;
			case 1: invert = y % 2 == 0; break;
			case 2: invert = x % 3 == 0; break;
			case 3: invert = (x + y) % 3 == 0; break;
			case 4: invert = (x / 3 + y / 2) % 2 == 0; break;
			case 5: invert = x * y % 2 + x * y % 3 == 0; break;
			case 6: invert = (x * y % 2 + x * y % 3) % 2 == 0; break;
			default: invert = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
			}
			if (invert && !_isFunction[y * _size + x])
				_modules[y * _size + x] = !_modules[y * _size + x];
		}
	}
}

int QrCode::penaltyScore() const {
	int result = 0;
	for (int pass = 0; pass < 2; pass++) {
		const bool rows = pass == 0;
		for (int a = 0; a < _size; a++) {
			int runLen = 0;
			bool runColor = false;
			for (int b = 0; b < _size; b++) {
				const bool c = moduleAlong(rows, a, b);
				if (b > 0 && c == runColor) {
					runLen++;
					if (runLen == 5)
						result += 3;
					else if (runLen > 5)
						result++;
				} else {
					runColor = c;
					runLen = 1;
				}
			}
			// Finder-like 1:1:3:1:1 runs with four light modules on a side
			for (int b = 0; b + 7 <= _size; b++) {
				if (finderLike(rows, a, b) && (lightRun(rows, a, b - 4, b) || lightRun(rows, a, b + 7, b + 11)))
					result += 40;
			}
		}
	}

	for (int y = 0; y < _size - 1; y++) {
		for (int x = 0; x < _size - 1; x++) {
			const bool c = module(x, y);
			if (c == module(x + 1, y) && c == module(x, y + 1) && c == module(x + 1, y + 1))
				result += 3;
		}
	}

	int dark = 0;
	for (int i = 0; i < _size * _size; i++) {
		if (_modules[i])
			dark++;
	}
	const int total = _size * _size;
	const int k = (ABS(dark * 20 - total * 10) + total - 1) / total - 1;
	result += MAX(k, 0) * 10;
	return result;
}

bool QrCode::moduleAlong(bool rows, int a, int b) const {
	return rows ? module(b, a) : module(a, b);
}

bool QrCode::finderLike(bool rows, int a, int b) const {
	static const bool pattern[] = { true, false, true, true, true, false, true };
	for (int i = 0; i < 7; i++) {
		if (moduleAlong(rows, a, b + i) != pattern[i])
			return false;
	}
	return true;
}

// Light from start up to end; outside the code counts as light
bool QrCode::lightRun(bool rows, int a, int start, int end) const {
	for (int b = start; b < end; b++) {
		if (b >= 0 && b < _size && moduleAlong(rows, a, b))
			return false;
	}
	return true;
}

} // End of namespace GUI
