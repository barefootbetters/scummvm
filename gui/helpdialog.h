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

#ifndef GUI_HELP_DIALOG_H
#define GUI_HELP_DIALOG_H

#include "gui/dialog.h"
#include "common/str.h"
#include "common/str-array.h"
#include "common/ustr.h"

namespace GUI {

class ButtonWidget;
class CommandSender;
class TabWidget;

/**
 * Multitab help dialog
 */
class HelpDialog : public Dialog {
public:
	HelpDialog();

	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;
	void reflowLayout() override;

private:
	void addTabs(const char * const *tabs);
	bool addPackagedTabs();
	void addTab(const Common::U32String &name, const Common::U32String &text, const char *imagePack);
	void addLinkButtons(const Common::String &text);
	TabWidget *_tab;
	ButtonWidget *_closeButton = nullptr;

	// A packaged help's web links, as buttons beside Close: a TV remote's
	// arrows reach a button, but not a link in the text
	Common::Array<ButtonWidget *> _linkButtons;
	Common::StringArray _linkUrls;
};


} // End of namespace GUI

#endif
