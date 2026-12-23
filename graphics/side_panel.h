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

#ifndef GRAPHICS_SIDE_PANEL_H
#define GRAPHICS_SIDE_PANEL_H

#include "common/rect.h"

namespace Graphics {

struct Surface;

/**
 * A graphics backend that can put a panel beside a running game.
 *
 * The game keeps its own size and its own mouse coordinates, and keeps
 * running. The backend only moves its picture, and slides the panel in
 * next to it. @see Graphics::computeGuidedLayout
 *
 * Nothing is drawn or moved until setSidePanelOpen() is called.
 */
class SidePanelHost {
public:
	virtual ~SidePanelHost();

	/** The backend in use, or null if it can't show a side panel. */
	static SidePanelHost *current() { return _current; }

	/**
	 * Where the panel goes once it is open, in window pixels. Its size is
	 * the size to draw it at. Empty if the window can't take a panel.
	 */
	virtual Common::Rect getSidePanelRect() const = 0;

	/** Show or hide the panel, sliding if @p animate is set. */
	virtual void setSidePanelOpen(bool open, bool animate) = 0;

	/** Set what the panel shows. The backend copies the picture. */
	virtual void setSidePanelPicture(const Surface &picture) = 0;

	/**
	 * Show a note at the bottom of the game's picture for a while, over the
	 * game. The backend copies the picture. A null picture takes it away.
	 */
	virtual void setSidePanelNote(const Surface *picture, uint32 milliseconds) = 0;

protected:
	/** The backend calls this once it can show a panel. */
	void registerSidePanelHost() { _current = this; }

private:
	static SidePanelHost *_current;
};

} // End of namespace Graphics

#endif
