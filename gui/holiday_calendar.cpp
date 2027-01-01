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

#include "gui/holiday_calendar.h"

#include "common/util.h"

namespace GUI {

namespace {

/** Read a number of exactly @p digits digits. @return -1 if it isn't there */
int readNumber(const char *text, int digits) {
	int value = 0;
	for (int i = 0; i < digits; ++i) {
		if (!Common::isDigit(text[i]))
			return -1;
		value = value * 10 + text[i] - '0';
	}
	return value;
}

int daysInMonth(int year, int month) {
	static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
	return month == 2 && leap ? 29 : days[month - 1];
}

} // End of anonymous namespace

int HolidayDate::dayNumber() const {
	// Counted in years that start in March, so that a leap day comes last
	const int y = month <= 2 ? year - 1 : year;
	const int era = y / 400;
	const int yearOfEra = y - era * 400;
	const int dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
	return era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
}

HolidayDate HolidayDate::fromDayNumber(int number) {
	// A year early at worst, as a year has at least 365 days
	HolidayDate date(1970 + number / 366, 1, 1);
	while (HolidayDate(date.year + 1, 1, 1).dayNumber() <= number)
		++date.year;
	int left = number - date.dayNumber();
	for (; left >= daysInMonth(date.year, date.month); ++date.month)
		left -= daysInMonth(date.year, date.month);
	date.day += left;
	return date;
}

bool HolidayDate::isValid() const {
	return year >= 1583 && year <= 9999 && month >= 1 && month <= 12 && day >= 1 && day <= daysInMonth(year, month);
}

HolidayDate HolidayDate::parse(const Common::String &text) {
	if (text.size() != 10 || text[4] != '-' || text[7] != '-')
		return HolidayDate();
	const HolidayDate date(readNumber(text.c_str(), 4), readNumber(text.c_str() + 5, 2), readNumber(text.c_str() + 8, 2));
	return date.isValid() ? date : HolidayDate();
}

HolidayDate easterSunday(int year) {
	// The anonymous Gregorian algorithm (Meeus, Jones and Butcher)
	const int a = year % 19, b = year / 100, c = year % 100;
	const int d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
	const int h = (19 * a + b - d - g + 15) % 30;
	const int i = c / 4, k = c % 4;
	const int l = (32 + 2 * e + 2 * i - h - k) % 7;
	const int m = (a + 11 * h + 22 * l) / 451;
	const int n = h + l - 7 * m + 114;
	return HolidayDate(year, n / 31, n % 31 + 1);
}

HolidayDate thanksgivingDay(int year) {
	// 1 January 1970 was a Thursday
	const int weekday = HolidayDate(year, 11, 1).dayNumber() % 7;
	return HolidayDate(year, 11, 1 + (7 - weekday) % 7 + 21);
}

bool HolidayAnchor::parse(const Common::String &text) {
	_offset = 0;
	if (text.size() == 5 && text[2] == '-') {
		_base = kFixed;
		_month = readNumber(text.c_str(), 2);
		_day = readNumber(text.c_str() + 3, 2);
		return HolidayDate(2000, _month, _day).isValid();
	}

	Common::String rest;
	if (text.hasPrefix("easter")) {
		_base = kEaster;
		rest = text.substr(6);
	} else if (text.hasPrefix("thanksgiving")) {
		_base = kThanksgiving;
		rest = text.substr(12);
	} else {
		return false;
	}
	if (rest.empty())
		return true;
	const int digits = (int)rest.size() - 1;
	if ((rest[0] != '+' && rest[0] != '-') || digits < 1 || digits > 2)
		return false;
	const int days = readNumber(rest.c_str() + 1, digits);
	_offset = rest[0] == '-' ? -days : days;
	return days >= 0;
}

int HolidayAnchor::dayNumber(int year) const {
	switch (_base) {
	case kEaster:
		return easterSunday(year).dayNumber() + _offset;
	case kThanksgiving:
		return thanksgivingDay(year).dayNumber() + _offset;
	default:
		// 29 February is the 28th in the years without one
		return HolidayDate(year, _month, MIN(_day, daysInMonth(year, _month))).dayNumber();
	}
}

} // End of namespace GUI
