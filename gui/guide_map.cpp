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

#include "common/algorithm.h"
#include "common/formats/json.h"

#include "gui/guide_tips.h"

namespace GUI {

//
// Progress
//

bool GuideProgress::add(Set &set, const Common::String &id) {
	if (set.contains(id))
		return false;
	set[id] = true;
	return true;
}

Common::String GuideProgress::write() const {
	const Set *const sets[] = { &_visited, &_opened };
	const char *const keys[] = { "visited", "opened" };

	Common::JSONObject root;
	root["format"] = new Common::JSONValue((long long int)1);
	for (uint i = 0; i < ARRAYSIZE(sets); i++) {
		Common::Array<Common::String> ids;
		for (Set::const_iterator it = sets[i]->begin(); it != sets[i]->end(); ++it)
			ids.push_back(it->_key);
		Common::sort(ids.begin(), ids.end());

		Common::JSONArray list;
		for (uint j = 0; j < ids.size(); j++)
			list.push_back(new Common::JSONValue(ids[j]));
		root[keys[i]] = new Common::JSONValue(list);
	}

	const Common::JSONValue value(root);
	return Common::JSON::stringify(&value);
}

bool GuideProgress::parse(const Common::String &json) {
	Common::JSONValue *root = Common::JSON::parse(json);
	bool good = root && root->isObject() && root->hasChild("format") &&
		root->child("format")->isIntegerNumber() && root->child("format")->asIntegerNumber() == 1;

	Set sets[2];
	const char *const keys[] = { "visited", "opened" };
	for (uint i = 0; i < ARRAYSIZE(keys) && good; i++) {
		if (!root->hasChild(keys[i]))
			continue;
		if (!root->child(keys[i])->isArray()) {
			good = false;
			break;
		}
		const Common::JSONArray &list = root->child(keys[i])->asArray();
		for (uint j = 0; j < list.size() && good; j++) {
			good = list[j]->isString();
			if (good)
				add(sets[i], list[j]->asString());
		}
	}
	delete root;

	if (good) {
		_visited = sets[0];
		_opened = sets[1];
	}
	return good;
}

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
