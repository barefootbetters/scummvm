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

#ifndef GUI_CATALOG_H
#define GUI_CATALOG_H

#include "common/str-array.h"

#include "gui/dialog.h"

namespace GUI {

#ifdef ANDROID_BACKEND

class ButtonWidget;
class GridWidget;
class StaticTextWidget;

/**
 * Classics (CL-019): the games a packaged app's server lists, full screen, by
 * cover, title and status. It's for looking: a game on sale opens its Google
 * Play listing, and getting and playing games stay in the library.
 *
 * With a page for it (config key "app_wish"), a player can ask for a game that
 * isn't sold yet, or for any other: a TV shows the page's address as a QR code.
 * The app itself sends nothing.
 *
 * Java's CatalogList fetches the list and keeps the last good one, so this
 * only reads a file.
 */
class CatalogDialog : public Dialog {
public:
	/** Whether this build has a catalog at all. */
	static bool isOffered();

	/** How the games in the library are named to the dialog. */
	static Common::String gameKey(const Common::String &engineId, const Common::String &gameId);

	/** @param library The gameKey() of each game on the home screen */
	explicit CatalogDialog(const Common::StringArray &library);

	void open() override;
	void reflowLayout() override;
	void handleTickle() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	void readList();
	void showList();
	void showMessage();

	Common::StringArray _library;
	ButtonWidget *_backButton;
	ButtonWidget *_requestButton;	///< Null without app_wish
	StaticTextWidget *_title;
	StaticTextWidget *_message;
	ButtonWidget *_retryButton;
	GridWidget *_grid;

	/** The file as last read, and its games in step with the grid's */
	Common::String _text;
	Common::StringArray _ids;
	Common::StringArray _playIds;
	bool _gamesShown;
	uint32 _checked;
};

#endif

} // End of namespace GUI

#endif
