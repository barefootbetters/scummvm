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

#ifndef GUI_HOLIDAY_CALENDAR_H
#define GUI_HOLIDAY_CALENDAR_H

#include "common/str.h"

namespace GUI {

struct HolidayDate {
	int year;
	int month; ///< From 1
	int day;   ///< From 1

	HolidayDate() : year(0), month(0), day(0) {}
	HolidayDate(int y, int m, int d) : year(y), month(m), day(d) {}

	/** Days since 1 January 1970, so that dates can be compared and added to. */
	int dayNumber() const;
	static HolidayDate fromDayNumber(int number);
	bool isValid() const;
	/** Read a "2026-12-25". @return an invalid date if it isn't one */
	static HolidayDate parse(const Common::String &text);
};

/** Western Easter Sunday. */
HolidayDate easterSunday(int year);
/** The fourth Thursday of November. */
HolidayDate thanksgivingDay(int year);

/**
 * A day of any year: "11-01" ("02-29" is the last of February), or counted from a feast that moves, as in
 * "easter-28" and "thanksgiving+1".
 */
class HolidayAnchor {
public:
	HolidayAnchor() : _base(kFixed), _month(1), _day(1), _offset(0) {}

	bool parse(const Common::String &text);
	int dayNumber(int year) const;

private:
	enum Base { kFixed, kEaster, kThanksgiving };
	Base _base;
	int _month, _day;
	int _offset;
};

} // End of namespace GUI

#endif
