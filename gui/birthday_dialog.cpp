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

#include "gui/birthday_dialog.h"

#include "common/random.h"
#include "common/system.h"
#include "common/translation.h"
#include "common/unicode-bidi.h"

#include "graphics/font.h"
#include "graphics/managed_surface.h"

#include "gui/gui-manager.h"
#include "gui/holiday_look.h"
#include "gui/message.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/edittext.h"
#include "gui/widgets/popup.h"
#include "gui/widgets/scrollcontainer.h"

#include <math.h>

namespace GUI {

enum {
	kAddBirthdayCmd = 'BADD',
	kNameChangedCmd = 'BNAM',
	kNameDoneCmd = 'BNDN',
	kMonthCmd = 'BMON',
	kSaveBirthdayCmd = 'BSAV',
	kRemoveBirthdayCmd = 'BREM',
	/** And up: the birthday at an index */
	kEditBirthdayCmd = 'B\0\0\0'
};

namespace {

/** How long the greeting stays when nobody closes it. */
const uint32 kGreetingTime = 8000;
const uint32 kConfettiTime = 3500;
const uint32 kConfettiInterval = 33;
const int kConfettiCount = 70;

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

int widthFor(ButtonWidget *button) {
	return MAX(buttonWidth(), g_gui.getStringWidth(button->getLabel()) + buttonHeight());
}

/** Give a gray picture a color: middling grays become it, dark ones its shade, and white stays. */
void tint(Graphics::Surface &picture, const HolidayColor &color) {
	const int middle = 200;
	for (int y = 0; y < picture.h; ++y) {
		for (int x = 0; x < picture.w; ++x) {
			uint8 a, r, g, b;
			picture.format.colorToARGB(picture.getPixel(x, y), a, r, g, b);
			auto shade = [&](int channel) {
				return r <= middle ? channel * r / middle : channel + (255 - channel) * (r - middle) / (255 - middle);
			};
			picture.setPixel(x, y, picture.format.ARGBToColor(a, shade(color.r), shade(color.g), shade(color.b)));
		}
	}
}

/** Blend a part of a picture over an area of a solid one. */
void drawPicture(Graphics::ManagedSurface &to, const Graphics::Surface &picture, const Common::Rect &from, const Common::Rect &area, bool mirrored = false) {
	if (area.isEmpty() || from.isEmpty())
		return;
	Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> scaled(picture.getSubArea(from).scale(area.width(), area.height(), true));
	Common::Rect visible(area);
	visible.clip(Common::Rect(to.w, to.h));
	for (int y = visible.top; y < visible.bottom; ++y) {
		for (int x = visible.left; x < visible.right; ++x) {
			uint8 a, r, g, b, underR, underG, underB;
			const int column = mirrored ? area.right - 1 - x : x - area.left;
			scaled->format.colorToARGB(scaled->getPixel(column, y - area.top), a, r, g, b);
			if (a == 0)
				continue;
			to.format.colorToRGB(to.getPixel(x, y), underR, underG, underB);
			const HolidayColor mixed = blendColors(HolidayColor(underR, underG, underB), HolidayColor(r, g, b), a / 255.0f);
			to.setPixel(x, y, to.format.RGBToColor(mixed.r, mixed.g, mixed.b));
		}
	}
}

/** "Ann", "Ann and Bo", "Ann, Bo and Cy" */
Common::U32String joinNames(const Common::Array<Common::U32String> &names) {
	Common::U32String text;
	for (uint i = 0; i < names.size(); ++i) {
		if (i == 0)
			text = names[i];
		else if (i + 1 < names.size())
			// I18N: Between names in a list of three or more: "Ann, Bo and Cy"
			text += _(", ") + names[i];
		else
			// I18N: Before the last name in a list: "Ann and Bo"
			text += _(" and ") + names[i];
	}
	return text;
}

} // End of anonymous namespace

Common::U32String monthName(int month) {
	switch (month) {
	case 1: return _("January");
	case 2: return _("February");
	case 3: return _("March");
	case 4: return _("April");
	case 5: return _("May");
	case 6: return _("June");
	case 7: return _("July");
	case 8: return _("August");
	case 9: return _("September");
	case 10: return _("October");
	case 11: return _("November");
	default: return _("December");
	}
}

Common::SharedPtr<Graphics::ManagedSurface> drawBalloon(int maxWidth, int maxHeight, const HolidayColor &color) {
	Common::SharedPtr<Graphics::ManagedSurface> balloon;
	const HolidayLook::Picture picture = g_gui.holidayLook().loadPicture(g_gui.holidayLook().getBirthdayLook().balloon);
	if (!picture)
		return balloon;
	const int w = MIN<int>(maxWidth, maxHeight * picture->w / picture->h), h = w * picture->h / picture->w;
	if (w < 8 || h < 8)
		return balloon;
	Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> scaled(picture->scale(w, h, true));
	tint(*scaled, color);
	balloon = Common::SharedPtr<Graphics::ManagedSurface>(new Graphics::ManagedSurface());
	balloon->copyFrom(*scaled);
	return balloon;
}

// The family's birthdays

FamilyBirthdaysDialog::FamilyBirthdaysDialog()
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;

	// Placed by reflowLayout, as themes have no layout for them
	_backButton = new ButtonWidget(this, 0, 0, 1, 1, _("Back"), Common::U32String(), kCloseCmd);
	// I18N: The title of the screen that lists the birthdays in the family
	_title = new StaticTextWidget(this, 0, 0, 1, 1, _("Family birthdays"), Graphics::kTextAlignCenter);
	_addButton = new ButtonWidget(this, 0, 0, 1, 1, _("Add a birthday"), Common::U32String(), kAddBirthdayCmd);
	_note = new StaticTextWidget(this, 0, 0, 1, 1, Common::U32String(), Graphics::kTextAlignLeft);
	_list = new ScrollContainerWidget(this, 0, 0, 1, 1);
	_list->setBackgroundType(ThemeEngine::kWidgetBackgroundNo);
	_list->setTarget(this);
	showList();
}

void FamilyBirthdaysDialog::open() {
	reflowLayout();
	Dialog::open();
	setFocusWidget(g_gui.holidayLook().birthdays().getEntries().empty() ? _addButton : _people[0], true);
}

void FamilyBirthdaysDialog::showList() {
	const Common::Array<Birthday> &entries = g_gui.holidayLook().birthdays().getEntries();
	for (uint i = 0; i < MAX(entries.size(), _people.size()); ++i) {
		if (i >= _people.size()) {
			ButtonWidget *button = new ButtonWidget(_list, 0, 0, 1, 1, Common::U32String(), Common::U32String(), kEditBirthdayCmd + i);
			button->setTarget(this);
			_people.push_back(button);
		}
		_people[i]->setVisible(i < entries.size());
		if (i < entries.size())
			// I18N: A birthday in a list. The first %S is a name, the second a month's name, and %d the day
			_people[i]->setLabel(Common::U32String::format(_("%S: %S %d"), entries[i].name.c_str(), monthName(entries[i].month).c_str(), entries[i].day));
	}
	_note->setLabel(entries.empty() ? _("No birthdays yet. They're kept only on this device.")
		: _("Choose a birthday to change or remove it. They're kept only on this device."));
}

void FamilyBirthdaysDialog::reflowLayout() {
	_x = _y = 0;
	int16 screenW, screenH;
	const Common::Rect area = placeFullScreen(screenW, screenH);
	_w = screenW;
	_h = screenH;

	const int buttonH = buttonHeight();
	const int addW = widthFor(_addButton);
	_backButton->setPos(area.left, area.top);
	_backButton->setSize(buttonWidth(), buttonH);
	_addButton->setPos(area.right - addW, area.top);
	_addButton->setSize(addW, buttonH);
	_title->setPos(area.left + addW, area.top + (buttonH - kLineHeight) / 2);
	_title->setSize(area.width() - 2 * addW, kLineHeight);

	int y = area.top + buttonH * 2;
	_note->setPos(area.left, y);
	_note->setSize(area.width(), kLineHeight);
	y += kLineHeight + buttonH / 4;

	const int scrollbar = g_gui.xmlEval()->getVar("Globals.Scrollbar.Width", 0);
	_list->setPos(area.left, y);
	_list->setSize(area.width() - scrollbar, area.bottom - y);
	// Two columns, read across, with room around a button for its focus
	const int gap = buttonH / 3;
	const int columnW = (area.width() - scrollbar - gap) / 2;
	for (uint i = 0; i < _people.size(); ++i) {
		_people[i]->setPos((i % 2) * (columnW + gap), gap + i / 2 * (buttonH + gap));
		_people[i]->setSize(columnW, buttonH);
	}

	Dialog::reflowLayout();
}

void FamilyBirthdaysDialog::edit(int index) {
	BirthdayList &birthdays = g_gui.holidayLook().birthdays();
	if (index >= (int)birthdays.getEntries().size())
		return;
	Common::ScopedPtr<Birthday> old(index < 0 ? nullptr : new Birthday(birthdays.getEntries()[index]));
	EditBirthdayDialog dialog(old.get());
	const int result = dialog.runModal();
	int focus = index;
	if (result == EditBirthdayDialog::kSaved)
		focus = birthdays.put(index, dialog.getBirthday());
	else if (result == EditBirthdayDialog::kRemoved)
		birthdays.remove(index);
	else
		return;

	if (!birthdays.save(BirthdayList::getFile())) {
		MessageDialog alert(_("The birthdays couldn't be saved. Check that this device has free space."));
		alert.runModal();
	}
	showList();
	reflowLayout();
	g_gui.scheduleTopDialogRedraw();
	focus = MIN<int>(focus, birthdays.getEntries().size() - 1);
	Widget *widget = focus < 0 ? _addButton : _people[focus];
	setFocusWidget(widget, true);
	scrollWidgetIntoView(widget);
}

void FamilyBirthdaysDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	if (cmd == kAddBirthdayCmd)
		edit(-1);
	else if (cmd >= kEditBirthdayCmd && cmd < kEditBirthdayCmd + _people.size())
		edit(cmd - kEditBirthdayCmd);
	else
		Dialog::handleCommand(sender, cmd, data);
}

// One birthday

EditBirthdayDialog::EditBirthdayDialog(const Birthday *birthday)
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _removeButton(nullptr) {
	_backgroundType = ThemeEngine::kDialogBackgroundMain;
	if (birthday)
		_birthday = *birthday;

	_title = new StaticTextWidget(this, 0, 0, 1, 1, birthday ? _("Change a birthday") : _("Add a birthday"), Graphics::kTextAlignCenter);
	_nameLabel = new StaticTextWidget(this, 0, 0, 1, 1, _("First name or nickname:"), Graphics::kTextAlignRight);
	_name = new EditTextWidget(this, 0, 0, 1, 1, _birthday.name, Common::U32String(), kNameChangedCmd, kNameDoneCmd);
	_monthLabel = new StaticTextWidget(this, 0, 0, 1, 1, _("Month:"), Graphics::kTextAlignRight);
	_month = new PopUpWidget(this, 0, 0, 1, 1, Common::U32String(), kMonthCmd);
	for (int month = 1; month <= 12; ++month)
		_month->appendEntry(monthName(month), month);
	_month->setSelectedTag(_birthday.month);
	_dayLabel = new StaticTextWidget(this, 0, 0, 1, 1, _("Day:"), Graphics::kTextAlignRight);
	_day = new PopUpWidget(this, 0, 0, 1, 1);
	listDays(_birthday.day);

	_saveButton = new ButtonWidget(this, 0, 0, 1, 1, _("Save"), Common::U32String(), kSaveBirthdayCmd);
	_saveButton->setEnabled(birthday != nullptr);
	_cancelButton = new ButtonWidget(this, 0, 0, 1, 1, _("Cancel"), Common::U32String(), kCloseCmd);
	if (birthday)
		_removeButton = new ButtonWidget(this, 0, 0, 1, 1, _("Remove"), Common::U32String(), kRemoveBirthdayCmd);
}

void EditBirthdayDialog::listDays(int selected) {
	const int days = birthdaysInMonth(_month->getSelectedTag());
	_day->clearEntries();
	for (int day = 1; day <= days; ++day)
		_day->appendEntry(Common::String::format("%d", day), day);
	_day->setSelectedTag(CLIP(selected, 1, days));
}

void EditBirthdayDialog::open() {
	reflowLayout();
	Dialog::open();
	setFocusWidget(_name, true);
}

void EditBirthdayDialog::reflowLayout() {
	_x = _y = 0;
	int16 screenW, screenH;
	const Common::Rect area = placeFullScreen(screenW, screenH);
	_w = screenW;
	_h = screenH;

	// At the top, as a TV's keyboard covers the bottom
	const int buttonH = buttonHeight();
	_title->setPos(area.left, area.top + (buttonH - kLineHeight) / 2);
	_title->setSize(area.width(), kLineHeight);

	const int gap = buttonH / 2;
	const int labelW = area.width() / 3;
	const int fieldW = area.width() / 3;
	int y = area.top + buttonH * 2;
	StaticTextWidget *labels[] = { _nameLabel, _monthLabel, _dayLabel };
	Widget *fields[] = { _name, _month, _day };
	for (int i = 0; i < 3; ++i) {
		labels[i]->setPos(area.left, y + (buttonH - kLineHeight) / 2);
		labels[i]->setSize(labelW, kLineHeight);
		fields[i]->setPos(area.left + labelW + gap, y);
		fields[i]->setSize(fieldW, buttonH);
		y += buttonH + gap;
	}

	// Save is as wide as the fields, so that Down leads to it and not to Cancel
	const int x = area.left + labelW + gap;
	_saveButton->setPos(x, y);
	_saveButton->setSize(fieldW, buttonH);
	y += buttonH + gap;
	const int halfW = (fieldW - gap) / 2;
	_cancelButton->setPos(x, y);
	_cancelButton->setSize(halfW, buttonH);
	if (_removeButton) {
		_removeButton->setPos(x + fieldW - halfW, y);
		_removeButton->setSize(halfW, buttonH);
	}

	Dialog::reflowLayout();
}

void EditBirthdayDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	// The same test as the list's own, with a day every month has
	BirthdayList test;
	switch (cmd) {
	case kNameChangedCmd:
		_saveButton->setEnabled(test.put(-1, Birthday(_name->getEditString(), 1, 1)) == 0);
		_saveButton->markAsDirty();
		break;
	case kNameDoneCmd:
		setFocusWidget(_month, true);
		break;
	case kMonthCmd:
		listDays(_day->getSelectedTag());
		_day->markAsDirty();
		break;
	case kSaveBirthdayCmd:
		_birthday = Birthday(_name->getEditString(), _month->getSelectedTag(), _day->getSelectedTag());
		setResult(kSaved);
		close();
		break;
	case kRemoveBirthdayCmd: {
		// I18N: %S is the name of someone in the family
		MessageDialog ask(Common::U32String::format(_("Remove %S's birthday?"), _birthday.name.c_str()), _("Remove"), _("Cancel"));
		if (ask.runModal() == kMessageOK) {
			setResult(kRemoved);
			close();
		}
		break;
	}
	default:
		Dialog::handleCommand(sender, cmd, data);
	}
}

// The greeting

/** The greeting's picture, with confetti that falls over it. */
class BirthdaySceneWidget : public Widget {
public:
	BirthdaySceneWidget(GuiObject *boss, const Common::Array<Common::U32String> &names)
		: Widget(boss, 0, 0, 1, 1), _names(names), _whole(true), _time(0), _thrown(false) {
		setFlags(WIDGET_ENABLED);
		_type = kGraphicsWidget;
	}

	void compose();
	/** Move the confetti to where it is this long after the start. */
	void moveTo(uint32 milliseconds);
	/** Draw the whole picture next time, not only what the confetti covered. */
	void setWhole() { _whole = true; }

protected:
	void drawWidget() override;

private:
	struct Piece {
		float x, y, speedX, speedY; ///< In screen heights, and those a second
		float size, spin, turn;
		uint color;
	};

	void drawBanner(Graphics::ManagedSurface &scene, int middle);
	void throwConfetti();

	const Common::Array<Common::U32String> _names;
	Common::ScopedPtr<Graphics::ManagedSurface> _scene;
	Common::Array<Common::SharedPtr<Graphics::ManagedSurface> > _papers; ///< Confetti's colors
	Common::Array<Piece> _pieces;
	Common::Array<Common::Rect> _covered; ///< Where the confetti was last drawn
	bool _whole;
	uint32 _time;
	bool _thrown;
};

void BirthdaySceneWidget::compose() {
	const HolidayLook &look = g_gui.holidayLook();
	Graphics::ManagedSurface scene(_w, _h, Graphics::PixelFormat::createFormatRGBA32());

	// The day's colors without its scene, which a cake may not belong in front of
	const HolidayColor top = look.getColor("background"), bottom = blendColors(top, look.getColor("accent"), 0.7f);
	for (int y = 0; y < _h; ++y) {
		const HolidayColor color = blendColors(top, bottom, y / (float)_h);
		scene.hLine(0, y, _w - 1, scene.format.RGBToColor(color.r, color.g, color.b));
	}

	// Balloons at both sides: how far in and down their middles are, and how tall they are, in screen heights
	static const struct { float in, down, size; const char *color; } kBalloons[] = {
		{ 0.36f, 0.56f, 0.34f, "panel" },
		{ 0.15f, 0.62f, 0.42f, "button" },
		{ 0.27f, 0.74f, 0.38f, "focus" },
	};
	for (const auto &spot : kBalloons) {
		const Common::SharedPtr<Graphics::ManagedSurface> balloon = drawBalloon(_w, (int)(spot.size * _h), look.getColor(spot.color));
		if (!balloon)
			break;
		const int y = (int)(spot.down * _h) - balloon->h / 2;
		for (const bool right : { false, true }) {
			const int middle = right ? _w - (int)(spot.in * _h) : (int)(spot.in * _h);
			drawPicture(scene, balloon->rawSurface(), Common::Rect(balloon->w, balloon->h),
				Common::Rect(middle - balloon->w / 2, y, middle - balloon->w / 2 + balloon->w, y + balloon->h), right);
		}
	}

	if (const HolidayLook::Picture cake = look.loadPicture(look.getBirthdayLook().cake)) {
		const int h = _h * 2 / 5, w = h * cake->w / cake->h, floor = _h - _h / 20;
		drawPicture(scene, *cake, Common::Rect(cake->w, cake->h), Common::Rect((_w - w) / 2, floor - h, (_w - w) / 2 + w, floor));
	}
	drawBanner(scene, _h * 29 / 100);

	_scene.reset(new Graphics::ManagedSurface());
	_scene->copyFrom(scene);
	_scene->convertToInPlace(g_gui.theme()->getPixelFormat());

	// Confetti, in the theme's colors
	_papers.clear();
	for (const char *role : { "focus", "button", "panel", "text", "accent" }) {
		const HolidayColor color = look.getColor(role);
		Common::SharedPtr<Graphics::ManagedSurface> paper(new Graphics::ManagedSurface(MAX(_h / 40, 2), MAX(_h / 40, 2), _scene->format));
		paper->fillRect(Common::Rect(paper->w, paper->h), _scene->format.RGBToColor(color.r, color.g, color.b));
		_papers.push_back(paper);
	}
	if (!_thrown)
		throwConfetti();
	_covered.clear();
	_whole = true;
}

void BirthdaySceneWidget::drawBanner(Graphics::ManagedSurface &scene, int middle) {
	const HolidayLook &look = g_gui.holidayLook();
	const HolidayColor paper = look.getColor("panel");
	Common::Array<HolidayColor> under;
	under.push_back(paper);
	const HolidayColor ink = readableOn(look.getColor("background"), under);
	const uint32 inkPixel = scene.format.RGBToColor(ink.r, ink.g, ink.b);

	// As large as the names allow: on two lines if they can be, else on up to four
	const int textW = _w * 58 / 100;
	// I18N: On the birthday banner, above the name or names
	const Common::U32String greeting = _("Happy Birthday");
	const Common::U32String names = joinNames(_names);
	const Graphics::Font *font = nullptr;
	Common::Array<Common::U32String> lines;
	uint most = 1;
	for (const int part : { 9, 12, 15, 20, 26 }) {
		font = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, _h / part);
		lines.clear();
		const int width = font->wordWrapText(names, textW, lines);
		if (width <= textW && lines.size() <= most)
			break;
		most = MIN(most + 1, 4u);
	}
	if (lines.size() > 4)
		lines.resize(4);
	const Graphics::Font *large = g_gui.theme()->getFontAtSize(ThemeEngine::kFontStyleBold, _h / 11);

	const int textH = large->getFontHeight() + lines.size() * font->getFontHeight();
	// The banner's edges take a share of its height
	const int h = textH * 10 / 7;
	const int top = MAX(middle - h / 2, _h / 20);
	int w = large->getStringWidth(greeting);
	for (const Common::U32String &line : lines)
		w = MAX(w, font->getStringWidth(line));
	w = MIN<int>(w + _w / 5, _w * 9 / 10);
	const int left = (_w - w) / 2;

	if (const HolidayLook::Picture picture = look.loadPicture(look.getBirthdayLook().banner)) {
		tint(*picture, paper);
		const int quarter = picture->w / 4, end = MIN(h * quarter / picture->h, w / 3);
		drawPicture(scene, *picture, Common::Rect(0, 0, quarter, picture->h), Common::Rect(left, top, left + end, top + h));
		drawPicture(scene, *picture, Common::Rect(quarter, 0, picture->w - quarter, picture->h), Common::Rect(left + end, top, left + w - end, top + h));
		drawPicture(scene, *picture, Common::Rect(picture->w - quarter, 0, picture->w, picture->h), Common::Rect(left + w - end, top, left + w, top + h));
	} else {
		scene.fillRect(Common::Rect(left, top, left + w, top + h), scene.format.RGBToColor(paper.r, paper.g, paper.b));
	}

	int y = top + (h - textH) / 2;
	large->drawString(&scene, Common::convertBiDiU32String(greeting).visual, left, y, w, inkPixel, Graphics::kTextAlignCenter);
	y += large->getFontHeight();
	for (const Common::U32String &line : lines) {
		font->drawString(&scene, Common::convertBiDiU32String(line).visual, left, y, w, inkPixel, Graphics::kTextAlignCenter, 0, true);
		y += font->getFontHeight();
	}
}

void BirthdaySceneWidget::throwConfetti() {
	_thrown = true;
	Common::RandomSource source("birthday");
	auto between = [&](float low, float high) { return low + (high - low) * source.getRandomNumber(1000) / 1000.0f; };
	for (int i = 0; i < kConfettiCount; ++i) {
		Piece piece;
		// Out of the banner, up and to both sides
		piece.x = _w / (2.0f * _h) + between(-0.45f, 0.45f);
		piece.y = between(0.2f, 0.35f);
		piece.speedX = (piece.x - _w / (2.0f * _h)) * between(0.6f, 1.6f);
		piece.speedY = between(-0.75f, -0.15f);
		piece.size = between(0.012f, 0.022f);
		piece.spin = between(3, 8);
		piece.turn = between(0, 6);
		piece.color = i % _papers.size();
		_pieces.push_back(piece);
	}
}

void BirthdaySceneWidget::moveTo(uint32 milliseconds) {
	if (_time >= kConfettiTime || milliseconds - _time < kConfettiInterval)
		return;
	_time = milliseconds;
	markAsDirty();
}

void BirthdaySceneWidget::drawWidget() {
	if (!_scene)
		return;
	if (_whole) {
		g_gui.theme()->drawManagedSurface(Common::Point(_x, _y), *_scene, Graphics::ALPHA_OPAQUE);
	} else {
		for (const Common::Rect &area : _covered) {
			const Graphics::ManagedSurface under(*_scene, area);
			g_gui.theme()->drawManagedSurface(Common::Point(_x + area.left, _y + area.top), under, Graphics::ALPHA_OPAQUE);
		}
	}
	_whole = false;
	_covered.clear();
	if (_time >= kConfettiTime)
		return;

	const float seconds = _time / 1000.0f;
	for (const Piece &piece : _pieces) {
		// It slows down sideways, and falls no faster than paper does
		const float x = piece.x + piece.speedX * (1 - expf(-1.5f * seconds)) / 1.5f;
		const float fall = 0.55f;
		const float y = piece.y + fall * seconds + (piece.speedY - fall) * (1 - expf(-2 * seconds)) / 2;
		const int w = MAX((int)(piece.size * _h * (0.25f + 0.75f * fabsf(cosf(piece.turn + piece.spin * seconds)))), 1);
		const int h = MAX((int)(piece.size * _h * 0.7f), 1);
		const int left = (int)(x * _h), top = (int)(y * _h);
		const Common::Rect area(left, top, left + w, top + h);
		if (!Common::Rect(_w, _h).contains(area))
			continue;
		Graphics::ManagedSurface &paper = *_papers[piece.color];
		const Graphics::ManagedSurface cut(paper, Common::Rect(MIN<int>(w, paper.w), MIN<int>(h, paper.h)));
		g_gui.theme()->drawManagedSurface(Common::Point(_x + left, _y + top), cut, Graphics::ALPHA_OPAQUE);
		_covered.push_back(area);
	}
}

BirthdayGreeting::BirthdayGreeting(const Common::Array<Common::U32String> &names)
	: Dialog(0, 0, g_system->getOverlayWidth(), g_system->getOverlayHeight()), _shownAt(0) {
	_backgroundType = ThemeEngine::kDialogBackgroundNone;
	// It has its jingle
	_drawerSounds = false;
	_scene = new BirthdaySceneWidget(this, names);
}

void BirthdayGreeting::open() {
	reflowLayout();
	Dialog::open();
	g_gui.holidayLook().playBirthdayJingle();
}

void BirthdayGreeting::reflowLayout() {
	_x = _y = 0;
	_w = g_system->getOverlayWidth();
	_h = g_system->getOverlayHeight();
	_scene->setPos(0, 0);
	_scene->setSize(_w, _h);
	_scene->compose();
	Dialog::reflowLayout();
}

void BirthdayGreeting::drawDialog(DrawLayer layerToDraw, bool resetClipping) {
	_scene->setWhole();
	Dialog::drawDialog(layerToDraw, resetClipping);
}

void BirthdayGreeting::handleTickle() {
	Dialog::handleTickle();
	const uint32 now = g_system->getMillis();
	// It counts from when it's on screen
	if (_shownAt == 0)
		_shownAt = now;
	if (now - _shownAt >= kGreetingTime)
		close();
	else
		_scene->moveTo(now - _shownAt);
}

void BirthdayGreeting::handleKeyDown(Common::KeyState state) {
	if (state.keycode == Common::KEYCODE_RETURN || state.keycode == Common::KEYCODE_KP_ENTER || state.keycode == Common::KEYCODE_ESCAPE)
		close();
}

void BirthdayGreeting::handleMouseUp(int x, int y, int button, int clickCount) {
	close();
}

} // End of namespace GUI
