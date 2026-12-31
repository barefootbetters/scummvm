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

// The JNI header brings in <time.h>, which common/forbidden.h would break
#define FORBIDDEN_SYMBOL_EXCEPTION_time_h

#include "common/scummsys.h"

#ifdef ANDROID_BACKEND

#include "gui/account.h"

#include "backends/platform/android/jni-android.h"

#include "common/str-array.h"
#include "common/system.h"
#include "common/translation.h"

#include "graphics/font.h"
#include "graphics/surface.h"

#include "gui/gui-manager.h"
#include "gui/message.h"
#include "gui/qrcode.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"

namespace GUI {

enum {
	kAccountActionCmd = 'ACTN'
};

static const uint kMaxLines = 12;
// How often a linked TV asks whether the account still has it, screen open
static const uint32 kCheckInterval = 15 * 1000;

bool AccountDialog::isOffered() {
	return atoi(JNI::accountInfo().c_str()) != kStateNone;
}

AccountDialog::AccountDialog()
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _state(kStateNone), _minutesLeft(0), _offline(false), _read(0), _checked(0) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;

	// Placed by reflowLayout and showState, as themes have no layout for them
	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	// I18N: The title of the screen that links this TV to an account
	_title = new StaticTextWidget(this, 0, 0, 1, 1, _("Account"), Graphics::kTextAlignCenter);
	_qrCode = new GraphicsWidget(this, 0, 0, 1, 1);
	_codeText = new GraphicsWidget(this, 0, 0, 1, 1);
	for (uint i = 0; i < kMaxLines; ++i)
		_lines.push_back(new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignCenter));
	_actionButton = new ButtonWidget(this, 0, 0, 1, 1, Common::U32String(), Common::U32String(), kAccountActionCmd);
}

void AccountDialog::open() {
	JNI::accountAction(JNI::kAccountCheck);
	_checked = g_system->getMillis();
	readInfo();
	reflowLayout();
	Dialog::open();
	focusButton();
}

void AccountDialog::focusButton() {
	// Signing out takes a move first
	setFocusWidget(_actionButton->isVisible() && _state != kStateLinked ? _actionButton : _backButton, true);
}

void AccountDialog::readInfo() {
	// Not a StringTokenizer, which skips the empty fields
	Common::StringArray fields(1);
	for (const char c : JNI::accountInfo()) {
		if (c == '\n')
			fields.push_back(Common::String());
		else
			fields.back() += c;
	}
	fields.resize(7);

	_state = (State)atoi(fields[0].c_str());
	_name = fields[1].decode(Common::kUtf8);
	_userCode = fields[2];
	_address = fields[3];
	if (_address.contains("://"))
		_address = _address.substr(_address.find("://") + 3);
	_qrAddress = fields[4];
	_minutesLeft = (atoi(fields[5].c_str()) + 59) / 60;
	_offline = fields[6] == "1";
}

void AccountDialog::reflowLayout() {
	int16 screenW, screenH;
	const Common::Rect safe = g_system->getSafeOverlayArea(&screenW, &screenH);
	_x = _y = 0;
	_w = screenW;
	_h = screenH;

	// A TV can cut off the outer 5% of its picture
	const int left = MAX<int>(safe.left, screenW / 20);
	const int right = MIN<int>(safe.right, screenW - screenW / 20);
	const int top = MAX<int>(safe.top, screenH / 20);
	const int bottom = MIN<int>(safe.bottom, screenH - screenH / 20);
	const int buttonW = g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
	const int buttonH = g_gui.xmlEval()->getVar("Globals.Button.Height", 0);

	_backButton->setPos(left, top);
	_backButton->setSize(buttonW, buttonH);
	_title->setPos(left + buttonW, top + (buttonH - kLineHeight) / 2);
	_title->setSize(right - left - 2 * buttonW, kLineHeight);
	_area = Common::Rect(left, top + 2 * buttonH, right, bottom);

	showState();
	Dialog::reflowLayout();
}

void AccountDialog::showState() {
	Common::U32StringArray text;
	Common::U32String action;
	bool code = false;
	uint codeLine = 0;

	switch (_state) {
	case kStateWaiting:
		code = true;
		text.push_back(_("Scan this with your phone's camera, sign in, and link this TV."));
		text.push_back(Common::U32String());
		// I18N: %s is a web address; the code is on the next line
		text.push_back(Common::U32String::format(_("Or go to %s and enter this code:"), _address.c_str()));
		text.push_back(Common::U32String());
		// The code itself goes here, drawn larger
		codeLine = text.size();
		text.push_back(Common::U32String());
		text.push_back(Common::U32String());
		text.push_back(Common::U32String());
		text.push_back(_minutesLeft > 1 ? Common::U32String::format(_("The code works for %d more minutes."), _minutesLeft)
			: _("The code works for less than a minute more."));
		break;
	case kStateStarting:
		text.push_back(_("Getting a code..."));
		break;
	case kStateLinked:
		// I18N: %S is the name a household gave its account
		text.push_back(Common::U32String::format(_("This TV is linked to %S."), _name.c_str()));
		text.push_back(_("Manage your account and TVs on your phone."));
		action = _("Sign Out");
		break;
	case kStateSignOutFailed:
		text.push_back(_offline ? _("This TV couldn't sign out because it's offline. Check its internet connection, then try again.")
			: _("This TV couldn't sign out because our server didn't answer. Try again in a few minutes."));
		action = _("Sign Out");
		break;
	case kStateDenied:
		text.push_back(_("The phone chose not to link this TV."));
		action = _("New Code");
		break;
	case kStateExpired:
		text.push_back(_("That code has run out."));
		action = _("New Code");
		break;
	case kStateFailed:
		text.push_back(_offline ? _("This TV is offline. Check its internet connection, then try again.")
			: _("Accounts aren't available right now. Our server didn't answer. Try again in a few minutes."));
		action = _("Try Again");
		break;
	default:
		text.push_back(_("Link this TV to your household's account. You sign in on your phone."));
		text.push_back(_("You don't need an account to play."));
		action = _("Link This TV");
		break;
	}

	// The code's square on the left, the words beside it, or alone in the middle
	const int side = code ? MIN<int>(_area.height(), _area.width() * 2 / 5) : 0;
	const int textX = code ? _area.left + side + side / 8 : _area.left;
	const int textW = _area.right - textX;
	const Graphics::TextAlign align = code ? Graphics::kTextAlignLeft : Graphics::kTextAlignCenter;

	Common::U32StringArray lines;
	uint codeAt = 0;
	for (uint i = 0; i < text.size(); ++i) {
		const Common::U32String &t = text[i];
		if (code && i == codeLine)
			codeAt = lines.size();
		Common::U32StringArray wrapped;
		if (!t.empty())
			g_gui.getFont().wordWrapText(t, textW, wrapped);
		if (wrapped.empty())
			wrapped.push_back(Common::U32String());
		lines.push_back(wrapped);
	}

	const int buttonW = g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
	const int buttonH = g_gui.xmlEval()->getVar("Globals.Button.Height", 0);
	const int lineH = g_gui.getFontHeight() * 5 / 4;
	const int height = MIN<int>(lines.size(), kMaxLines) * lineH + (action.empty() ? 0 : 2 * buttonH);
	int y = _area.top + (_area.height() - height) / 2;
	_codeText->setVisible(code);
	if (code)
		drawCode(textX, y + codeAt * lineH);
	for (uint i = 0; i < kMaxLines; ++i) {
		_lines[i]->setVisible(i < lines.size());
		if (i >= lines.size())
			continue;
		_lines[i]->setPos(textX, y);
		_lines[i]->setSize(textW, lineH);
		_lines[i]->setAlign(align);
		_lines[i]->setLabel(lines[i]);
		y += lineH;
	}

	_actionButton->setVisible(!action.empty());
	_actionButton->setLabel(action);
	_actionButton->setPos((_w - buttonW) / 2, y + buttonH);
	_actionButton->setSize(buttonW, buttonH);

	_qrCode->setVisible(code);
	if (code) {
		_qrCode->setPos(_area.left, _area.top + (_area.height() - side) / 2);
		_qrCode->setSize(side, side);
		Graphics::Surface *surf = QrCode(_qrAddress).render(side, 4, g_gui.theme()->getPixelFormat());
		if (surf) {
			_qrCode->setGfx(surf);
			surf->free();
			delete surf;
		}
	}
	g_gui.scheduleTopDialogRedraw();
}

void AccountDialog::drawCode(int x, int y) {
	const Graphics::Font &font = g_gui.getFont();
	const Graphics::PixelFormat format = g_gui.theme()->getPixelFormat();
	Graphics::Surface small;
	small.create(font.getStringWidth(_userCode) + 2, font.getFontHeight(), format);
	small.fillRect(Common::Rect(small.w, small.h), format.ARGBToColor(0, 0, 0, 0));
	font.drawString(&small, _userCode, 0, 0, small.w, format.RGBToColor(255, 255, 255));

	Graphics::Surface *large = small.scale(small.w * 2, small.h * 2, true);
	small.free();
	if (!large)
		return;
	_codeText->setPos(x, y);
	_codeText->setSize(large->w, large->h);
	_codeText->setGfx(large);
	large->free();
	delete large;
}

void AccountDialog::handleTickle() {
	Dialog::handleTickle();
	const uint32 now = g_system->getMillis();
	if (now - _read < 500)
		return;
	_read = now;

	const State state = _state;
	const Common::U32String name = _name;
	const Common::String qrAddress = _qrAddress;
	const int minutesLeft = _minutesLeft;
	const bool offline = _offline;
	readInfo();
	if (_state == kStateLinked && now - _checked >= kCheckInterval) {
		_checked = now;
		JNI::accountAction(JNI::kAccountCheck);
	}
	if (state == _state && name == _name && qrAddress == _qrAddress && minutesLeft == _minutesLeft && offline == _offline)
		return;
	showState();
	if (state != _state)
		focusButton();
}

void AccountDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	if (cmd != kAccountActionCmd) {
		Dialog::handleCommand(sender, cmd, data);
		return;
	}
	if (_state == kStateLinked || _state == kStateSignOutFailed) {
		MessageDialog ask(_("Sign this TV out of the account? Your games and saves stay."), _("Sign Out"), _("Cancel"));
		if (ask.runModal() == kMessageOK)
			JNI::accountAction(JNI::kAccountSignOut);
	} else {
		JNI::accountAction(JNI::kAccountStart);
	}
}

} // End of namespace GUI

#endif
