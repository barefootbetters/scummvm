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


#ifndef GUI_BIRTHDAYS_H
#define GUI_BIRTHDAYS_H

#include "common/array.h"
#include "common/path.h"
#include "common/str.h"
#include "common/ustr.h"

#include "gui/holiday_calendar.h"

namespace GUI {

struct Birthday {
	Common::U32String name;
	int month; ///< From 1
	int day;   ///< From 1

	Birthday() : month(1), day(1) {}
	Birthday(const Common::U32String &n, int m, int d) : name(n), month(m), day(d) {}
};

/** The days a month can have, so 29 for February. */
int birthdaysInMonth(int month);

/**
 * The family's birthdays, by date. They have a file of their own, which stays
 * on the device: the app sends it nowhere, leaves the names out of its log,
 * and Android's backup rules (backup_rules.xml, data_extraction_rules.xml)
 * name the file to leave it out.
 */
class BirthdayList {
public:
	static const uint kLongestName = 40;

	/** birthdays.json, beside the app's settings. */
	static Common::Path getFile();

	/** @return false if the file is there but can't be read */
	bool load(const Common::Path &file);
	bool save(const Common::Path &file) const;

	bool parse(const Common::String &json);
	Common::String toJson() const;

	const Common::Array<Birthday> &getEntries() const { return _entries; }
	/**
	 * Add a birthday, or change the one at an index.
	 * @param index  -1 to add
	 * @return where it is in the list now, or -1 if it has no name or no such day
	 */
	int put(int index, const Birthday &birthday);
	void remove(int index);

	/** Whose birthday it is. One of 29 February is on the 28th in other years. */
	Common::Array<Common::U32String> namesOn(const HolidayDate &date) const;

	/** The last day that had its greeting, as it's given once a day. Kept here, as it's someone's birthday. */
	HolidayDate greeted;

private:
	Common::Array<Birthday> _entries;
};

} // End of namespace GUI

#endif
