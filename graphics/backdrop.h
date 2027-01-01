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

#ifndef GRAPHICS_BACKDROP_H
#define GRAPHICS_BACKDROP_H

#include "common/array.h"

namespace Graphics {

struct Surface;

/** A small picture over the backdrop. Places are in parts of the window. */
struct BackdropSprite {
	uint picture;   ///< Which of the pictures given to setBackdrop()
	float x, y;     ///< Its centre
	float size;     ///< Its width, in window heights
	float opacity;
	float top = 0.0f, bottom = 1.0f; ///< What is above or below these isn't shown
};

/**
 * A graphics backend that can show a picture behind the GUI, wherever the
 * GUI's overlay is see-through, with small pictures that move over it. They
 * move without the GUI having to draw anything again.
 *
 * It can also show still pictures in the empty space beside a running game.
 */
class BackdropHost {
public:
	virtual ~BackdropHost();

	/** The backend in use, or null if it can't show a backdrop. */
	static BackdropHost *current() { return _current; }

	/**
	 * Show a picture that fills the window, or none if it's null. The backend
	 * copies it and the sprites' pictures.
	 */
	virtual void setBackdrop(const Surface *background, const Common::Array<const Surface *> &pictures) = 0;

	virtual void setBackdropSprites(const Common::Array<BackdropSprite> &sprites) = 0;

	/**
	 * Show pictures to the left and the right of the game, where there is
	 * room, until they are set to null. Either can be left out. They are never
	 * over the game's picture, and give way to a side panel. The backend
	 * copies them. @see placeSideArt
	 */
	virtual void setSideArt(const Surface *left, const Surface *right) = 0;

protected:
	void registerBackdropHost() { _current = this; }

private:
	static BackdropHost *_current;
};

} // End of namespace Graphics

#endif
