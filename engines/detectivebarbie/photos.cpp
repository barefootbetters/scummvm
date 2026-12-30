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

#include "common/config-manager.h"
#include "common/savefile.h"
#include "common/system.h"
#include "image/bmp.h"
#include "image/jpeg.h"
#include "image/png.h"
#include "detectivebarbie/photos.h"

namespace DetectiveBarbie {

static Common::String fileName(PhotoFrame frame) {
	return Common::String::format("%s-photo%d.bmp", ConfMan.getActiveDomainName().c_str(), frame);
}

// Which way up a camera held the picture, 1 to 8, as its Exif part says. Phones store pictures sideways.
static int findOrientation(Common::SeekableReadStream &file) {
	enum { kStartOfScan = 0xda, kExif = 0xe1, kOrientation = 0x112 };
	int found = 1;
	file.seek(2);
	while (!file.eos() && !file.err()) {
		if (file.readByte() != 0xff)
			break;
		const byte marker = file.readByte();
		const int size = file.readUint16BE();
		const int64 start = file.pos();
		if (marker == kStartOfScan || size < 2)
			break;
		if (marker == kExif && size > 16 && file.readUint32BE() == MKTAG('E', 'x', 'i', 'f')) {
			file.skip(2);
			const int64 base = file.pos();
			const bool big = file.readUint16BE() == MKTAG16('M', 'M');
			file.skip(2);
			const uint32 directory = big ? file.readUint32BE() : file.readUint32LE();
			if (directory >= (uint32)size)
				break;
			file.seek(base + directory);
			for (int left = big ? file.readUint16BE() : file.readUint16LE(); left > 0 && !file.eos(); left--) {
				const uint16 tag = big ? file.readUint16BE() : file.readUint16LE();
				file.skip(6);
				const uint16 value = big ? file.readUint16BE() : file.readUint16LE();
				file.skip(2);
				if (tag == kOrientation && value >= 1 && value <= 8)
					found = value;
			}
			break;
		}
		file.seek(start + size - 2);
	}
	file.clearErr();
	file.seek(0);
	return found;
}

static void turnUpright(Graphics::ManagedSurface &photo, int orientation) {
	const bool swap = orientation >= 5;
	const bool flipX = orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8;
	const bool flipY = orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7;
	Graphics::ManagedSurface turned(swap ? photo.h : photo.w, swap ? photo.w : photo.h, photo.format);
	for (int y = 0; y < turned.h; y++) {
		uint32 *to = (uint32 *)turned.getBasePtr(0, y);
		for (int x = 0; x < turned.w; x++) {
			const int fromX = swap ? y : x, fromY = swap ? x : y;
			*to++ = *(const uint32 *)photo.getBasePtr(flipX ? photo.w - 1 - fromX : fromX, flipY ? photo.h - 1 - fromY : fromY);
		}
	}
	photo.copyFrom(turned);
}

bool Photos::read(Common::SeekableReadStream &file, Graphics::ManagedSurface &photo) {
	Image::BitmapDecoder bmp;
	Image::PNGDecoder png;
	Image::JPEGDecoder jpeg;
	const uint16 kind = file.readUint16BE();
	file.seek(0);
	Image::ImageDecoder *decoder;
	if (kind == MKTAG16('B', 'M'))
		decoder = &bmp;
	else if (kind == MKTAG16(0x89, 'P'))
		decoder = &png;
	else if (kind == 0xffd8)
		decoder = &jpeg;
	else
		return false;
	const int orientation = decoder == &jpeg ? findOrientation(file) : 1;
	if (!decoder->loadStream(file))
		return false;
	const Graphics::Surface *surface = decoder->getSurface();
	if (!surface || !surface->w || !surface->h)
		return false;
	Graphics::Surface *rgb = surface->convertTo(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), decoder->getPalette().data(), decoder->getPalette().size());
	photo.copyFrom(*rgb);
	rgb->free();
	delete rgb;
	if (orientation > 1)
		turnUpright(photo, orientation);
	return true;
}

bool Photos::load(PhotoFrame frame, Graphics::ManagedSurface &photo) {
	Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(fileName(frame)));
	return file && read(*file, photo);
}

bool Photos::write(Common::WriteStream &file, const Graphics::ManagedSurface &photo) {
	return Image::writeBMP(file, photo.rawSurface());
}

bool Photos::save(PhotoFrame frame, const Graphics::ManagedSurface &photo) {
	Common::ScopedPtr<Common::OutSaveFile> file(g_system->getSavefileManager()->openForSaving(fileName(frame), false));
	if (!file || !write(*file, photo))
		return false;
	file->finalize();
	return !file->err();
}

void Photos::shrink(Graphics::ManagedSurface &photo, int w, int h) {
	if (photo.w <= w && photo.h <= h)
		return;
	const double scale = MIN((double)w / photo.w, (double)h / photo.h);
	Graphics::Surface *small = photo.rawSurface().scale(MAX<int>(1, photo.w * scale), MAX<int>(1, photo.h * scale), true);
	photo.copyFrom(*small);
	small->free();
	delete small;
}

void Photos::pasteOver(const Graphics::ManagedSurface &photo, Graphics::Surface &to, const Common::Rect &area) {
	const double scale = MIN((double)area.width() / photo.w, (double)area.height() / photo.h);
	const int w = CLIP<int>(ceil(photo.w * scale), 1, area.width()), h = CLIP<int>(ceil(photo.h * scale), 1, area.height());
	Graphics::Surface *small = photo.rawSurface().scale(w, h, true);
	const int left = area.left + (area.width() - w) / 2, top = area.top + (area.height() - h) / 2;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (left + x < 0 || top + y < 0 || left + x >= to.w || top + y >= to.h)
				continue;
			byte r, g, b;
			small->format.colorToRGB(small->getPixel(x, y), r, g, b);
			to.setPixel(left + x, top + y, to.format.RGBToColor(r, g, b));
		}
	}
	small->free();
	delete small;
}

void Photos::paste(const Graphics::ManagedSurface &photo, Graphics::Surface &to, const Common::Rect &area, uint32 color) {
	to.fillRect(area, to.format.RGBToColor(color >> 16, color >> 8, color));
	pasteOver(photo, to, area);
}

} // End of namespace DetectiveBarbie
