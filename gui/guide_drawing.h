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

#ifndef GUI_GUIDE_DRAWING_H
#define GUI_GUIDE_DRAWING_H

#include "common/array.h"
#include "common/rect.h"
#include "common/ustr.h"
#include "graphics/managed_surface.h"

#include "gui/guide_sidecar.h"

namespace GUI {

uint32 toGuidePixel(const Graphics::ManagedSurface &surface, const GuideTheme::Color &color);

/** A box to tick, for an object to find. */
void drawGuideTickBox(Graphics::ManagedSurface &surface, const Common::Rect &rect, bool ticked, const GuideTheme &theme);

/** A medal on a ribbon, or only its outline until it is earned. */
void drawGuideMedal(Graphics::ManagedSurface &surface, const Common::Rect &rect, bool earned, const GuideTheme &theme);

/** Speed Play's stopwatch with its time, on a plate of its own. */
void drawGuideStopwatch(Graphics::ManagedSurface &surface, const Common::Rect &rect, const Common::U32String &time, const GuideTheme &theme, int fontSize);

/** A speech bubble that pops up in the panel. */
class GuideBubble {
public:
	GuideBubble() : _shown(false), _textDrawn(false), _start(0), _headingLines(0), _fontSize(0), _scale(1) {}

	void show(const Common::U32String &heading, const Common::U32String &text);
	void hide();
	bool isShown() const { return _shown; }

	/** How tall it is at a width, but never more than @p most. */
	int getHeight(int width, int most, float scale, int fontSize);

	/** Draw it as it is now, with getHeight() called for the same width. */
	void draw(Graphics::ManagedSurface &surface, const Common::Rect &rect, const GuideTheme &theme);

	/**
	 * Draw the next moment of it popping up, on the surface that draw() was
	 * last given.
	 *
	 * @return Whether anything changed
	 */
	bool animate(Graphics::ManagedSurface &surface, const GuideTheme &theme);

private:
	void drawNow(Graphics::ManagedSurface &surface, const GuideTheme &theme);

	Common::U32String _heading;
	Common::U32String _text;
	bool _shown;
	bool _textDrawn;
	uint32 _start;

	Common::Array<Common::U32String> _lines;
	uint _headingLines;
	int _fontSize;
	float _scale;
	Common::Rect _rect;
	Graphics::ManagedSurface _behind;
};

} // End of namespace GUI

#endif
