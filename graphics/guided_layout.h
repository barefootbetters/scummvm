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

#ifndef GRAPHICS_GUIDED_LAYOUT_H
#define GRAPHICS_GUIDED_LAYOUT_H

#include "common/rect.h"

namespace Graphics {

/** How a game shares the screen with the side panel. */
enum GuidedViewMode {
	/** The game alone, as large as it fits */
	kGuidedViewImmersive,
	/** The game on the left and the panel on the right */
	kGuidedViewGuided
};

struct GuidedLayout {
	/** Where the game goes, in output pixels */
	Common::Rect game;

	/** Where the panel goes, in output pixels. Empty in Immersive Play */
	Common::Rect panel;

	/** Whether one game pixel is a whole number of output pixels, both ways */
	bool wholeScale;

	GuidedLayout() : wholeScale(false) {}
};

/**
 * Work out where the game and the side panel go on the screen.
 *
 * This is the only place that knows the measurements. They are given for a
 * 1920x1080 screen and scaled to the output; on an output of another shape,
 * they keep their own shape and sit in the middle. Each edge is rounded to
 * the nearest pixel.
 *
 * @param gameWidth     The game's width in its own pixels
 * @param gameHeight    The game's height in its own pixels
 * @param correctAspect Whether the game's pixels are taller than they are
 *                      wide, so that its picture is 4:3 whatever its size
 * @param outputWidth   The width of the TV output or window
 * @param outputHeight  The height of the TV output or window
 * @param mode          The view
 * @return The layout. Its rectangles are empty if a size isn't positive.
 */
GuidedLayout computeGuidedLayout(int gameWidth, int gameHeight, bool correctAspect,
                                 int outputWidth, int outputHeight, GuidedViewMode mode);

/**
 * A rectangle part of the way from one to another, for the slide between
 * the views. 0 gives the first and 1 the second, both exactly.
 */
Common::Rect interpolateRect(const Common::Rect &from, const Common::Rect &to, float position);

} // End of namespace Graphics

#endif
