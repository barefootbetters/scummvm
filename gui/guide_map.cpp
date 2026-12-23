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

#include "gui/guide_map.h"

#include "gui/guide_tips.h"

namespace GUI {

//
// The map
//

GuideMap::GuideMap(const GuideSidecar &sidecar) : _sidecar(sidecar) {
	update(nullptr, GuideProgress());
}

bool GuideMap::update(const GuideSource *source, const GuideProgress &progress) {
	const Common::String room = source ? source->getRoom() : Common::String();

	Common::Array<Area> areas;
	for (uint i = 0; i < _sidecar.mapAreas.size(); i++) {
		const GuideMapArea &shape = _sidecar.mapAreas[i];
		const bool hasLock = !shape.unlockedWhen.empty();
		Area area;
		area.locked = hasLock && !(source && matchesGuideConditions(shape.unlockedWhen, *source));
		area.visited = progress.hasVisited(shape.room);
		area.here = source && shape.room == room;
		area.opening = hasLock && !area.locked && !progress.hasOpened(shape.room);
		areas.push_back(area);
	}

	bool changed = areas.size() != _areas.size();
	for (uint i = 0; i < areas.size() && !changed; i++)
		changed = areas[i] != _areas[i];
	_areas = areas;
	return changed;
}

//
// Shapes
//

bool isInGuideShape(const Common::Array<Common::Point> &shape, const Common::Point &point) {
	bool inside = false;
	for (uint i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
		const Common::Point &a = shape[i], &b = shape[j];
		if ((a.y > point.y) != (b.y > point.y) &&
				point.x < (double)(b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)
			inside = !inside;
	}
	return inside;
}

/** The square of the distance from a point to the nearest edge. */
static double getEdgeDistance(const Common::Array<Common::Point> &shape, const Common::Point &point) {
	double nearest = 1e12;
	for (uint i = 0, j = shape.size() - 1; i < shape.size(); j = i++) {
		const double dx = shape[j].x - shape[i].x, dy = shape[j].y - shape[i].y;
		const double length = dx * dx + dy * dy;
		double along = 0;
		if (length > 0)
			along = CLIP<double>(((point.x - shape[i].x) * dx + (point.y - shape[i].y) * dy) / length, 0, 1);
		const double x = shape[i].x + along * dx - point.x, y = shape[i].y + along * dy - point.y;
		nearest = MIN(nearest, x * x + y * y);
	}
	return nearest;
}

Common::Point getGuideShapeCenter(const Common::Array<Common::Point> &shape, int &distance) {
	distance = 0;
	if (shape.empty())
		return Common::Point();

	int left = shape[0].x, right = left, top = shape[0].y, bottom = top;
	for (uint i = 1; i < shape.size(); i++) {
		left = MIN<int>(left, shape[i].x);
		right = MAX<int>(right, shape[i].x);
		top = MIN<int>(top, shape[i].y);
		bottom = MAX<int>(bottom, shape[i].y);
	}

	// Try a grid of points, and take the one nearest the middle of those
	// that are as far from the edges as each other
	const int kSteps = 24;
	const Common::Point middle((left + right) / 2, (top + bottom) / 2);
	Common::Point best = middle;
	double bestDistance = -1, bestOffset = 0;
	for (int row = 0; row <= kSteps; row++) {
		for (int column = 0; column <= kSteps; column++) {
			const Common::Point point(left + (right - left) * column / kSteps, top + (bottom - top) * row / kSteps);
			if (!isInGuideShape(shape, point))
				continue;
			const double edge = sqrt(getEdgeDistance(shape, point));
			const double offset = sqrt((double)point.sqrDist(middle));
			if (edge > bestDistance + 0.5 || (edge > bestDistance - 0.5 && offset < bestOffset)) {
				best = point;
				bestDistance = MAX(edge, bestDistance);
				bestOffset = offset;
			}
		}
	}
	if (bestDistance > 0)
		distance = (int)sqrt(getEdgeDistance(shape, best));
	return best;
}

} // End of namespace GUI
