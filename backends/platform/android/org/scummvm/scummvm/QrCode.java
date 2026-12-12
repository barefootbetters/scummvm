package org.scummvm.scummvm;

import java.nio.charset.Charset;

/**
 * A QR code for a short text, such as a web address, so a TV can show it for
 * a phone to scan. Byte mode, error correction level M, versions 1 to 10
 * (up to 213 bytes), with the mask chosen by the standard's penalty rules.
 * Follows ISO/IEC 18004 as Project Nayuki's QR code generator lays it out.
 */
public final class QrCode {

	private static final Charset UTF8 = Charset.forName("UTF-8");

	// Error correction codewords per block, and blocks, at level M, versions 1-10
	private static final int[] ECC_PER_BLOCK = { 10, 16, 26, 18, 24, 16, 18, 22, 22, 26 };
	private static final int[] NUM_BLOCKS = { 1, 1, 1, 2, 2, 4, 4, 4, 5, 5 };
	private static final int MAX_VERSION = 10;
	// The format bits' error correction level: M is 0
	private static final int FORMAT_ECC_M = 0;

	public final int size;
	private final boolean[][] _modules;   // [y][x], true is dark
	private final boolean[][] _isFunction;

	/** The code for text, or null if it's too long for version 10 */
	public static QrCode encode(String text) {
		byte[] data = text.getBytes(UTF8);
		for (int ver = 1; ver <= MAX_VERSION; ver++) {
			int countBits = ver <= 9 ? 8 : 16;
			if (4 + countBits + 8 * data.length <= 8 * numDataCodewords(ver))
				return new QrCode(ver, data);
		}
		return null;
	}

	/** Whether the module at (x, y) is dark; outside the code is light */
	public boolean isDark(int x, int y) {
		return x >= 0 && y >= 0 && x < size && y < size && _modules[y][x];
	}

	private QrCode(int ver, byte[] data) {
		size = ver * 4 + 17;
		_modules = new boolean[size][size];
		_isFunction = new boolean[size][size];

		drawFunctionPatterns(ver);
		drawCodewords(addEccAndInterleave(ver, dataCodewords(ver, data)));

		int bestMask = 0;
		int bestPenalty = Integer.MAX_VALUE;
		for (int mask = 0; mask < 8; mask++) {
			applyMask(mask);
			drawFormatBits(mask);
			int penalty = penaltyScore();
			if (penalty < bestPenalty) {
				bestMask = mask;
				bestPenalty = penalty;
			}
			applyMask(mask); // XOR again undoes it
		}
		applyMask(bestMask);
		drawFormatBits(bestMask);
	}

	// region Data and error correction

	private static int numRawDataModules(int ver) {
		int result = (16 * ver + 128) * ver + 64;
		if (ver >= 2) {
			int numAlign = ver / 7 + 2;
			result -= (25 * numAlign - 10) * numAlign - 55;
			if (ver >= 7)
				result -= 36;
		}
		return result;
	}

	private static int numDataCodewords(int ver) {
		return numRawDataModules(ver) / 8 - ECC_PER_BLOCK[ver - 1] * NUM_BLOCKS[ver - 1];
	}

	/** Mode, count, the bytes, the terminator and padding, as codewords */
	private static byte[] dataCodewords(int ver, byte[] data) {
		int capacityBits = numDataCodewords(ver) * 8;
		BitBuffer bb = new BitBuffer(capacityBits);
		bb.append(0x4, 4); // byte mode
		bb.append(data.length, ver <= 9 ? 8 : 16);
		for (byte b : data)
			bb.append(b & 0xFF, 8);
		bb.append(0, Math.min(4, capacityBits - bb.length));
		bb.append(0, (8 - bb.length % 8) % 8);
		for (int pad = 0xEC; bb.length < capacityBits; pad ^= 0xEC ^ 0x11)
			bb.append(pad, 8);
		return bb.toBytes();
	}

	private static byte[] addEccAndInterleave(int ver, byte[] data) {
		int numBlocks = NUM_BLOCKS[ver - 1];
		int blockEccLen = ECC_PER_BLOCK[ver - 1];
		int rawCodewords = numRawDataModules(ver) / 8;
		int numShortBlocks = numBlocks - rawCodewords % numBlocks;
		int shortBlockLen = rawCodewords / numBlocks;

		byte[][] blocks = new byte[numBlocks][];
		byte[] divisor = reedSolomonDivisor(blockEccLen);
		for (int i = 0, k = 0; i < numBlocks; i++) {
			int datLen = shortBlockLen - blockEccLen + (i < numShortBlocks ? 0 : 1);
			byte[] dat = new byte[datLen];
			System.arraycopy(data, k, dat, 0, datLen);
			k += datLen;
			byte[] block = new byte[shortBlockLen + 1];
			System.arraycopy(dat, 0, block, 0, datLen);
			byte[] ecc = reedSolomonRemainder(dat, divisor);
			System.arraycopy(ecc, 0, block, block.length - blockEccLen, blockEccLen);
			blocks[i] = block;
		}

		byte[] result = new byte[rawCodewords];
		int n = 0;
		for (int i = 0; i < blocks[0].length; i++) {
			for (int j = 0; j < blocks.length; j++) {
				// A short block has no byte at the last data position
				if (i != shortBlockLen - blockEccLen || j >= numShortBlocks)
					result[n++] = blocks[j][i];
			}
		}
		return result;
	}

	private static byte[] reedSolomonDivisor(int degree) {
		byte[] result = new byte[degree];
		result[degree - 1] = 1;
		int root = 1;
		for (int i = 0; i < degree; i++) {
			for (int j = 0; j < result.length; j++) {
				result[j] = (byte)gfMultiply(result[j] & 0xFF, root);
				if (j + 1 < result.length)
					result[j] ^= result[j + 1];
			}
			root = gfMultiply(root, 0x02);
		}
		return result;
	}

	private static byte[] reedSolomonRemainder(byte[] data, byte[] divisor) {
		byte[] result = new byte[divisor.length];
		for (byte b : data) {
			int factor = (b ^ result[0]) & 0xFF;
			System.arraycopy(result, 1, result, 0, result.length - 1);
			result[result.length - 1] = 0;
			for (int i = 0; i < result.length; i++)
				result[i] ^= (byte)gfMultiply(divisor[i] & 0xFF, factor);
		}
		return result;
	}

	// Multiplication in GF(2^8) modulo x^8 + x^4 + x^3 + x^2 + 1
	private static int gfMultiply(int x, int y) {
		int z = 0;
		for (int i = 7; i >= 0; i--) {
			z = (z << 1) ^ ((z >>> 7) * 0x11D);
			z ^= ((y >>> i) & 1) * x;
		}
		return z;
	}

	// endregion

	// region Modules

	private void setFunctionModule(int x, int y, boolean dark) {
		_modules[y][x] = dark;
		_isFunction[y][x] = true;
	}

	private void drawFunctionPatterns(int ver) {
		for (int i = 0; i < size; i++) {
			setFunctionModule(6, i, i % 2 == 0);
			setFunctionModule(i, 6, i % 2 == 0);
		}

		drawFinderPattern(3, 3);
		drawFinderPattern(size - 4, 3);
		drawFinderPattern(3, size - 4);

		int[] align = alignmentPatternPositions(ver);
		int numAlign = align.length;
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

	private void drawFinderPattern(int x, int y) {
		for (int dy = -4; dy <= 4; dy++) {
			for (int dx = -4; dx <= 4; dx++) {
				int dist = Math.max(Math.abs(dx), Math.abs(dy));
				int xx = x + dx, yy = y + dy;
				if (xx >= 0 && xx < size && yy >= 0 && yy < size)
					setFunctionModule(xx, yy, dist != 2 && dist != 4);
			}
		}
	}

	private void drawAlignmentPattern(int x, int y) {
		for (int dy = -2; dy <= 2; dy++) {
			for (int dx = -2; dx <= 2; dx++)
				setFunctionModule(x + dx, y + dy, Math.max(Math.abs(dx), Math.abs(dy)) != 1);
		}
	}

	private static int[] alignmentPatternPositions(int ver) {
		if (ver == 1)
			return new int[0];
		int numAlign = ver / 7 + 2;
		int step = (ver * 4 + numAlign * 2 + 1) / (numAlign * 2 - 2) * 2;
		int[] result = new int[numAlign];
		result[0] = 6;
		for (int i = result.length - 1, pos = ver * 4 + 17 - 7; i >= 1; i--, pos -= step)
			result[i] = pos;
		return result;
	}

	private void drawFormatBits(int mask) {
		int data = FORMAT_ECC_M << 3 | mask;
		int rem = data;
		for (int i = 0; i < 10; i++)
			rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
		int bits = (data << 10 | rem) ^ 0x5412;

		for (int i = 0; i <= 5; i++)
			setFunctionModule(8, i, bit(bits, i));
		setFunctionModule(8, 7, bit(bits, 6));
		setFunctionModule(8, 8, bit(bits, 7));
		setFunctionModule(7, 8, bit(bits, 8));
		for (int i = 9; i < 15; i++)
			setFunctionModule(14 - i, 8, bit(bits, i));

		for (int i = 0; i < 8; i++)
			setFunctionModule(size - 1 - i, 8, bit(bits, i));
		for (int i = 8; i < 15; i++)
			setFunctionModule(8, size - 15 + i, bit(bits, i));
		setFunctionModule(8, size - 8, true); // the dark module
	}

	private void drawVersion(int ver) {
		if (ver < 7)
			return;
		int rem = ver;
		for (int i = 0; i < 12; i++)
			rem = (rem << 1) ^ ((rem >>> 11) * 0x1F25);
		int bits = ver << 12 | rem;
		for (int i = 0; i < 18; i++) {
			boolean b = bit(bits, i);
			int a = size - 11 + i % 3;
			int c = i / 3;
			setFunctionModule(a, c, b);
			setFunctionModule(c, a, b);
		}
	}

	private void drawCodewords(byte[] data) {
		int i = 0;
		for (int right = size - 1; right >= 1; right -= 2) {
			if (right == 6)
				right = 5; // skip the vertical timing pattern
			for (int vert = 0; vert < size; vert++) {
				for (int j = 0; j < 2; j++) {
					int x = right - j;
					boolean upward = ((right + 1) & 2) == 0;
					int y = upward ? size - 1 - vert : vert;
					if (!_isFunction[y][x] && i < data.length * 8) {
						_modules[y][x] = bit(data[i >>> 3], 7 - (i & 7));
						i++;
					}
				}
			}
		}
	}

	private void applyMask(int mask) {
		for (int y = 0; y < size; y++) {
			for (int x = 0; x < size; x++) {
				boolean invert;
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
				if (invert && !_isFunction[y][x])
					_modules[y][x] = !_modules[y][x];
			}
		}
	}

	// endregion

	// region Mask penalty

	private int penaltyScore() {
		int result = 0;
		for (int pass = 0; pass < 2; pass++) {
			boolean rows = pass == 0;
			for (int a = 0; a < size; a++) {
				int runLen = 0;
				boolean runColor = false;
				for (int b = 0; b < size; b++) {
					boolean c = rows ? _modules[a][b] : _modules[b][a];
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
				for (int b = 0; b + 7 <= size; b++) {
					if (finderLike(rows, a, b) && (lightRun(rows, a, b - 4, b) || lightRun(rows, a, b + 7, b + 11)))
						result += 40;
				}
			}
		}

		for (int y = 0; y < size - 1; y++) {
			for (int x = 0; x < size - 1; x++) {
				boolean c = _modules[y][x];
				if (c == _modules[y][x + 1] && c == _modules[y + 1][x] && c == _modules[y + 1][x + 1])
					result += 3;
			}
		}

		int dark = 0;
		for (boolean[] row : _modules) {
			for (boolean c : row) {
				if (c)
					dark++;
			}
		}
		int total = size * size;
		int k = (Math.abs(dark * 20 - total * 10) + total - 1) / total - 1;
		result += Math.max(k, 0) * 10;
		return result;
	}

	private boolean moduleAlong(boolean rows, int a, int b) {
		return rows ? _modules[a][b] : _modules[b][a];
	}

	private boolean finderLike(boolean rows, int a, int b) {
		final boolean[] pattern = { true, false, true, true, true, false, true };
		for (int i = 0; i < 7; i++) {
			if (moduleAlong(rows, a, b + i) != pattern[i])
				return false;
		}
		return true;
	}

	// Light from start up to end; outside the code counts as light
	private boolean lightRun(boolean rows, int a, int start, int end) {
		for (int b = start; b < end; b++) {
			if (b >= 0 && b < size && moduleAlong(rows, a, b))
				return false;
		}
		return true;
	}

	// endregion

	private static boolean bit(int x, int i) {
		return ((x >>> i) & 1) != 0;
	}

	private static final class BitBuffer {
		final byte[] bytes;
		int length;

		BitBuffer(int capacityBits) {
			bytes = new byte[(capacityBits + 7) / 8];
		}

		void append(int val, int len) {
			for (int i = len - 1; i >= 0; i--, length++) {
				if (((val >>> i) & 1) != 0)
					bytes[length >>> 3] |= (byte)(0x80 >>> (length & 7));
			}
		}

		byte[] toBytes() {
			return bytes;
		}
	}
}
