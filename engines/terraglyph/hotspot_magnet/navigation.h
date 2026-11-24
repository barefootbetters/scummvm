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

#ifndef TERRAGLYPH_HOTSPOT_MAGNET_NAVIGATION_H
#define TERRAGLYPH_HOTSPOT_MAGNET_NAVIGATION_H

#include "common/array.h"
#include "common/rect.h"

#include "graphics/hotspot_renderer.h"

/**
 * Hotspot Magnet's navigation core: given the targets on screen, the current
 * selection and a direction, it picks the next target, so a D-pad can move
 * between a room's hotspots. It knows no engine: it works on the hotspots'
 * points alone, in integers, and keeps no state. It lives in the TerraGlyph
 * engine for now, in a namespace of its own, so it can move to engines/
 * later.
 */
namespace HotspotMagnet {

enum Direction {
	kDirUp,
	kDirDown,
	kDirLeft,
	kDirRight
};

/**
 * The index of the target a press selects.
 *
 * @param targets  The targets; their points must be distinct, each within
 *                 0-16383 on both axes. The type is ignored.
 * @param current  The selected target's index, or -1 for none.
 * @param from     The cursor's position, used only with no selection.
 * @param dir      The direction pressed.
 * @param repeat   Whether the press is a held direction's repeat; a repeat
 *                 is handled as a press.
 * @return current itself when the selection stays, and -1 only for an empty
 *         list: with no selection, a press always selects a target.
 *
 * A press measures from the selected target's point, or with no selection
 * from the cursor. Its candidates are the targets strictly further along the
 * direction; those within 45 degrees of it come first. The lowest
 * major^2 + 4 * minor^2 wins, ties going to the smaller major distance, then
 * the smaller y, then the smaller x. With no candidate the selection stays;
 * with no selection and no candidate, the target nearest the cursor is
 * selected. If those choices leave a target that can't be reached from every
 * other, left and right step through the targets in reading order instead.
 */
int navigate(const Common::Array<Graphics::HotspotInfo> &targets, int current, const Common::Point &from, Direction dir,
             bool repeat);

/**
 * Whether the direction choices alone, without the reading-order fallback,
 * let every target be reached from every other.
 */
bool isGeometricConnected(const Common::Array<Graphics::HotspotInfo> &targets);

/**
 * The target a press from a point would choose by direction alone, before
 * the fallback, or -1 when no target lies that way. A target at the point
 * itself is never chosen.
 */
int geometricChoice(const Common::Array<Graphics::HotspotInfo> &targets, const Common::Point &from, Direction dir);

/**
 * The targets' indices in reading order, the fallback's cycle: rows of 32
 * pixels from the top, each row left to right. A row takes every target
 * whose y is less than its first target's y + 32.
 */
void readingOrder(const Common::Array<Graphics::HotspotInfo> &targets, Common::Array<int> &order);

} // End of namespace HotspotMagnet

#endif
