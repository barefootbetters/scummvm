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

#include "common/algorithm.h"
#include "common/textconsole.h"
#include "common/util.h"

#include "terraglyph/hotspot_magnet.h"

namespace HotspotMagnet {

namespace {

// The largest coordinate the score fits a signed 32-bit integer for:
// major^2 + 4 * minor^2 <= 5 * 16383^2 < 2^31.
const int16 kMaxCoordinate = 16383;

// The reading-order fallback's row height: a row takes every target whose y
// is less than its first target's y + this.
const int16 kRowBand = 32;

// How far p lies along dir from o (major) and across it (minor).
void getAxes(const Common::Point &o, const Common::Point &p, Direction dir, int32 &major, int32 &minor) {
	const int32 dx = (int32)p.x - o.x;
	const int32 dy = (int32)p.y - o.y;
	switch (dir) {
	case kDirRight:
		major = dx;
		minor = ABS(dy);
		break;
	case kDirLeft:
		major = -dx;
		minor = ABS(dy);
		break;
	case kDirDown:
		major = dy;
		minor = ABS(dx);
		break;
	case kDirUp:
	default:
		major = -dy;
		minor = ABS(dx);
		break;
	}
}

void checkPoint(const Common::Point &p) {
	assert(p.x >= 0 && p.x <= kMaxCoordinate && p.y >= 0 && p.y <= kMaxCoordinate);
	(void)p;
}

// The target nearest a point: the smallest squared distance, then the
// smaller y, then the smaller x.
int nearest(const Common::Array<Graphics::HotspotInfo> &targets, const Common::Point &from) {
	int best = -1;
	int32 bestDistance = 0;
	for (uint i = 0; i < targets.size(); i++) {
		const Common::Point &p = targets[i].position;
		const int32 dx = (int32)p.x - from.x;
		const int32 dy = (int32)p.y - from.y;
		const int32 distance = dx * dx + dy * dy;
		if (best >= 0) {
			const Common::Point &b = targets[best].position;
			if (distance > bestDistance)
				continue;
			if (distance == bestDistance && (p.y > b.y || (p.y == b.y && p.x > b.x)))
				continue;
		}
		best = i;
		bestDistance = distance;
	}
	return best;
}

// Every target's choice in each direction, a stay recorded as itself:
// choices[i * 4 + dir].
void getGeometricChoices(const Common::Array<Graphics::HotspotInfo> &targets, Common::Array<int> &choices) {
	const uint n = targets.size();
	choices.resize(n * 4);
	for (uint i = 0; i < n; i++) {
		for (int dir = kDirUp; dir <= kDirRight; dir++) {
			const int choice = geometricChoice(targets, targets[i].position, (Direction)dir);
			choices[i * 4 + dir] = choice >= 0 ? choice : (int)i;
		}
	}
}

// The targets in reading order: rows of kRowBand from the top, each row left
// to right.
void getReadingOrder(const Common::Array<Graphics::HotspotInfo> &targets, Common::Array<int> &order) {
	const uint n = targets.size();
	order.resize(n);
	for (uint i = 0; i < n; i++)
		order[i] = i;
	Common::sort(order.begin(), order.end(), [&targets](int a, int b) {
		const Common::Point &p = targets[a].position;
		const Common::Point &q = targets[b].position;
		return p.y != q.y ? p.y < q.y : p.x < q.x;
	});
	// Sorted by y, each row is a run: from its first target to the first
	// target at or below the band.
	uint first = 0;
	while (first < n) {
		const int32 limit = (int32)targets[order[first]].position.y + kRowBand;
		uint end = first + 1;
		while (end < n && targets[order[end]].position.y < limit)
			end++;
		Common::sort(order.begin() + first, order.begin() + end, [&targets](int a, int b) {
			const Common::Point &p = targets[a].position;
			const Common::Point &q = targets[b].position;
			return p.x != q.x ? p.x < q.x : p.y < q.y;
		});
		first = end;
	}
}

} // End of anonymous namespace

int geometricChoice(const Common::Array<Graphics::HotspotInfo> &targets, const Common::Point &from, Direction dir) {
	checkPoint(from);
	int best = -1;
	int bestTier = 0;
	int32 bestScore = 0;
	int32 bestMajor = 0;
	for (uint i = 0; i < targets.size(); i++) {
		const Common::Point &p = targets[i].position;
		checkPoint(p);
		int32 major, minor;
		getAxes(from, p, dir, major, minor);
		if (major <= 0)
			continue;
		// Tier 1 lies within 45 degrees of the direction, the boundary
		// included; tier 2 is everything else that lies that way.
		const int tier = minor <= major ? 1 : 2;
		const int32 score = major * major + 4 * minor * minor;
		if (best >= 0) {
			const Common::Point &b = targets[best].position;
			if (tier != bestTier) {
				if (tier > bestTier)
					continue;
			} else if (score != bestScore) {
				if (score > bestScore)
					continue;
			} else if (major != bestMajor) {
				if (major > bestMajor)
					continue;
			} else if (p.y != b.y) {
				if (p.y > b.y)
					continue;
			} else if (p.x > b.x) {
				continue;
			}
		}
		best = i;
		bestTier = tier;
		bestScore = score;
		bestMajor = major;
	}
	return best;
}

bool isGeometricConnected(const Common::Array<Graphics::HotspotInfo> &targets) {
	const uint n = targets.size();
	if (n <= 1)
		return true;
	Common::Array<int> choices;
	getGeometricChoices(targets, choices);

	// Forward: every target reached from the first by its choices.
	Common::Array<bool> seen(n, false);
	Common::Array<int> stack;
	seen[0] = true;
	stack.push_back(0);
	uint count = 1;
	while (!stack.empty()) {
		const int u = stack.back();
		stack.pop_back();
		for (int dir = kDirUp; dir <= kDirRight; dir++) {
			const int v = choices[u * 4 + dir];
			if (!seen[v]) {
				seen[v] = true;
				stack.push_back(v);
				count++;
			}
		}
	}
	if (count != n)
		return false;

	// Backward: every target that reaches the first, by repeated passes.
	Common::Array<bool> reaches(n, false);
	reaches[0] = true;
	count = 1;
	bool grew = true;
	while (grew) {
		grew = false;
		for (uint u = 0; u < n; u++) {
			if (reaches[u])
				continue;
			for (int dir = kDirUp; dir <= kDirRight; dir++) {
				if (reaches[choices[u * 4 + dir]]) {
					reaches[u] = true;
					count++;
					grew = true;
					break;
				}
			}
		}
	}
	return count == n;
}

int navigate(const Common::Array<Graphics::HotspotInfo> &targets, int current, const Common::Point &from, Direction dir,
             bool repeat) {
	// A repeat is handled exactly as a press.
	(void)repeat;
	const int n = targets.size();
	if (n == 0)
		return -1;

	// No selection: direction alone from the cursor, or the nearest target.
	// This holds even while the reading-order fallback is in force.
	if (current < 0 || current >= n) {
		const int choice = geometricChoice(targets, from, dir);
		return choice >= 0 ? choice : nearest(targets, from);
	}

	// Left and right step through reading order, wrapping, when direction
	// alone would leave a target unreachable.
	if ((dir == kDirLeft || dir == kDirRight) && !isGeometricConnected(targets)) {
		Common::Array<int> order;
		getReadingOrder(targets, order);
		int at = 0;
		while (order[at] != current)
			at++;
		const int step = dir == kDirRight ? 1 : n - 1;
		return order[(at + step) % n];
	}

	const int choice = geometricChoice(targets, targets[current].position, dir);
	return choice >= 0 ? choice : current;
}

} // End of namespace HotspotMagnet
