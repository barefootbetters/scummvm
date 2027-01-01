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


#ifndef GUI_BIRTHDAY_DIALOG_H
#define GUI_BIRTHDAY_DIALOG_H

#include "common/array.h"
#include "common/ptr.h"
#include "common/ustr.h"

#include "gui/birthdays.h"
#include "gui/dialog.h"
#include "gui/holiday_settings.h"

namespace Graphics {
class ManagedSurface;
}

namespace GUI {

class ButtonWidget;
class EditTextWidget;
class PopUpWidget;
class ScrollContainerWidget;
class StaticTextWidget;

class BirthdaySceneWidget;

/** A month's name, from 1 for January. */
Common::U32String monthName(int month);

/** The birthday balloon in a color, as large as fits. Null if it has no picture or no room. */
Common::SharedPtr<Graphics::ManagedSurface> drawBalloon(int maxWidth, int maxHeight, const HolidayColor &color);

/** The family's birthdays, full screen: pick one to change it. Each change is saved at once. */
class FamilyBirthdaysDialog : public Dialog {
public:
	FamilyBirthdaysDialog();

	void open() override;
	void reflowLayout() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	void edit(int index);
	void showList();

	ButtonWidget *_backButton;
	ButtonWidget *_addButton;
	StaticTextWidget *_title;
	StaticTextWidget *_note;
	ScrollContainerWidget *_list;
	/** One for each birthday, and hidden ones to use again */
	Common::Array<ButtonWidget *> _people;
};

/** One birthday to fill in, full screen: a name, a month and a day. */
class EditBirthdayDialog : public Dialog {
public:
	enum {
		kSaved = 1,
		kRemoved = 2
	};

	/** @param birthday  what to start with, or null for a new one */
	EditBirthdayDialog(const Birthday *birthday);

	/** What was filled in, once runModal() gives kSaved. */
	const Birthday &getBirthday() const { return _birthday; }

	void open() override;
	void reflowLayout() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	void listDays(int selected);

	Birthday _birthday;

	StaticTextWidget *_title;
	StaticTextWidget *_nameLabel, *_monthLabel, *_dayLabel;
	EditTextWidget *_name;
	PopUpWidget *_month, *_day;
	ButtonWidget *_saveButton, *_cancelButton, *_removeButton;
};

/**
 * "Happy Birthday", over the whole screen: a banner with the names, balloons,
 * a cake, and a burst of confetti. OK and Back close it, and so does time.
 */
class BirthdayGreeting : public Dialog {
public:
	BirthdayGreeting(const Common::Array<Common::U32String> &names);

	void open() override;
	void reflowLayout() override;
	void handleTickle() override;
	void handleKeyDown(Common::KeyState state) override;
	void handleMouseUp(int x, int y, int button, int clickCount) override;

protected:
	void drawDialog(DrawLayer layerToDraw, bool resetClipping = true) override;

private:
	BirthdaySceneWidget *_scene;
	uint32 _shownAt;
};

} // End of namespace GUI

#endif
