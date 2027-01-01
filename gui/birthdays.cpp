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


#include "gui/birthdays.h"

#include "common/config-manager.h"
#include "common/formats/json.h"
#include "common/fs.h"
#include "common/ptr.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/util.h"

namespace GUI {

namespace {

/** Without the spaces around it, control characters, or an end too long to show. */
Common::U32String cleanName(const Common::U32String &name) {
	Common::U32String clean;
	for (uint i = 0; i < name.size() && clean.size() < BirthdayList::kLongestName; ++i) {
		const Common::u32char_type_t c = name[i];
		if (c < 32 || c == 127 || (c == ' ' && clean.empty()))
			continue;
		clean += c;
	}
	while (!clean.empty() && clean.lastChar() == ' ')
		clean.deleteLastChar();
	return clean;
}

bool isBefore(const Birthday &a, const Birthday &b) {
	if (a.month != b.month)
		return a.month < b.month;
	if (a.day != b.day)
		return a.day < b.day;
	return a.name < b.name;
}

int readInt(const Common::JSONObject &fields, const char *key) {
	return fields.contains(key) && fields[key]->isIntegerNumber() ? (int)fields[key]->asIntegerNumber() : 0;
}

} // End of anonymous namespace

int birthdaysInMonth(int month) {
	static const int kDays[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	return month >= 1 && month <= 12 ? kDays[month - 1] : 0;
}

Common::Path BirthdayList::getFile() {
	Common::Path settings = ConfMan.getCustomConfigFileName();
	if (settings.empty())
		settings = g_system->getDefaultConfigFileName();
	return settings.getParent().appendComponent("birthdays.json");
}

bool BirthdayList::load(const Common::Path &file) {
	_entries.clear();
	greeted = HolidayDate();
	const Common::FSNode node(file);
	if (!node.exists())
		return true;
	Common::ScopedPtr<Common::SeekableReadStream> stream(node.createReadStream());
	return stream && parse(stream->readString(0, stream->size()));
}

bool BirthdayList::save(const Common::Path &file) const {
	// Written whole beside the old one, which it then replaces
	Common::ScopedPtr<Common::SeekableWriteStream> stream(Common::FSNode(file).createWriteStream());
	if (!stream)
		return false;
	stream->writeString(toJson());
	stream->finalize();
	return !stream->err();
}

bool BirthdayList::parse(const Common::String &json) {
	_entries.clear();
	greeted = HolidayDate();
	Common::ScopedPtr<Common::JSONValue> root(Common::JSON::parse(json));
	if (!root || !root->isObject())
		return false;
	const Common::JSONObject &fields = root->asObject();
	if (fields.contains("greeted") && fields["greeted"]->isString())
		greeted = HolidayDate::parse(fields["greeted"]->asString());
	if (!fields.contains("birthdays") || !fields["birthdays"]->isArray())
		return false;
	for (const Common::JSONValue *entry : fields["birthdays"]->asArray()) {
		if (!entry->isObject())
			continue;
		const Common::JSONObject &person = entry->asObject();
		if (person.contains("name") && person["name"]->isString())
			put(-1, Birthday(person["name"]->asString().decode(), readInt(person, "month"), readInt(person, "day")));
	}
	return true;
}

Common::String BirthdayList::toJson() const {
	Common::JSONArray people;
	for (const Birthday &birthday : _entries) {
		Common::JSONObject person;
		person["name"] = new Common::JSONValue(birthday.name.encode());
		person["month"] = new Common::JSONValue((long long int)birthday.month);
		person["day"] = new Common::JSONValue((long long int)birthday.day);
		people.push_back(new Common::JSONValue(person));
	}
	Common::JSONObject fields;
	fields["birthdays"] = new Common::JSONValue(people);
	if (greeted.isValid())
		fields["greeted"] = new Common::JSONValue(Common::String::format("%04d-%02d-%02d", greeted.year, greeted.month, greeted.day));
	return Common::JSONValue(fields).stringify();
}

int BirthdayList::put(int index, const Birthday &birthday) {
	Birthday entry(cleanName(birthday.name), birthday.month, birthday.day);
	if (entry.name.empty() || entry.day < 1 || entry.day > birthdaysInMonth(entry.month))
		return -1;
	remove(index);
	uint at = 0;
	while (at < _entries.size() && !isBefore(entry, _entries[at]))
		++at;
	_entries.insert_at(at, entry);
	return at;
}

void BirthdayList::remove(int index) {
	if (index >= 0 && index < (int)_entries.size())
		_entries.remove_at(index);
}

Common::Array<Common::U32String> BirthdayList::namesOn(const HolidayDate &date) const {
	Common::Array<Common::U32String> names;
	const bool leapDay = date.month == 2 && date.day == 28 && !HolidayDate(date.year, 2, 29).isValid();
	for (const Birthday &birthday : _entries) {
		if (birthday.month == date.month && (birthday.day == date.day || (leapDay && birthday.day == 29)))
			names.push_back(birthday.name);
	}
	return names;
}

} // End of namespace GUI
