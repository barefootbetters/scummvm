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

// Hotspot Magnet's TerraGlyph provider (WP-107; its plan's 4.3-4.6 and 5.5):
// the targets in the room now, each with a point that hit-tests to it, one
// target per interaction, and the target a press or OK starts from. Nothing
// here moves the cursor or clicks.

#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

// Gen 1 draws the room's top-left 640x480 at the screen's origin (4.5).
const Common::Rect kScreen(640, 480);
// The point search's grid (4.5).
const int kGridStep = 4;

bool isUsed(const Common::Array<Common::Point> &used, const Common::Point &p) {
	for (uint i = 0; i < used.size(); i++) {
		if (used[i] == p)
			return true;
	}
	return false;
}

int findTarget(const Common::Array<MagnetTarget> &ids, MagnetTarget::Source source, int index) {
	for (uint i = 0; i < ids.size(); i++) {
		if (ids[i].source == source && ids[i].index == index)
			return i;
	}
	return -1;
}

} // End of anonymous namespace

bool TerraglyphEngine::findMagnetPoint(int sprite, const Common::Array<Common::Point> &used, Common::Point &point) {
	Room &room = *_currentRoom;
	const uint32 step = room.getStep(sprite);
	// A cached point is checked again with one hit test (4.5): the sprite may
	// have moved by its offset, or something may stand in front of it now.
	MagnetPoint cached;
	if (_magnetPoints.tryGetVal(sprite, cached) && cached.step == step && kScreen.contains(cached.point) &&
	    !isUsed(used, cached.point) && room.hitTest(cached.point.x, cached.point.y) == sprite) {
		point = cached.point;
		return true;
	}
	_magnetPoints.erase(sprite);
	const Common::Rect box = room.getHitBox(sprite);
	if (box.isEmpty() || !box.intersects(kScreen))
		return false;
	// The box's centre, then 4 px rings outward from it, each ring row by row.
	const int cx = (box.left + box.right) / 2;
	const int cy = (box.top + box.bottom) / 2;
	const int reach = MAX(MAX(cx - box.left, box.right - 1 - cx), MAX(cy - box.top, box.bottom - 1 - cy));
	for (int k = 0; k * kGridStep <= reach; k++) {
		for (int dy = -k; dy <= k; dy++) {
			// Inside the ring, a row has only its two ends.
			const int dxStep = (k == 0 || dy == -k || dy == k) ? 1 : 2 * k;
			for (int dx = -k; dx <= k; dx += dxStep) {
				const Common::Point p(cx + dx * kGridStep, cy + dy * kGridStep);
				if (!box.contains(p) || !kScreen.contains(p) || isUsed(used, p))
					continue;
				if (room.hitTest(p.x, p.y) == sprite) {
					MagnetPoint found;
					found.step = step;
					found.point = p;
					_magnetPoints[sprite] = found;
					point = p;
					return true;
				}
			}
		}
	}
	return false;
}

void TerraglyphEngine::buildMagnetTargets(Common::Array<Graphics::HotspotInfo> &targets, Common::Array<MagnetTarget> &ids,
                                          Common::Array<MagnetTarget> *unpointed) {
	targets.clear();
	ids.clear();
	if (unpointed)
		unpointed->clear();
	if (!_currentRoom || !_script || !_inventory)
		return;
	// 4.6 rule 4: only while handleMouse() would take a click.
	if (_script->isBusy() || _inventory->isInputBlocked() || (_roomClass && _roomClass->isBusy()))
		return;

	Room &room = *_currentRoom;
	const bool arrow = _inventory->isDefaultCursor();
	const Common::Array<uint> &order = room.getDrawOrder();
	// The points taken so far: a later target never takes one (H22).
	Common::Array<Common::Point> used;
	// The room sprites the room's own pass took as targets, pointed or not.
	Common::HashMap<int, bool> seen;

	struct Adder {
		Common::Array<Graphics::HotspotInfo> &targets;
		Common::Array<MagnetTarget> &ids;
		Common::Array<Common::Point> &used;
		void add(MagnetTarget::Source source, int index, const Common::Point &p, const Common::String &label,
		         Graphics::HotspotType type) {
			MagnetTarget id;
			id.source = source;
			id.index = index;
			ids.push_back(id);
			targets.push_back(Graphics::HotspotInfo(p, Common::U32String(label), type));
			used.push_back(p);
		}
	} adder = { targets, ids, used };

	// The room's sprites, front to back (4.6 rules 1-3, 5), the toolbar's
	// apart.
	for (uint i = 0; i < order.size(); i++) {
		const int s = order[i];
		if (_inventory->getToolbarIndex(s) >= 0)
			continue;
		if (room.isHidden(s) || room.isDetached(s) || room.getHitType(s) == 0)
			continue;
		const bool exit = !room.getDestination(s).empty();
		if (!exit && !room.isClickable(s) && !room.isRequiresObject(s) && !room.isInventoryObject(s))
			continue;
		// With an item in hand, exits and clickables answer nothing (E34). A
		// class that takes such a sprite's click with any cursor may still
		// list it as its own, below.
		if (!arrow && (exit || room.isClickable(s)))
			continue;
		seen[s] = true;
		Common::Point p;
		if (findMagnetPoint(s, used, p)) {
			adder.add(MagnetTarget::kRoom, s, p, room.getLabel(s), exit ? Graphics::kHotspotExit : Graphics::kHotspotObject);
		} else if (unpointed && room.getHitBox(s).intersects(kScreen)) {
			MagnetTarget id;
			id.source = MagnetTarget::kRoom;
			id.index = s;
			unpointed->push_back(id);
		}
	}

	// The room class's own targets, in its order (H11, H13). One on a sprite
	// the room's pass took is that sprite's target already (H22).
	if (_roomClass) {
		Common::Array<RoomClass::NavTarget> nav;
		_roomClass->addNavTargets(nav);
		for (uint i = 0; i < nav.size(); i++) {
			const int s = nav[i].sprite;
			if (!_roomClass->isNavTargetValid(i) || (s >= 0 && seen.contains(s)))
				continue;
			if (s >= 0 && (room.isHidden(s) || room.isDetached(s) || room.getHitType(s) == 0))
				continue;
			Common::Point p = nav[i].point;
			bool pointed = kScreen.contains(p) && !isUsed(used, p) && (s < 0 || room.hitTest(p.x, p.y) == s);
			if (!pointed && s >= 0)
				pointed = findMagnetPoint(s, used, p);
			if (pointed) {
				adder.add(MagnetTarget::kRoomClass, i, p, nav[i].label, Graphics::kHotspotObject);
			} else if (unpointed) {
				MagnetTarget id;
				id.source = MagnetTarget::kRoomClass;
				id.index = i;
				unpointed->push_back(id);
			}
		}
	}

	// The toolbar, front to back: the sprites that click one index are one
	// target (H22), the front one that has a point.
	bool done[Inventory::kToolbarIndexes] = {};
	int missed[Inventory::kToolbarIndexes];
	for (int t = 0; t < Inventory::kToolbarIndexes; t++)
		missed[t] = -1;
	for (uint i = 0; i < order.size(); i++) {
		const int s = order[i];
		const int t = _inventory->getToolbarIndex(s);
		if (t < 0 || t >= Inventory::kToolbarIndexes || done[t])
			continue;
		if (room.isHidden(s) || room.isDetached(s) || room.getHitType(s) == 0)
			continue;
		Common::Point p;
		if (findMagnetPoint(s, used, p)) {
			adder.add(MagnetTarget::kRoom, s, p, room.getLabel(s), Graphics::kHotspotObject);
			done[t] = true;
		} else if (missed[t] < 0 && room.getHitBox(s).intersects(kScreen)) {
			missed[t] = s;
		}
	}
	for (int t = 0; unpointed && t < Inventory::kToolbarIndexes; t++) {
		if (!done[t] && missed[t] >= 0) {
			MagnetTarget id;
			id.source = MagnetTarget::kRoom;
			id.index = missed[t];
			unpointed->push_back(id);
		}
	}
}

void TerraglyphEngine::listTargets(Common::Array<Graphics::HotspotInfo> &targets, Common::Array<MagnetTarget> &ids) {
	buildMagnetTargets(targets, ids, nullptr);
}

void TerraglyphEngine::getHotspotPositions(Common::Array<Graphics::HotspotInfo> &hotspots) {
	Common::Array<MagnetTarget> ids;
	listTargets(hotspots, ids);
	// What the show-all display now shows; hotspotDirty() compares with it.
	_magnetSignature = getMagnetSignature(true);
}

uint32 TerraglyphEngine::getMagnetSignature(bool withEntries) const {
	// FNV-1a over what the list depends on: the room entered, the click gate,
	// the cursor, and each sprite's visibility, hit type, step and place.
	uint32 h = 2166136261u;
	const uint32 values[] = {
		withEntries ? _magnetRoomEntries : 0,
		(uint32)(_script && _script->isBusy()),
		(uint32)(_inventory && _inventory->isInputBlocked()),
		(uint32)(_roomClass && _roomClass->isBusy()),
		(uint32)(_inventory && _inventory->isDefaultCursor())
	};
	for (uint i = 0; i < ARRAYSIZE(values); i++)
		h = (h ^ values[i]) * 16777619u;
	if (!_currentRoom)
		return h;
	const Room &room = *_currentRoom;
	for (uint s = 0; s < room.getSpriteCount(); s++) {
		const uint32 sprite[] = {
			(uint32)room.isHidden(s) | (uint32)room.isDetached(s) << 1 | (uint32)room.getHitType(s) << 2,
			room.getStep(s),
			(uint32)room.getX(s),
			(uint32)room.getY(s)
		};
		for (uint i = 0; i < ARRAYSIZE(sprite); i++)
			h = (h ^ sprite[i]) * 16777619u;
	}
	return h;
}

bool TerraglyphEngine::hotspotDirty() const {
	// A read changes nothing, so any number of callers see the same answer
	// until the display lists again.
	return getMagnetSignature(true) != _magnetSignature;
}

int TerraglyphEngine::targetAt(const Common::Array<MagnetTarget> &ids, const Common::Point &p) {
	if (!_currentRoom || !_inventory)
		return -1;
	// The sprite hitTest() gives, or a toolbar sprite that clicks its index.
	const int s = _currentRoom->hitTest(p.x, p.y);
	if (s >= 0) {
		const int toolbar = _inventory->getToolbarIndex(s);
		for (uint i = 0; i < ids.size(); i++) {
			if (ids[i].source == MagnetTarget::kRoom &&
			    (ids[i].index == s || (toolbar >= 0 && _inventory->getToolbarIndex(ids[i].index) == toolbar)))
				return i;
		}
	}
	// Else a room class's target.
	if (_roomClass) {
		const int c = _roomClass->navTargetAt(p);
		if (c >= 0)
			return findTarget(ids, MagnetTarget::kRoomClass, c);
	}
	return -1;
}

int TerraglyphEngine::magnetCurrent(const Common::Array<Graphics::HotspotInfo> &targets, const Common::Array<MagnetTarget> &ids,
                                    const MagnetTarget *selection, const Common::Point &cursor, const Common::Point &warp,
                                    bool &dropped) {
	dropped = false;
	if (selection) {
		// The selection holds while it's listed, its point is still where the
		// cursor was put, and the cursor is still there (H17).
		const int i = findTarget(ids, selection->source, selection->index);
		if (i >= 0 && targets[i].position == warp && ABS(cursor.x - warp.x) <= kMagnetPointSlack &&
		    ABS(cursor.y - warp.y) <= kMagnetPointSlack)
			return i;
		dropped = true;
	}
	// Hovering counts as selected.
	return targetAt(ids, cursor);
}

} // End of namespace Terraglyph
