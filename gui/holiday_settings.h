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

#ifndef GUI_HOLIDAY_SETTINGS_H
#define GUI_HOLIDAY_SETTINGS_H

#include "common/array.h"
#include "common/str.h"
#include "common/ustr.h"

namespace GUI {

/** Which set of holiday themes the launcher wears. */
enum HolidayStyle {
	kHolidayStyleBasic,
	kHolidayStyleSecular,
	kHolidayStyleFaith
};

/** The style until the player picks one. */
const HolidayStyle kDefaultHolidayStyle = kHolidayStyleFaith;

/** One holiday theme in one style. */
struct HolidayVariant {
	Common::U32String name;
	/** In the holiday folder; may be empty */
	Common::String thumbnail;
};

struct HolidayTheme {
	Common::String id;
	HolidayVariant secular;
	HolidayVariant faith;
};

/** The themes a packaged app ships, from its holiday/themes.json. */
class HolidayThemes {
public:
	/** @return false, with a reason, and no themes if the file is bad. */
	bool parse(const Common::String &json, Common::String &error);

	bool empty() const { return _themes.empty(); }
	const Common::Array<HolidayTheme> &getThemes() const { return _themes; }

	/** The picture that stands for a style, or "" */
	Common::String getPreview(HolidayStyle style) const;

private:
	Common::Array<HolidayTheme> _themes;
	Common::String _basicThumbnail;
	/** The theme whose pictures stand for the other styles */
	Common::String _previewTheme;
};

/** The player's choices, in the application's settings. Setters save at once. */
namespace HolidaySettings {

HolidayStyle getStyle();
void setStyle(HolidayStyle style);

bool getBirthdays();
void setBirthdays(bool on);

/** Whether a holiday is switched on, which each is until switched off. */
bool isThemeOn(const Common::String &id);
void setThemeOn(const Common::String &id, bool on);

} // End of namespace HolidaySettings

} // End of namespace GUI

#endif
