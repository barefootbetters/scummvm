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

#ifndef GUI_QRCODE_H
#define GUI_QRCODE_H

#include "common/array.h"
#include "common/str.h"

namespace Graphics {
struct PixelFormat;
struct Surface;
}

namespace GUI {

/**
 * A QR code for a short text, such as a web address, so a phone can scan it
 * off the screen. Byte mode, error correction level M, versions 1 to 10 (up
 * to 213 bytes), with the mask chosen by the standard's penalty rules. The
 * same encoder as the Android backend's QrCode.java, in C++.
 */
class QrCode {
public:
	/** Encodes text; isValid() is false if it's too long for version 10 */
	explicit QrCode(const Common::String &text);

	bool isValid() const { return _size > 0; }
	/** Modules on a side, without the quiet zone */
	int size() const { return _size; }
	/** Whether the module at (x, y) is dark; outside the code is light */
	bool isDark(int x, int y) const;

	/**
	 * Draws the code, black on white with a quiet zone of border modules,
	 * as large as fits in a side x side square of the given format. The
	 * caller frees the surface. Returns nullptr for an invalid code.
	 */
	Graphics::Surface *render(int side, int border, const Graphics::PixelFormat &format) const;

private:
	int _size;
	Common::Array<bool> _modules;    // [y * size + x], true is dark
	Common::Array<bool> _isFunction;

	bool module(int x, int y) const { return _modules[y * _size + x]; }
	void setFunctionModule(int x, int y, bool dark);

	void drawFunctionPatterns(int ver);
	void drawFinderPattern(int x, int y);
	void drawAlignmentPattern(int x, int y);
	void drawFormatBits(int mask);
	void drawVersion(int ver);
	void drawCodewords(const Common::Array<byte> &data);
	void applyMask(int mask);
	int penaltyScore() const;
	bool moduleAlong(bool rows, int a, int b) const;
	bool finderLike(bool rows, int a, int b) const;
	bool lightRun(bool rows, int a, int start, int end) const;
};

} // End of namespace GUI

#endif
