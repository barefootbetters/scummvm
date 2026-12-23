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

#include "graphics/guided_layout.h"

#include "common/util.h"

namespace Graphics {

// The design, on a 1920x1080 screen. The margins are 5% on every side.
static const int kDesignWidth = 1920;
static const int kDesignHeight = 1080;
static const int kMarginX = 96;
static const int kGameSlotWidth = 1280;
static const int kGap = 32;
static const int kPanelWidth = 416;
static const int kPanelHeight = 960;

static int roundToInt(double value) {
	return value < 0 ? -(int)(0.5 - value) : (int)(value + 0.5);
}

static Common::Rect roundRect(double left, double top, double width, double height) {
	return Common::Rect(roundToInt(left), roundToInt(top), roundToInt(left + width), roundToInt(top + height));
}

/** Fit a shape into an area as large as it goes, in the middle of it. */
static Common::Rect fitInto(double aspect, double left, double top, double width, double height) {
	double fitWidth = width;
	double fitHeight = width / aspect;
	if (fitHeight > height) {
		fitHeight = height;
		fitWidth = height * aspect;
	}
	return roundRect(left + (width - fitWidth) / 2, top + (height - fitHeight) / 2, fitWidth, fitHeight);
}

GuidedLayout computeGuidedLayout(int gameWidth, int gameHeight, bool correctAspect,
                                 int outputWidth, int outputHeight, GuidedViewMode mode) {
	GuidedLayout layout;
	if (gameWidth <= 0 || gameHeight <= 0 || outputWidth <= 0 || outputHeight <= 0)
		return layout;

	const double aspect = correctAspect ? 4.0 / 3.0 : (double)gameWidth / gameHeight;

	if (mode == kGuidedViewGuided) {
		const double scale = MIN((double)outputWidth / kDesignWidth, (double)outputHeight / kDesignHeight);
		const double left = (outputWidth - kDesignWidth * scale) / 2 + kMarginX * scale;
		const double top = (outputHeight - kPanelHeight * scale) / 2;

		// The game's slot is as tall as the panel, so that a game with a 4:3
		// picture lines up with it at the top and the bottom
		layout.game = fitInto(aspect, left, top, kGameSlotWidth * scale, kPanelHeight * scale);
		layout.panel = roundRect(left + (kGameSlotWidth + kGap) * scale, top, kPanelWidth * scale, kPanelHeight * scale);
	} else {
		layout.game = fitInto(aspect, 0, 0, outputWidth, outputHeight);
	}

	layout.wholeScale = layout.game.width() >= gameWidth && layout.game.height() >= gameHeight &&
		layout.game.width() % gameWidth == 0 && layout.game.height() % gameHeight == 0;
	return layout;
}

Common::Rect interpolateRect(const Common::Rect &from, const Common::Rect &to, float position) {
	if (position <= 0.0f)
		return from;
	if (position >= 1.0f)
		return to;

	return Common::Rect(
		roundToInt(from.left + (to.left - from.left) * (double)position),
		roundToInt(from.top + (to.top - from.top) * (double)position),
		roundToInt(from.right + (to.right - from.right) * (double)position),
		roundToInt(from.bottom + (to.bottom - from.bottom) * (double)position));
}

} // End of namespace Graphics
