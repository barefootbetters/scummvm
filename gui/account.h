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

#ifndef GUI_ACCOUNT_H
#define GUI_ACCOUNT_H

#include "common/array.h"

#include "gui/dialog.h"

namespace GUI {

#ifdef ANDROID_BACKEND

class ButtonWidget;
class GraphicsWidget;
class StaticTextWidget;

/**
 * Classics (CL-021): links this TV to a household's account, full screen. It
 * shows a QR code and a short code for a phone, where the person signs in and
 * approves the TV. Games never need it.
 *
 * Java's AccountLink makes the requests and keeps the link; this shows how
 * it stands.
 */
class AccountDialog : public Dialog {
public:
	/** Whether this build has accounts at all. */
	static bool isOffered();

	AccountDialog();

	void open() override;
	void reflowLayout() override;
	void handleTickle() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	/** AccountLink.java's states */
	enum State {
		kStateNone = 0,
		kStateSignedOut = 1,
		kStateStarting = 2,
		kStateWaiting = 3,
		kStateLinked = 4,
		kStateDenied = 5,
		kStateExpired = 6,
		kStateFailed = 7,
		kStateSignOutFailed = 8
	};

	void readInfo();
	void showState();
	void focusButton();
	void drawCode(int x, int y);

	State _state;
	Common::U32String _name;
	Common::String _userCode;
	Common::String _address;
	Common::String _qrAddress;
	int _minutesLeft;
	/** The last failure was this TV's connection, not the server */
	bool _offline;

	ButtonWidget *_backButton;
	StaticTextWidget *_title;
	/** The message, a line each; placed by showState */
	Common::Array<StaticTextWidget *> _lines;
	GraphicsWidget *_qrCode;
	/** The short code, twice the size of the theme's largest text */
	GraphicsWidget *_codeText;
	ButtonWidget *_actionButton;

	Common::Rect _area;
	uint32 _read;
	uint32 _checked;
};

#endif

} // End of namespace GUI

#endif
