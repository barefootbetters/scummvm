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
	if (!decoder->loadStream(file))
		return false;
	const Graphics::Surface *surface = decoder->getSurface();
	if (!surface || !surface->w || !surface->h)
		return false;
	Graphics::Surface *rgb = surface->convertTo(Graphics::PixelFormat(4, 8, 8, 8, 8, 24, 16, 8, 0), decoder->getPalette().data(), decoder->getPalette().size());
	photo.copyFrom(*rgb);
	rgb->free();
	delete rgb;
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
