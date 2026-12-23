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

#include "gui/guide_map_view.h"

#include "common/system.h"
#include "graphics/font.h"

namespace GUI {

/** How long a lock stays before it opens, and then takes to go. */
static const uint32 kLockWait = 500;
static const uint32 kLockTime = 900;

static uint32 toPixel(const Graphics::ManagedSurface &surface, const GuideTheme::Color &color) {
	return surface.format.ARGBToColor(255, color.r, color.g, color.b);
}

/** A color between two others. */
static GuideTheme::Color mix(const GuideTheme::Color &a, const GuideTheme::Color &b, int percent) {
	GuideTheme::Color color;
	color.r = a.r + (b.r - a.r) * percent / 100;
	color.g = a.g + (b.g - a.g) * percent / 100;
	color.b = a.b + (b.b - a.b) * percent / 100;
	return color;
}

static void drawOval(Graphics::ManagedSurface &surface, int x, int y, int radiusX, int radiusY, uint32 color) {
	surface.drawEllipse(x - radiusX, y - radiusY, x + radiusX, y + radiusY, color, true);
}

/**
 * A padlock.
 *
 * @param opened How far the bow is out of it, from 0 to 1
 */
static void drawLock(Graphics::ManagedSurface &surface, const Common::Point &center, int size, float opened, uint32 color, uint32 background) {
	if (size < 6)
		return;
	const int bodyWidth = size * 7 / 8, bodyHeight = size * 9 / 16;
	const Common::Rect body(Common::Point(center.x - bodyWidth / 2, center.y + size / 2 - bodyHeight), bodyWidth, bodyHeight);

	const int radius = bodyWidth * 3 / 8, thick = MAX(1, size / 9);
	const int bowTop = body.top - (size - bodyHeight) - (int)(opened * size / 4);
	const int bowY = bowTop + radius;
	drawOval(surface, center.x, bowY, radius, radius, color);
	surface.fillRect(Common::Rect(center.x - radius, bowY, center.x + radius + 1, body.top + 1), color);
	drawOval(surface, center.x, bowY, radius - thick, radius - thick, background);
	surface.fillRect(Common::Rect(center.x - radius + thick, bowY, center.x + radius - thick + 1, body.top + 1), background);
	if (opened > 0) {
		// One end is out
		surface.fillRect(Common::Rect(center.x + radius - thick, body.top - (int)(opened * size / 4), center.x + radius + 1, body.top + 1), background);
	}

	surface.drawRoundRect(body, MAX(1, size / 10), color, true);
	const int hole = MAX(1, size / 12);
	drawOval(surface, center.x, body.top + bodyHeight * 2 / 5, hole, hole, background);
	surface.fillRect(Common::Rect(center.x - hole / 2, body.top + bodyHeight * 2 / 5, center.x + hole / 2 + 1, body.top + bodyHeight * 3 / 4), background);
}

/** A pin whose point is at the bottom. */
static void drawPin(Graphics::ManagedSurface &surface, const Common::Point &center, int size, uint32 color, uint32 outline) {
	for (int pass = 0; pass < 2; pass++) {
		const int extra = pass == 0 ? MAX(1, size / 12) : 0;
		const int radius = size * 5 / 16 + extra;
		const int y = center.y - size / 2 + size * 5 / 16;
		const int tip = center.y + size / 2 + extra;
		const int polyX[] = { center.x - radius, center.x + radius, center.x };
		const int polyY[] = { y + radius / 4, y + radius / 4, tip };
		drawOval(surface, center.x, y, radius, radius, pass == 0 ? outline : color);
		surface.drawPolygonScan(polyX, polyY, 3, Common::Rect(center.x - radius, y, center.x + radius + 1, tip + 1), pass == 0 ? outline : color);
	}
	drawOval(surface, center.x, center.y - size / 2 + size * 5 / 16, size / 8, size / 8, outline);
}

static void drawOutline(Graphics::ManagedSurface &surface, const Common::Array<Common::Point> &shape, int thick, uint32 color) {
	for (uint i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
		surface.drawThickLine(shape[j].x - thick / 2, shape[j].y - thick / 2, shape[i].x - thick / 2, shape[i].y - thick / 2,
			thick, thick, color);
	}
}

/** Break a name into lines that fit in a shape around its center. */
static bool fitName(const Graphics::Font &font, const Common::U32String &name, const Common::Array<Common::Point> &shape,
		const Common::Point &center, int above, Common::Array<Common::U32String> &lines) {
	int left = center.x, right = center.x;
	for (uint i = 0; i < shape.size(); i++) {
		left = MIN<int>(left, shape[i].x);
		right = MAX<int>(right, shape[i].x);
	}
	const int margin = font.getFontHeight() / 4;
	const int most = 2 * MIN(center.x - left, right - center.x) - 2 * margin;
	if (most <= 0)
		return false;

	lines.clear();
	const int width = font.wordWrapText(name, most, lines);
	if (lines.empty() || lines.size() > 3 || width > most)
		return false;

	// A word that was too long is cut in two, which is no way to show a name
	Common::U32String joined;
	for (uint i = 0; i < lines.size(); i++) {
		lines[i].trim();
		joined += (i > 0 ? Common::U32String(" ") : Common::U32String()) + lines[i];
	}
	if (joined != name)
		return false;

	const int height = above + lines.size() * font.getFontHeight();
	for (int corner = 0; corner < 8; corner++) {
		static const int kX[] = { -1, 0, 1, -1, 1, -1, 0, 1 }, kY[] = { -1, -1, -1, 0, 0, 1, 1, 1 };
		if (!isInGuideShape(shape, Common::Point(center.x + kX[corner] * (width / 2 + margin), center.y + kY[corner] * height / 2)))
			return false;
	}
	return true;
}

void GuideMapView::setMap(const Common::Point &size, const Common::Array<Area> &areas) {
	_size = size;
	_areas = areas;
	_locks.clear();
	_start = 0;
}

int GuideMapView::getHere() const {
	for (uint i = 0; i < _areas.size(); i++) {
		if (_areas[i].state.here)
			return i;
	}
	return -1;
}

Common::Point GuideMapView::getFit(int width, int height) const {
	if (_size.x <= 0 || _size.y <= 0 || width <= 0 || height <= 0)
		return Common::Point();
	if ((int64)width * _size.y <= (int64)height * _size.x)
		return Common::Point(width, MAX(1, width * _size.y / _size.x));
	return Common::Point(MAX(1, height * _size.x / _size.y), height);
}

void GuideMapView::draw(Graphics::ManagedSurface &surface, const Common::Rect &rect, const GuideTheme &theme,
		const Graphics::Font &font, int selected, float scale) {
	_locks.clear();
	if (rect.isEmpty() || _size.x <= 0 || _size.y <= 0)
		return;

	const int thin = MAX(1, (int)(2 * scale)), thick = MAX(2, (int)(6 * scale));
	Common::Array<Common::Array<Common::Point> > shapes;
	for (uint i = 0; i < _areas.size(); i++) {
		Common::Array<Common::Point> shape;
		for (uint j = 0; j < _areas[i].shape.size(); j++) {
			// Within the edges by the outline, which would be cut in half there
			const int x = _areas[i].shape[j].x * (rect.width() - thick) / _size.x;
			const int y = _areas[i].shape[j].y * (rect.height() - thick) / _size.y;
			shape.push_back(Common::Point(rect.left + thick / 2 + x, rect.top + thick / 2 + y));
		}
		shapes.push_back(shape);
	}

	// The areas. A closed one is fainter, but there to see
	const uint32 border = toPixel(surface, theme.border);
	Common::Array<uint32> fills;
	for (uint i = 0; i < shapes.size(); i++) {
		const GuideMap::Area &state = _areas[i].state;
		const bool closed = state.locked || state.opening;
		const GuideTheme::Color fill = mix(theme.panel, theme.tab, closed ? 40 : state.visited ? 100 : 70);
		fills.push_back(toPixel(surface, fill));

		Common::Array<int> x, y;
		for (uint j = 0; j < shapes[i].size(); j++) {
			x.push_back(shapes[i][j].x);
			y.push_back(shapes[i][j].y);
		}
		surface.drawPolygonScan(x.data(), y.data(), x.size(), rect, fills[i]);
	}
	for (uint i = 0; i < shapes.size(); i++)
		drawOutline(surface, shapes[i], thin, border);
	if (selected >= 0 && selected < (int)shapes.size())
		drawOutline(surface, shapes[selected], thick, toPixel(surface, theme.focus));

	// The symbols and names
	const uint32 symbol = toPixel(surface, theme.heading), dark = toPixel(surface, theme.panel);
	for (uint i = 0; i < shapes.size(); i++) {
		const GuideMap::Area &state = _areas[i].state;
		const bool closed = state.locked || state.opening;
		int distance;
		const Common::Point center = getGuideShapeCenter(shapes[i], distance);
		const int size = CLIP<int>(distance * 5 / 4, (int)(18 * scale), (int)(48 * scale));
		const bool hasSymbol = state.here || closed;

		const int space = hasSymbol ? size + (int)(4 * scale) : 0;
		Common::Array<Common::U32String> lines;
		const bool named = !_areas[i].name.empty() && fitName(font, _areas[i].name, shapes[i], center, space, lines);
		const int height = space + (named ? (int)lines.size() * font.getFontHeight() : 0);
		int y = center.y - height / 2;

		const Common::Point symbolCenter(center.x, named ? y + size / 2 : center.y);
		if (named) {
			y += space;
			for (uint j = 0; j < lines.size(); j++, y += font.getFontHeight())
				font.drawString(&surface, lines[j], rect.left, y, 2 * (center.x - rect.left), toPixel(surface, theme.tabText), Graphics::kTextAlignCenter);
		}

		if (state.here) {
			// Whoever is there isn't kept out by a lock
			drawPin(surface, symbolCenter, size, symbol, dark);
		} else if (state.locked) {
			drawLock(surface, symbolCenter, size, 0, symbol, fills[i]);
		} else if (state.opening) {
			Common::SharedPtr<Lock> lock(new Lock());
			lock->center = symbolCenter;
			lock->size = size;
			lock->rect = Common::Rect(symbolCenter.x - size, symbolCenter.y - size, symbolCenter.x + size + 1, symbolCenter.y + size + 1);
			lock->rect.clip(Common::Rect(surface.w, surface.h));
			lock->behind.create(lock->rect.width(), lock->rect.height(), surface.format);
			lock->behind.simpleBlitFrom(surface, lock->rect, Common::Point(0, 0));
			_locks.push_back(lock);
			drawLock(surface, symbolCenter, size, 0, symbol, fills[i]);
		}
	}
}

bool GuideMapView::animate(Graphics::ManagedSurface &surface, const GuideTheme &theme) {
	const uint32 now = g_system->getMillis(true);
	if (!_start)
		_start = now ? now : 1;
	const uint32 time = now - _start;
	const float part = time <= kLockWait ? 0.0f : MIN(1.0f, (time - kLockWait) / (float)kLockTime);

	// The bow comes out, and then the lock shrinks away
	const float opened = MIN(1.0f, part / 0.35f);
	const float left = part <= 0.5f ? 1.0f : 1.0f - (part - 0.5f) / 0.5f;
	for (uint i = 0; i < _locks.size(); i++) {
		const Lock &lock = *_locks[i];
		surface.simpleBlitFrom(lock.behind, Common::Rect(lock.behind.w, lock.behind.h), Common::Point(lock.rect.left, lock.rect.top));
		const uint32 background = lock.behind.getPixel(lock.behind.w / 2, lock.behind.h / 2);
		drawLock(surface, lock.center, (int)(lock.size * left), opened, toPixel(surface, theme.heading), background);
	}
	return part >= 1.0f;
}

} // End of namespace GUI
