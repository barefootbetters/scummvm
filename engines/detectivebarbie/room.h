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

#ifndef DETECTIVEBARBIE_ROOM_H
#define DETECTIVEBARBIE_ROOM_H

#include "common/list.h"
#include "graphics/surface.h"
#include "detectivebarbie/formats.h"

namespace DetectiveBarbie {

enum {
	kScreenWidth = 640,
	kScreenHeight = 480
};

/** A box that stops characters, from corner to corner. */
struct SolidBox {
	int x1, x2, y1, y2, z1, z2;

	bool operator==(const SolidBox &b) const {
		return x1 == b.x1 && x2 == b.x2 && y1 == b.y1 && y2 == b.y2 && z1 == b.z1 && z2 == b.z2;
	}
};

/** The space a character takes up. Distances are at scale 256. */
struct Body {
	int scale, width, height, depth, dx, dy, dz;
};

/** Where to draw a sprite, and how. */
struct Blit {
	int x = 0, y = 0;             ///< The middle of the sprite on screen
	int scale = 256;
	int depth = 0;                ///< The room hides it where the depth map is nearer than this
	bool useDepth = false;
	bool mirror = false;
	int alpha = 255;
	const uint16 *palette = nullptr;
	const byte *mask = nullptr;   ///< How solid each pixel is. It's laid out like the frame
	bool inGlass = false;         ///< Only inside the magnifying glass
};

/** The scrolling picture, its depth, and what's solid in it. */
class Room {
public:
	/**
	 * near and far are the depth-map values at the front and at depthRange, and
	 * fullSizeDepth is the depth where things are drawn at their own scale.
	 */
	void load(const char *name, int near, int far, int depthRange, int fullSizeDepth);
	/** A room that's one screen. Places in it are places on the screen, and nothing in the picture hides anything. */
	void loadFlat(const char *name);
	bool isFlat() const { return _flat; }
	void setCamera(double zoomDepth, int minWidth, int minHeight);
	void lookAt(int x, int y, int z);
	/** Moves the view somewhere else in a number of frames, until release(). */
	void aim(int x, int y, int w, int h, int frames);
	void release() { _aimed = false; }
	const Common::Rect &view() const { return _view; }
	int viewWidth() const { return _view.width(); }
	int viewHeight() const { return _view.height(); }
	/** Puts a picture over the middle of a place in the room's own. */
	void paste(const byte *pixels, int x, int y, int w, int h);

	int width() const { return _depth.width; }
	int height() const { return _depth.height; }
	Graphics::Surface &picture() { return _picture; }

	void addBox(const SolidBox &box);
	void removeBox(const SolidBox &box);
	/** Whether a body fits at a place. */
	bool isFree(const Body &body, int x, int y, int z) const;
	/** How far the body can fall, up to limit, or -1 if it's stuck there. */
	int roomBelow(const Body &body, int x, int y, int z, int limit) const;
	int roomAbove(const Body &body, int x, int y, int z, int limit) const;

	/** Turns a place in the room into a place on the screen, with its depth and scale. */
	void project(int &x, int &y, int &z, int &scale) const;
	Common::Point toRoom(int x, int y) const;
	int depthAt(int z) const { return (int)(z * _slope + _near); }
	int sizeAt(int scale, int z) const;
	/** Room distance for a distance on the screen. */
	int across(int pixels) const { return (_stepX * pixels) / 65536; }
	int down(int pixels) const { return (_stepY * pixels) / 65536; }
	/** How far a character walks in a frame: pixels at full size, in the distance. */
	double walkSpeed(int scale, int z, int pixels) const;
	/** How deep one step of the depth map is. */
	int depthStep() const { return _depthStep; }

	void drawBackground(Graphics::Surface &screen) const;
	void drawSprite(Graphics::Surface &screen, const byte *frame, const Blit &blit) const;
	void drawShadow(Graphics::Surface &screen, const byte *shape, int x, int y, int scale, int stretch, int angle) const;

	/** Draws the room twice as large inside a circle. Sprites with inGlass set go in it. */
	void drawGlass(Graphics::Surface &screen, int x, int y, int radius);
	/** The same with a finished picture of the screen, for rooms that are one screen. */
	static void magnify(Graphics::Surface &screen, const Graphics::Surface &from, int x, int y, int radius);

private:
	struct Extent {
		int x1, x2, y1, y2, z1, z2;
	};
	static Extent extent(const Body &body, int scale, int x, int y, int z);
	int perspective(int scale, int z) const;
	template<typename F>
	bool forBoxes(const Extent &e, int yTo, F hit) const;

	Graphics::Surface _picture;
	Bytes _pixels;
	PixelMap _depth, _shadowMap;
	SolidCells _cells;
	Common::List<SolidBox> _boxes;

	bool _flat = false;
	int _near = 0, _depthRange = 1, _fullSizeDepth = 1, _depthStep = 1;
	double _slope = 0, _zoomDepth = 1. / 3;
	int _minWidth = 600, _minHeight = 450;
	Common::Rect _view, _aim;
	bool _aimed = false;
	int _aimFrames = 0;
	void setView(const Common::Rect &view);
	int _stepX = 65536, _stepY = 65536; ///< Room distance for a screen pixel, times 65536
	int _startX = 0, _startY = 0;
	int pictureX(int x) const { return (_startX + _stepX * x) >> 16; }
	int pictureY(int y) const { return (_startY + _stepY * y) >> 16; }
	/** Where a screen pixel is in the depth and shadow maps, or a pixel in the magnifying glass. */
	int mapX(int x, bool inGlass) const;
	int mapY(int y, bool inGlass) const;
	int _glassX = 0, _glassY = 0, _glassRadius = 0;
};

} // End of namespace DetectiveBarbie

#endif
