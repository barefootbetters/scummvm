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

#ifndef GUI_HOLIDAY_PREVIEW_H
#define GUI_HOLIDAY_PREVIEW_H

#include "common/array.h"

#include "gui/dialog.h"
#include "gui/holiday_settings.h"

namespace GUI {

class ButtonWidget;
class ContainerWidget;
class SampleTileWidget;
class StaticTextWidget;

/**
 * Looks through the holidays, full screen: the GUI wears each one's look in
 * turn, around a few sample tiles. Leaving puts the day's own look back.
 */
class HolidayPreviewDialog : public Dialog {
public:
	HolidayPreviewDialog(const HolidayThemes &themes, HolidayStyle style);

	void open() override;
	void close() override;
	void reflowLayout() override;
	void handleCommand(CommandSender *sender, uint32 cmd, uint32 data) override;

private:
	void showTheme();

	const HolidayThemes &_themes;
	HolidayStyle _style;
	uint _index;

	ContainerWidget *_panel;
	Common::Array<SampleTileWidget *> _tiles;
	ButtonWidget *_backButton;
	StaticTextWidget *_name;
	StaticTextWidget *_dates;
	ButtonWidget *_previousButton;
	ButtonWidget *_styleButton;
	ButtonWidget *_nextButton;
};

} // End of namespace GUI

#endif
