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

#ifndef GUI_HOLIDAY_DIALOG_H
#define GUI_HOLIDAY_DIALOG_H

#include "common/array.h"

#include "gui/dialog.h"
#include "gui/holiday_settings.h"

namespace GUI {

class ButtonWidget;
class CheckboxWidget;
class HolidayStyleWidget;
class RadiobuttonGroup;
class StaticTextWidget;

/**
 * A packaged app's Holiday Themes settings, full screen. Choices are saved
 * as they're made, so there's no OK or Cancel.
 */
class HolidayDialog : public Dialog {
public:
	/** Whether this build ships holiday themes at all. */
	static bool isOffered();

	HolidayDialog();
	~HolidayDialog() override;

	void open() override;
	void reflowLayout() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	void updateControls();

	HolidayThemes _themes;

	ButtonWidget *_backButton;
	StaticTextWidget *_title;
	StaticTextWidget *_styleTitle;
	RadiobuttonGroup *_styleGroup;
	Common::Array<HolidayStyleWidget *> _styles;
	ButtonWidget *_previewButton;
	ButtonWidget *_holidaysButton;
	CheckboxWidget *_sideArt;
	CheckboxWidget *_birthdays;
	ButtonWidget *_familyButton;
};

/** A switch for each holiday, full screen. */
class ChooseHolidaysDialog : public Dialog {
public:
	ChooseHolidaysDialog(const HolidayThemes &themes, HolidayStyle style);

	void open() override;
	void reflowLayout() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	const HolidayThemes &_themes;

	ButtonWidget *_backButton;
	StaticTextWidget *_title;
	StaticTextWidget *_note;
	Common::Array<CheckboxWidget *> _switches;
};

} // End of namespace GUI

#endif
