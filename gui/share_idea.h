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

#ifndef GUI_SHARE_IDEA_H
#define GUI_SHARE_IDEA_H

#include "common/ptr.h"
#include "common/rect.h"
#include "common/str.h"

#include "graphics/surface.h"

#include "gui/dialog.h"

namespace GUI {

class ButtonWidget;
class GraphicsWidget;
class StaticTextWidget;

/** Takes the ideas a player shares, for a packaged app that has somewhere to send them. */
class IdeaKeeper {
public:
	virtual ~IdeaKeeper() {}

	/** Whether this device may share ideas now. */
	virtual bool isReady() const = 0;

	/**
	 * Keep an idea until it can be sent. Must not wait for a network.
	 *
	 * @param json   What the player chose, the game, and where the pointer was.
	 * @param png    The game's picture, or nullptr if it had none to give.
	 * @return False if the idea is lost.
	 */
	virtual bool keep(const Common::String &json, const byte *png, uint32 size) = 0;
};

/** Say who takes the ideas. Deletes the one before it. */
void setIdeaKeeper(IdeaKeeper *keeper);

/** Whether the in-game menu should offer to share an idea. */
bool canShareIdea();

/**
 * Shows the game's picture, and asks what the player wants to say about it.
 * There is nothing to type, so a remote is enough.
 */
class ShareIdeaDialog : public Dialog {
public:
	/** @param pointer  Where the pointer was in the game before the menu opened. */
	explicit ShareIdeaDialog(const Common::Point &pointer);
	~ShareIdeaDialog() override;

	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;
	void reflowLayout() override;

	/** The pointer's place in the game. Only right while no menu is open. */
	static Common::Point findPointer();

private:
	enum { kChoices = 3 };

	void takePicture();
	bool share(uint choice);

	Common::Point _pointer;
	Common::Point _screenSize;
	Graphics::Surface _picture;
	byte _palette[256 * 3];

	StaticTextWidget *_title;
	GraphicsWidget *_preview;
	ButtonWidget *_choices[kChoices];
	ButtonWidget *_cancel;
};

} // End of namespace GUI

#endif
