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

#include "graphics/side_art.h"

#include "common/util.h"

namespace Graphics {

/** In a narrower space, in parts of the window's height, a picture is only a sliver. */
static const int kNarrowestPart = 12;

SideArtPlace placeSideArt(int windowWidth, int windowHeight, const Common::Rect &game, int shakeX,
                          int pictureWidth, int pictureHeight, bool rightSide) {
	SideArtPlace place;
	const int space = rightSide ? windowWidth - game.right : game.left;
	if (game.isEmpty() || pictureWidth <= 0 || pictureHeight <= 0 || space < MAX(windowHeight / kNarrowestPart, 1))
		return place;

	const float scale = MAX(windowHeight / (float)pictureHeight, space / (float)pictureWidth);
	const float width = pictureWidth * scale, height = pictureHeight * scale;
	const float left = rightSide ? game.right : game.left - width;
	const float top = (windowHeight - height) / 2;

	int from = rightSide ? game.right : 0, to = rightSide ? windowWidth : game.left;
	if (rightSide)
		from = CLIP(from + shakeX, from, to);
	else
		to = CLIP(to + shakeX, from, to);
	if (from >= to)
		return place;

	place.screen = Common::Rect(from, 0, to, windowHeight);
	place.left = (from - left) / width;
	place.right = (to - left) / width;
	place.top = -top / height;
	place.bottom = (windowHeight - top) / height;
	return place;
}

} // End of namespace Graphics
