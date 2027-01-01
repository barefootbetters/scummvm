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

#include "gui/holiday_dialog.h"

#include "common/config-manager.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/translation.h"

#include "graphics/managed_surface.h"
#include "graphics/surface.h"

#include "gui/birthday_dialog.h"
#include "gui/gui-manager.h"
#include "gui/holiday_look.h"
#include "gui/holiday_preview.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"

#ifdef USE_PNG
#include "image/png.h"
#endif

namespace GUI {

enum {
	kHolidayStyleCmd = 'HSTY',
	kPreviewHolidaysCmd = 'HPRE',
	kChooseHolidaysCmd = 'HCHO',
	kHolidaySwitchCmd = 'HSWI',
	kSideArtCmd = 'HSID',
	kBirthdaysCmd = 'HBIR',
	kFamilyBirthdaysCmd = 'HFAM'
};

namespace {

/** The part of the screen that no TV cuts off. */
Common::Rect placeFullScreen(int16 &w, int16 &h) {
	const Common::Rect safe = g_system->getSafeOverlayArea(&w, &h);
	return Common::Rect(MAX<int>(safe.left, w / 20), MAX<int>(safe.top, h / 20),
		MIN<int>(safe.right, w - w / 20), MIN<int>(safe.bottom, h - h / 20));
}

int buttonWidth() {
	return g_gui.xmlEval()->getVar("Globals.Button.Width", 0);
}

int buttonHeight() {
	return g_gui.xmlEval()->getVar("Globals.Button.Height", 0);
}

/** As tall as the mark, which is drawn at the top, so that the label lines up. */
int switchHeight() {
	return g_gui.xmlEval()->getVar("Globals.Checkbox.Height", kLineHeight);
}

/** A button's width, with room for its label. */
int widthFor(ButtonWidget *button) {
	return MAX(buttonWidth(), g_gui.getStringWidth(button->getLabel()) + buttonHeight());
}

} // End of anonymous namespace

/** A style to pick: its picture, and a radio button under it. */
class HolidayStyleWidget : public RadiobuttonWidget {
public:
	HolidayStyleWidget(GuiObject *boss, RadiobuttonGroup *group, HolidayStyle style, const Common::U32String &label, const Common::String &thumbnail)
		: RadiobuttonWidget(boss, 0, 0, 1, 1, group, style, label) {
#ifdef USE_PNG
		if (thumbnail.empty())
			return;
		Common::ScopedPtr<Common::SeekableReadStream> stream(openHolidayFile(thumbnail));
		Image::PNGDecoder decoder;
		if (stream && decoder.loadStream(*stream) && decoder.getSurface())
			_picture = Common::SharedPtr<Graphics::Surface>(decoder.getSurface()->convertTo(g_gui.theme()->getPixelFormat(), decoder.getPalette().data(), decoder.getPalette().size()), Graphics::SurfaceDeleter());
		else
			warning("Holiday themes: can't read %s", thumbnail.c_str());
#endif
	}

	/** The height a card of this width takes: a 16:9 picture over its label. */
	static int heightFor(int width) {
		return pictureHeight(width) + labelGap() + switchHeight();
	}

	Common::Rect getNavigationRect() const override { return Widget::getNavigationRect(); }

protected:
	void drawWidget() override {
		const Common::Rect frame(_x, _y, _x + _w, _y + pictureHeight(_w));
		const bool focused = hasFocusLookNow();
		g_gui.theme()->drawButton(frame, Common::U32String(), focused ? ThemeEngine::kStateHighlight : ThemeEngine::kStateEnabled);

		const int border = borderWidth();
		const int w = frame.width() - 2 * border, h = frame.height() - 2 * border;
		if (_picture && w > 0 && h > 0) {
			if (!_scaled || _scaled->w != w || _scaled->h != h) {
				Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> scaled(_picture->scale(w, h, true));
				_scaled.reset(new Graphics::ManagedSurface());
				_scaled->copyFrom(*scaled);
			}
			g_gui.theme()->drawManagedSurface(Common::Point(frame.left + border, frame.top + border), *_scaled, Graphics::ALPHA_OPAQUE);
		}

		// The radio button draws itself in what's left
		const int16 y = _y;
		const uint16 height = _h;
		_y = frame.bottom + labelGap();
		_h = switchHeight();
		RadiobuttonWidget::drawWidget();
		_y = y;
		_h = height;
	}

private:
	static int borderWidth() { return MAX(g_gui.getFontHeight() / 4, 2); }
	static int labelGap() { return buttonHeight() / 3; }
	static int pictureHeight(int width) { return (width - 2 * borderWidth()) * 9 / 16 + 2 * borderWidth(); }

	Common::SharedPtr<Graphics::Surface> _picture;
	Common::SharedPtr<Graphics::ManagedSurface> _scaled;
};

bool HolidayDialog::isOffered() {
	HolidayThemes themes;
	return loadHolidayThemes(themes);
}

HolidayDialog::HolidayDialog()
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;
	loadHolidayThemes(_themes);

	// Placed by reflowLayout, as themes have no layout for them
	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	// I18N: The title of the screen that picks how the app looks at holidays
	_title = new StaticTextWidget(this, 0, 0, 1, 1, _("Holiday Themes"), Graphics::kTextAlignCenter);
	_styleTitle = new StaticTextWidget(this, 0, 0, 1, 1, _("Theme style"), Graphics::kTextAlignLeft);

	_styleGroup = new RadiobuttonGroup(this, kHolidayStyleCmd);
	// I18N: A holiday style: the app's usual look all year
	_styles.push_back(new HolidayStyleWidget(this, _styleGroup, kHolidayStyleBasic, _("Basic"), _themes.getPreview(kHolidayStyleBasic)));
	// I18N: A holiday style: Santa, the Easter Bunny, Halloween, fireworks
	_styles.push_back(new HolidayStyleWidget(this, _styleGroup, kHolidayStyleSecular, _("Commercial/Secular Holidays"), _themes.getPreview(kHolidayStyleSecular)));
	// I18N: A holiday style: the Nativity, the Resurrection, harvest, gratitude
	_styles.push_back(new HolidayStyleWidget(this, _styleGroup, kHolidayStyleFaith, _("Traditional/Faith Holidays"), _themes.getPreview(kHolidayStyleFaith)));

	// I18N: Button that opens a screen to look through every holiday's look
	_previewButton = new ButtonWidget(this, 0, 0, 1, 1, _("Preview the holidays"), Common::U32String(), kPreviewHolidaysCmd);
	// I18N: Button that opens a list of holidays to switch on or off
	_holidaysButton = new ButtonWidget(this, 0, 0, 1, 1, _("Choose holidays"), Common::U32String(), kChooseHolidaysCmd);
	// I18N: Whether the holiday theme also fills the empty space left and right of a game
	_sideArt = new CheckboxWidget(this, 0, 0, 1, 1, _("Show beside games"), Common::U32String(), kSideArtCmd);
	_birthdays = new CheckboxWidget(this, 0, 0, 1, 1, _("Celebrate birthdays"), Common::U32String(), kBirthdaysCmd);
	// I18N: Button that opens the list of birthdays in the family
	_familyButton = new ButtonWidget(this, 0, 0, 1, 1, _("Family birthdays"), Common::U32String(), kFamilyBirthdaysCmd);

	_styleGroup->setValue(HolidaySettings::getStyle());
	_sideArt->setState(HolidaySettings::getSideArt());
	_birthdays->setState(HolidaySettings::getBirthdays());
	updateControls();
}

HolidayDialog::~HolidayDialog() {
	delete _styleGroup;
}

void HolidayDialog::open() {
	reflowLayout();
	Dialog::open();
	setFocusWidget(_styles[_styleGroup->getValue()], true);
}

void HolidayDialog::reflowLayout() {
	_x = _y = 0;
	int16 screenW, screenH;
	const Common::Rect area = placeFullScreen(screenW, screenH);
	_w = screenW;
	_h = screenH;

	const int buttonH = buttonHeight();
	_backButton->setPos(area.left, area.top);
	_backButton->setSize(buttonWidth(), buttonH);
	_title->setPos(area.left + buttonWidth(), area.top + (buttonH - kLineHeight) / 2);
	_title->setSize(area.width() - 2 * buttonWidth(), kLineHeight);

	int y = area.top + buttonH * 2;
	_styleTitle->setPos(area.left, y);
	_styleTitle->setSize(area.width(), kLineHeight);
	y += kLineHeight + buttonH / 4;

	const int gap = buttonH / 2;
	const int cardW = (area.width() - 2 * gap) / 3;
	const int cardH = HolidayStyleWidget::heightFor(cardW);
	for (uint i = 0; i < _styles.size(); ++i) {
		_styles[i]->setPos(area.left + i * (cardW + gap), y);
		_styles[i]->setSize(cardW, cardH);
	}
	y += cardH + gap;

	// Under all three pictures, so that Down from any of them leads to it
	_previewButton->setPos(area.left, y);
	_previewButton->setSize(area.width(), buttonH);
	y += buttonH + gap;
	_holidaysButton->setPos(area.left, y);
	_holidaysButton->setSize(area.width(), buttonH);
	y += buttonH + gap;

	_sideArt->setPos(area.left, y + (buttonH - switchHeight()) / 2);
	_sideArt->setSize(cardW, switchHeight());
	y += buttonH + gap / 2;

	_birthdays->setPos(area.left, y + (buttonH - switchHeight()) / 2);
	_birthdays->setSize(cardW, switchHeight());
	y += buttonH + gap / 2;
	// On a row of its own, so that Down leads to one after the other
	_familyButton->setPos(area.left, y);
	_familyButton->setSize(widthFor(_familyButton), buttonH);

	Dialog::reflowLayout();
}

void HolidayDialog::updateControls() {
	_holidaysButton->setVisible(_styleGroup->getValue() != kHolidayStyleBasic);
	_sideArt->setVisible(_styleGroup->getValue() != kHolidayStyleBasic);
	_familyButton->setVisible(_birthdays->getState());
	g_gui.scheduleTopDialogRedraw();
}

void HolidayDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	// Showing the settings isn't picking them: one never picked follows the default
	if (!isVisible())
		return;

	switch (cmd) {
	case kHolidayStyleCmd:
		HolidaySettings::setStyle((HolidayStyle)data);
		g_gui.holidayLook().refresh();
		updateControls();
		break;
	case kSideArtCmd:
		HolidaySettings::setSideArt(_sideArt->getState());
		break;
	case kBirthdaysCmd:
		HolidaySettings::setBirthdays(_birthdays->getState());
		updateControls();
		break;
	case kFamilyBirthdaysCmd: {
		FamilyBirthdaysDialog family;
		family.runModal();
		break;
	}
	case kPreviewHolidaysCmd: {
		const HolidayStyle style = (HolidayStyle)_styleGroup->getValue();
		HolidayPreviewDialog preview(_themes, style == kHolidayStyleBasic ? kDefaultHolidayStyle : style);
		preview.runModal();
		break;
	}
	case kChooseHolidaysCmd: {
		ChooseHolidaysDialog holidays(_themes, (HolidayStyle)_styleGroup->getValue());
		holidays.runModal();
		break;
	}
	default:
		Dialog::handleCommand(sender, cmd, data);
	}
}

ChooseHolidaysDialog::ChooseHolidaysDialog(const HolidayThemes &themes, HolidayStyle style)
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _themes(themes) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;

	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	_title = new StaticTextWidget(this, 0, 0, 1, 1, _("Choose holidays"), Graphics::kTextAlignCenter);
	_note = new StaticTextWidget(this, 0, 0, 1, 1, _("A holiday that's off gets the Basic look."), Graphics::kTextAlignLeft);
	for (const HolidayTheme &theme : _themes.getThemes()) {
		const Common::U32String &name = style == kHolidayStyleSecular ? theme.secular.name : theme.faith.name;
		CheckboxWidget *box = new CheckboxWidget(this, 0, 0, 1, 1, name, Common::U32String(), kHolidaySwitchCmd);
		box->setState(HolidaySettings::isThemeOn(theme.id));
		_switches.push_back(box);
	}
}

void ChooseHolidaysDialog::open() {
	reflowLayout();
	Dialog::open();
	if (!_switches.empty())
		setFocusWidget(_switches[0], true);
}

void ChooseHolidaysDialog::reflowLayout() {
	_x = _y = 0;
	int16 screenW, screenH;
	const Common::Rect area = placeFullScreen(screenW, screenH);
	_w = screenW;
	_h = screenH;

	const int buttonH = buttonHeight();
	_backButton->setPos(area.left, area.top);
	_backButton->setSize(buttonWidth(), buttonH);
	_title->setPos(area.left + buttonWidth(), area.top + (buttonH - kLineHeight) / 2);
	_title->setSize(area.width() - 2 * buttonWidth(), kLineHeight);

	int y = area.top + buttonH * 2;
	_note->setPos(area.left, y);
	_note->setSize(area.width(), kLineHeight);
	y += kLineHeight + buttonH / 2;

	// Two columns, each read from the top down
	const int rows = (_switches.size() + 1) / 2;
	const int step = rows ? MIN<int>((area.bottom - y) / rows, buttonH * 3 / 2) : 0;
	for (uint i = 0; i < _switches.size(); ++i) {
		_switches[i]->setPos(area.left + (i / rows) * area.width() / 2, y + (i % rows) * step);
		_switches[i]->setSize(area.width() / 2, MIN(step, switchHeight()));
	}

	Dialog::reflowLayout();
}

void ChooseHolidaysDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	if (cmd != kHolidaySwitchCmd) {
		Dialog::handleCommand(sender, cmd, data);
		return;
	}
	for (uint i = 0; i < _switches.size(); ++i)
		HolidaySettings::setThemeOn(_themes.getThemes()[i].id, _switches[i]->getState());
	g_gui.holidayLook().refresh();
}

} // End of namespace GUI
