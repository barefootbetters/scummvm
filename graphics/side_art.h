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

#ifndef GRAPHICS_SIDE_ART_H
#define GRAPHICS_SIDE_ART_H

#include "common/rect.h"

namespace Graphics {

/** Where a picture beside a game goes, and which part of it shows. */
struct SideArtPlace {
	Common::Rect screen;            ///< In window pixels; empty if there is no room
	float left, top, right, bottom; ///< The part of the picture, from 0 to 1

	SideArtPlace() : left(0), top(0), right(1), bottom(1) {}
};

/**
 * Fit a picture into the empty space on one side of a game's picture.
 *
 * It keeps its shape and is as tall as the window, or larger if the space is
 * wider than that. The edge next to the game always shows; what doesn't fit
 * goes past the window's edge. It is never over the game, which can move for
 * a moment when it shakes the screen: the art stays where it is.
 *
 * @param game     the game's picture in the window, without the shake
 * @param shakeX   how far the game's picture has moved to the right
 * @param rightSide  whether it goes to the right of the game
 */
SideArtPlace placeSideArt(int windowWidth, int windowHeight, const Common::Rect &game, int shakeX,
                          int pictureWidth, int pictureHeight, bool rightSide);

} // End of namespace Graphics

#endif
