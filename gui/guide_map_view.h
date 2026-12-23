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

#ifndef GUI_GUIDE_MAP_VIEW_H
#define GUI_GUIDE_MAP_VIEW_H

#include "common/array.h"
#include "common/ptr.h"
#include "common/ustr.h"
#include "graphics/managed_surface.h"

#include "gui/guide_map.h"
#include "gui/guide_sidecar.h"

namespace Graphics {
class Font;
}

namespace GUI {

/** Draws a guide's map, and takes the locks off it. */
class GuideMapView {
public:
	struct Area {
		Common::Array<Common::Point> shape;
		/** Empty until the player has been there */
		Common::U32String name;
		GuideMap::Area state;
	};

	GuideMapView() : _start(0) {}

	/** The map's size, in the units of its shapes. */
	void setMap(const Common::Point &size, const Common::Array<Area> &areas);

	const Common::Array<Area> &getAreas() const { return _areas; }

	/** The area the player is in, or -1. */
	int getHere() const;

	/** The room the map takes up at a width, with its shape kept. */
	Common::Point getFit(int width, int height) const;

	/**
	 * Draw all of the map.
	 *
	 * @param selected The area to mark, or -1
	 * @param scale    From design pixels to the surface's
	 */
	void draw(Graphics::ManagedSurface &surface, const Common::Rect &rect, const GuideTheme &theme,
		const Graphics::Font &font, int selected, float scale);

	/** Whether there is a lock to take off. */
	bool isOpening() const { return !_locks.empty(); }

	/**
	 * Draw the next moment of the locks coming off, on the surface that
	 * draw() was last given.
	 *
	 * @return Whether they are gone now
	 */
	bool animate(Graphics::ManagedSurface &surface, const GuideTheme &theme);

	/** Begin again the next time that the map is in view. */
	void stop() { _start = 0; }

private:
	/** A lock that comes off, and what is behind it */
	struct Lock {
		Common::Point center;
		int size;
		Common::Rect rect;
		Graphics::ManagedSurface behind;
	};

	Common::Point _size;
	Common::Array<Area> _areas;
	Common::Array<Common::SharedPtr<Lock> > _locks;
	uint32 _start;
};

} // End of namespace GUI

#endif
