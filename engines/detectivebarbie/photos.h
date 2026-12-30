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
#ifndef DETECTIVEBARBIE_PHOTOS_H
#define DETECTIVEBARBIE_PHOTOS_H

#include "common/rect.h"
#include "common/str.h"
#include "graphics/managed_surface.h"

namespace DetectiveBarbie {

/** Where the player's own pictures go. Each is a saved file, and every game shares them. */
enum PhotoFrame {
	kPhotoBadge = 0,          ///< Also behind the study's curtain
	kPhotoLanding = 1,        ///< The first of three frames
	kPhotoPostcard = 4,       ///< The first of three postcards
	kPhotoFrames = 7
};

namespace Photos {

/** False if there's no picture. */
bool load(PhotoFrame frame, Graphics::ManagedSurface &photo);
bool save(PhotoFrame frame, const Graphics::ManagedSurface &photo);

/** Loads a picture file (.bmp, .jpg or .png), whatever its name. */
bool read(Common::SeekableReadStream &file, Graphics::ManagedSurface &photo);
/** As .bmp. */
bool write(Common::WriteStream &file, const Graphics::ManagedSurface &photo);
/** Makes it as big as fits in some size. */
void shrink(Graphics::ManagedSurface &photo, int w, int h);

/** Puts a picture as big as fits in the middle of an area, on a color. The color is 0xRRGGBB. */
void paste(const Graphics::ManagedSurface &photo, Graphics::Surface &to, const Common::Rect &area, uint32 color);
/** The same without filling the rest of the area. */
void pasteOver(const Graphics::ManagedSurface &photo, Graphics::Surface &to, const Common::Rect &area);

} // End of namespace Photos

} // End of namespace DetectiveBarbie

#endif
