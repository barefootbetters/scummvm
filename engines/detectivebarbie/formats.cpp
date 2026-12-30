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
#include "common/file.h"
#include "common/memstream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "graphics/pixelformat.h"
#include "detectivebarbie/formats.h"

namespace DetectiveBarbie {

void loadFile(const Common::Path &name, Bytes &out) {
	Common::File f;
	if (!f.open(name))
		error("Can't open %s", name.toString().c_str());
	out.resize(f.size());
	if (f.read(&out[0], out.size()) != out.size())
		error("Can't read %s", name.toString().c_str());
}

void loadUnpacked(const Common::Path &name, Bytes &out) {
	Bytes in;
	loadFile(name, in);
	if (in.size() < 10 || READ_BE_UINT32(&in[0]) != MKTAG('D', 'I', 'F', '1')) {
		out = in;
		return;
	}

	const uint32 kWindow = 65535;
	const uint32 room = READ_LE_UINT16(&in[4]) * READ_LE_UINT16(&in[6]) + 65536;
	out.clear();
	out.reserve(room);
	uint32 pos = 8;
	for (;;) {
		if (pos + 3 >= in.size() && !(pos + 1 < in.size() && !in[pos] && !in[pos + 1]))
			error("%s ends too soon", name.toString().c_str());
		uint n = in[pos++];
		if (n == 0) {
			n = in[pos++];
			if (n == 0)
				break;
			out.resize(out.size() + n);
		} else if (n < 3) {
			while (n--)
				out.push_back(in[pos++]);
		} else {
			uint32 src = (out.size() > kWindow ? out.size() - kWindow : 0) + READ_LE_UINT16(&in[pos]);
			pos += 2;
			if (src >= out.size())
				error("%s is damaged", name.toString().c_str());
			while (n--) {
				const byte b = out[src++];
				out.push_back(b);
			}
		}
	}
}

Common::SeekableReadStream *unpackWpk(const Bytes &data) {
	if (data.size() < 68)
		return nullptr;
	const uint32 head = READ_LE_UINT32(&data[16]);
	if (head < 8 || 24 + head > data.size() || READ_BE_UINT32(&data[20]) != MKTAG('R', 'I', 'F', 'F'))
		return nullptr;
	uint32 size = READ_LE_UINT32(&data[16 + head]);
	size += size & 1;
	const uint32 start = 24 + head;
	const uint32 end = 2 * MIN<uint32>(READ_LE_UINT32(&data[20 + head]), data.size() - start);

	byte *wav = (byte *)malloc(head + size);
	memcpy(wav, &data[20], head);
	byte *out = wav + head;
	uint32 done = 0, pos = 0;
	int value = 0x80;
	auto nibble = [&]() -> int {
		if (pos >= end)
			return 0;
		const byte b = data[start + pos / 2];
		return (pos++ & 1) ? b & 15 : b >> 4;
	};

	// The game writes one silent sample before the recording
	if (size)
		out[done++] = value;
	while (pos < end && done < size) {
		int n = nibble();
		if (n != 15) {
			value = CLIP<int>(value + (int8)data[n], 0, 255);
			out[done++] = value;
			continue;
		}
		n = nibble() << 4;
		n |= nibble();
		if (n != 255) {
			value = n;
			out[done++] = value;
			continue;
		}
		n = nibble() << 4;
		n |= nibble();
		while (n-- && done < size)
			out[done++] = value;
	}
	memset(out + done, 0x80, size - done);
	return new Common::MemoryReadStream(wav, head + size, DisposeAfterUse::YES);
}

void PixelMap::load(const Common::Path &name) {
	Bytes in;
	loadFile(name, in);
	if (in.size() < 8 || READ_BE_UINT32(&in[0]) != MKTAG('G', 'S', 'C', '0'))
		error("%s isn't a depth map", name.toString().c_str());
	width = READ_LE_UINT16(&in[4]);
	height = READ_LE_UINT16(&in[6]);
	pixels.resize(width * height);
	for (int y = 0; y < height; y++) {
		uint32 pos = READ_LE_UINT32(&in[8 + 4 * y]);
		int x = 0;
		while (pos < in.size() && in[pos]) {
			int n = in[pos++];
			if (n == 255) {
				n = READ_LE_UINT16(&in[pos]);
				pos += 2;
			}
			n = MIN(n, width - x);
			memset(&pixels[y * width + x], in[pos++], n);
			x += n;
		}
	}
}

void SolidCells::load(const Common::Path &name) {
	loadFile(name, data);
	if (data.size() < 40 || READ_BE_UINT32(&data[0]) != MKTAG('B', 'B', 'W', '0'))
		error("%s isn't a room's solid objects", name.toString().c_str());
	nx = READ_LE_UINT32(&data[28]);
	ny = READ_LE_UINT32(&data[32]);
	nz = READ_LE_UINT32(&data[36]);
}

void LipSync::load(const Common::Path &name) {
	Bytes in;
	loadFile(name, in);
	const uint count = READ_LE_UINT16(&in[0]);
	msPerStep = READ_LE_UINT16(&in[2]);
	if (in.size() != count + 4 || !msPerStep)
		error("%s isn't lip sync", name.toString().c_str());
	open.assign(in.begin() + 4, in.end());
}

SpriteFile::~SpriteFile() {
	for (auto &p : _palettes)
		delete[] p._value;
}

void SpriteFile::load(const Common::Path &name) {
	loadUnpacked(name, _data);
	_base = READ_LE_UINT32(&_data[0]);
	const Graphics::PixelFormat format = g_system->getScreenFormat();
	const int count = ((int)_base - 0x10c) / 4;
	for (int i = 0; i < count; i++) {
		if (command(i) == 1) {
			i++; // The next entry is where to jump to
			continue;
		}
		if (command(i) >= 1 && command(i) <= 4)
			continue;
		const uint32 at = _base + command(i);
		if (at + 12 > _data.size() || !isPalette(i) || _palettes.contains(at))
			continue;
		uint16 *colors = new uint16[256]();
		const uint32 n = MIN<uint32>(256, READ_LE_UINT32(&_data[at + 8]));
		for (uint32 k = 0; k < n; k++) {
			const byte *c = &_data[at + 12 + 4 * k];
			colors[k] = format.RGBToColor(c[0], c[1], c[2]);
		}
		_palettes[at] = colors;
	}
}

bool SpriteFile::isPalette(int pos) const {
	return !memcmp(block(pos), "DIS", 3);
}

bool SpriteFile::isMask(int pos) const {
	return command(pos) != 4 && !isPalette(pos) && block(pos)[3] == 'A';
}

int SpriteFile::next(int pos) const {
	int p = pos;
	if (command(p) == 4)
		p++;
	p++;
	switch (command(p)) {
	case 1:
		return command(p + 1);
	case 2: // No file on the disc uses it
	case 3:
		return pos;
	default:
		return p;
	}
}

void loadPicture(const Common::Path &name, int width, int height, Bytes &out) {
	loadUnpacked(name, out);
	if (out.size() < (uint)width * height * 2)
		error("%s is too small", name.toString().c_str());
	const Graphics::PixelFormat disc(2, 5, 6, 5, 0, 11, 5, 0, 0);
	const Graphics::PixelFormat screen = g_system->getScreenFormat();
	uint16 *p = (uint16 *)&out[0];
	for (int i = 0; i < width * height; i++) {
		byte r, g, b;
		disc.colorToRGB(READ_LE_UINT16(p + i), r, g, b);
		p[i] = screen.RGBToColor(r, g, b);
	}
}

void loadPicture(const Common::Path &name, const Common::Path &palette, int width, int height, Bytes &out) {
	Bytes in, colors;
	loadUnpacked(name, in);
	loadFile(palette, colors);
	const uint count = colors.size() < 12 ? 0 : MIN<uint32>(READ_LE_UINT32(&colors[8]), (colors.size() - 12) / 4);
	if (in.size() < (uint)width * height || !count)
		error("%s is too small", name.toString().c_str());
	const Graphics::PixelFormat screen = g_system->getScreenFormat();
	out.resize(width * height * 2);
	uint16 *p = (uint16 *)&out[0];
	for (int i = 0; i < width * height; i++) {
		const byte *c = &colors[12 + 4 * (in[i] < count ? in[i] : 0)];
		p[i] = screen.RGBToColor(c[0], c[1], c[2]);
	}
}

int LipSync::mouth(uint32 start, uint32 now) const {
	if (!start || open.empty() || !msPerStep)
		return -1;
	const uint32 at = (now - start) / msPerStep;
	if (at < 1 || at >= open.size())
		return -1;
	return MIN(open[at] * 5 / 100, 4);
}

} // End of namespace DetectiveBarbie
