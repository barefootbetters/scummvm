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

#include "gui/guide_drawing.h"

#include "common/system.h"
#include "graphics/font.h"

#include "gui/ThemeEngine.h"
#include "gui/gui-manager.h"

namespace GUI {

/** How long a bubble takes to pop up. */
static const uint32 kPopTime = 200;

/** Measurements in design pixels */
static const int kBubblePadding = 14;
static const int kBubbleTail = 18;

static const Graphics::Font *getFont(int size) {
	return g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, size);
}

uint32 toGuidePixel(const Graphics::ManagedSurface &surface, const GuideTheme::Color &color) {
	return surface.format.ARGBToColor(255, color.r, color.g, color.b);
}

void drawGuideTickBox(Graphics::ManagedSurface &surface, const Common::Rect &rect, bool ticked, const GuideTheme &theme) {
	const int arc = MAX(1, rect.width() / 6), line = MAX(1, rect.width() / 12), thick = MAX(2, rect.width() / 7);
	const uint32 color = toGuidePixel(surface, theme.heading), panel = toGuidePixel(surface, theme.panel);
	surface.drawRoundRect(rect, arc, color, true);
	if (!ticked) {
		Common::Rect inside(rect);
		inside.grow(-line);
		surface.drawRoundRect(inside, arc, panel, true);
		return;
	}
	const int x = rect.left - thick / 2, y = rect.top - thick / 2, size = rect.width();
	surface.drawThickLine(x + size * 22 / 100, y + size * 52 / 100, x + size * 43 / 100, y + size * 74 / 100, thick, thick, panel);
	surface.drawThickLine(x + size * 43 / 100, y + size * 74 / 100, x + size * 80 / 100, y + size * 28 / 100, thick, thick, panel);
}

void drawGuideMedal(Graphics::ManagedSurface &surface, const Common::Rect &rect, bool earned, const GuideTheme &theme) {
	const int size = rect.width(), radius = size * 38 / 100, line = MAX(1, size / 11);
	const Common::Point center(rect.left + size / 2, rect.bottom - radius - 1);
	const uint32 gold = toGuidePixel(surface, theme.heading), panel = toGuidePixel(surface, theme.panel);

	// The ribbon's two ends
	for (int side = -1; side <= 1; side += 2) {
		const int x[] = { center.x + side * size * 38 / 100, center.x + side * size * 12 / 100, center.x - side * size * 6 / 100, center.x + side * size * 14 / 100 };
		const int y[] = { rect.top, rect.top, center.y, center.y };
		surface.drawPolygonScan(x, y, 4, rect, toGuidePixel(surface, earned ? theme.focus : theme.border));
	}
	surface.drawEllipse(center.x - radius, center.y - radius, center.x + radius, center.y + radius, gold, true);
	const int inside = radius - line;
	if (inside > 0)
		surface.drawEllipse(center.x - inside, center.y - inside, center.x + inside, center.y + inside, panel, true);
	const int middle = radius - 2 * line;
	if (earned && middle > 0)
		surface.drawEllipse(center.x - middle, center.y - middle, center.x + middle, center.y + middle, gold, true);
}

void drawGuideStopwatch(Graphics::ManagedSurface &surface, const Common::Rect &rect, const Common::U32String &time, const GuideTheme &theme, int fontSize) {
	const Graphics::Font *font = getFont(fontSize);
	const uint32 gold = toGuidePixel(surface, theme.heading), panel = toGuidePixel(surface, theme.panel);
	const int line = MAX(1, rect.height() / 20);

	surface.fillRect(rect, panel);
	surface.drawRoundRect(rect, rect.height() / 2, gold, true);
	Common::Rect inside(rect);
	inside.grow(-line);
	surface.drawRoundRect(inside, inside.height() / 2, panel, true);

	// The watch, and the time as wide as 0s make it, so that it stays put
	const int radius = rect.height() * 27 / 100, gap = radius;
	Common::U32String widest;
	for (uint i = 0; i < time.size(); i++)
		widest += time[i] == ':' ? ':' : '0';
	const int width = 2 * radius + gap + font->getStringWidth(widest);
	const int left = rect.left + (rect.width() - width) / 2;
	const Common::Point center(left + radius, rect.top + rect.height() * 54 / 100);
	const int thick = MAX(1, radius / 4);
	surface.fillRect(Common::Rect(center.x - thick, center.y - radius - 2 * thick, center.x + thick + 1, center.y - radius + 1), gold);
	surface.drawEllipse(center.x - radius, center.y - radius, center.x + radius, center.y + radius, gold, true);
	surface.drawEllipse(center.x - radius + thick, center.y - radius + thick, center.x + radius - thick, center.y + radius - thick, panel, true);
	surface.drawThickLine(center.x, center.y, center.x + radius / 2, center.y - radius / 2, thick, thick, gold);
	font->drawString(&surface, time, left + 2 * radius + gap, rect.top + (rect.height() - font->getFontHeight()) / 2, rect.right - left - 2 * radius - gap,
		toGuidePixel(surface, theme.text));
}

void GuideBubble::show(const Common::U32String &heading, const Common::U32String &text) {
	_heading = heading;
	_text = text;
	_shown = true;
	_textDrawn = false;
	_start = 0;
}

void GuideBubble::hide() {
	_shown = false;
	_behind.free();
}

int GuideBubble::getHeight(int width, int most, float scale, int fontSize) {
	_scale = scale;
	_fontSize = fontSize;
	const Graphics::Font *font = getFont(fontSize);
	const int padding = (int)(kBubblePadding * scale), extra = 2 * padding + (int)(kBubbleTail * scale);

	_lines.clear();
	font->wordWrapText(_heading, width - 2 * padding, _lines);
	_headingLines = _lines.size();
	Common::Array<Common::U32String> lines;
	font->wordWrapText(_text, width - 2 * padding, lines);
	_lines.push_back(lines);

	const uint fit = MAX(0, most - extra) / font->getFontHeight();
	if (_lines.size() > fit) {
		_lines.resize(fit);
		if (fit)
			_lines[fit - 1] += Common::U32String("...");
	}
	return extra + _lines.size() * font->getFontHeight();
}

void GuideBubble::draw(Graphics::ManagedSurface &surface, const Common::Rect &rect, const GuideTheme &theme) {
	_rect = rect;
	_rect.clip(Common::Rect(surface.w, surface.h));
	if (!_shown || _rect.isEmpty())
		return;
	_behind.create(_rect.width(), _rect.height(), surface.format);
	_behind.simpleBlitFrom(surface, _rect, Common::Point(0, 0));
	drawNow(surface, theme);
}

bool GuideBubble::animate(Graphics::ManagedSurface &surface, const GuideTheme &theme) {
	if (!_shown || _textDrawn || _rect.isEmpty())
		return false;
	surface.simpleBlitFrom(_behind, Common::Rect(_behind.w, _behind.h), Common::Point(_rect.left, _rect.top));
	drawNow(surface, theme);
	return true;
}

void GuideBubble::drawNow(Graphics::ManagedSurface &surface, const GuideTheme &theme) {
	const uint32 now = g_system->getMillis(true);
	if (!_start)
		_start = now ? now : 1;
	const float left = 1.0f - MIN(1.0f, (now - _start) / (float)kPopTime);
	const float part = 1.0f - 0.8f * left * left;

	// It grows out of the tip of its tail
	const int padding = (int)(kBubblePadding * _scale), tail = (int)(kBubbleTail * _scale);
	const Common::Point tip(_rect.left + 2 * padding, _rect.bottom - 1);
	const Common::Rect body(tip.x - (int)((tip.x - _rect.left) * part), tip.y - (int)((_rect.height() - 1) * part),
		tip.x + (int)((_rect.right - tip.x) * part), tip.y - (int)(tail * part));
	const uint32 color = toGuidePixel(surface, theme.heading);
	surface.drawRoundRect(body, (int)(padding * part), color, true);
	const int x[] = { tip.x, tip.x + (int)(2 * tail * part), tip.x + (int)(tail * part) };
	const int y[] = { tip.y, body.bottom - 1, body.bottom - 1 };
	surface.drawPolygonScan(x, y, 3, _rect, color);

	_textDrawn = part >= 1.0f;
	if (!_textDrawn)
		return;
	// The heading's color stands out from the panel's, by the theme's check
	const Graphics::Font *font = getFont(_fontSize);
	for (uint i = 0; i < _lines.size(); i++) {
		font->drawString(&surface, _lines[i], _rect.left + padding, _rect.top + padding + i * font->getFontHeight(), _rect.width() - 2 * padding,
			toGuidePixel(surface, theme.panel), i < _headingLines ? Graphics::kTextAlignCenter : Graphics::kTextAlignLeft);
	}
}

} // End of namespace GUI
