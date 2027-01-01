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

#include "gui/holiday_settings.h"

#include "common/config-manager.h"
#include "common/formats/json.h"
#include "common/ptr.h"
#include "common/tokenizer.h"
#include "common/util.h"

namespace GUI {

namespace {

const char *const kStyleKey = "holiday_style";
const char *const kBirthdaysKey = "holiday_birthdays";
/** The ids of the switched-off holidays, separated by commas */
const char *const kOffKey = "holiday_off";

const char *const kStyleValues[] = { "basic", "secular", "faith" };

Common::String readString(const Common::JSONValue *object, const char *key) {
	if (!object || !object->isObject())
		return Common::String();
	const Common::JSONObject &fields = object->asObject();
	return fields.contains(key) && fields[key]->isString() ? fields[key]->asString() : Common::String();
}

const Common::JSONValue *readObject(const Common::JSONValue *object, const char *key) {
	const Common::JSONObject &fields = object->asObject();
	return fields.contains(key) && fields[key]->isObject() ? fields[key] : nullptr;
}

bool readVariant(const Common::JSONValue *theme, const char *key, HolidayVariant &variant) {
	const Common::JSONValue *object = readObject(theme, key);
	variant.name = Common::U32String(readString(object, "name"), Common::kUtf8);
	variant.thumbnail = readString(object, "thumbnail");
	return !variant.name.empty();
}

/** An id goes into a comma-separated setting, so it's kept plain. */
bool isPlainId(const Common::String &id) {
	for (const char c : id) {
		if (!Common::isLower(c) && !Common::isDigit(c) && c != '_')
			return false;
	}
	return !id.empty();
}

void save(const char *key, const Common::String &value) {
	if (ConfMan.hasKey(key, Common::ConfigManager::kApplicationDomain) &&
			ConfMan.get(key, Common::ConfigManager::kApplicationDomain) == value)
		return;
	ConfMan.set(key, value, Common::ConfigManager::kApplicationDomain);
	ConfMan.flushToDisk();
}

} // End of anonymous namespace

bool HolidayThemes::parse(const Common::String &json, Common::String &error) {
	_themes.clear();
	_basicThumbnail.clear();
	_previewTheme.clear();
	error.clear();

	Common::ScopedPtr<Common::JSONValue> root(Common::JSON::parse(json));
	if (!root || !root->isObject()) {
		error = "it isn't a JSON object";
		return false;
	}
	const Common::JSONObject &fields = root->asObject();
	if (!fields.contains("themes") || !fields["themes"]->isArray() || fields["themes"]->asArray().empty()) {
		error = "it has no themes";
		return false;
	}

	Common::Array<HolidayTheme> themes;
	for (const Common::JSONValue *entry : fields["themes"]->asArray()) {
		HolidayTheme theme;
		theme.id = readString(entry, "id");
		if (!isPlainId(theme.id)) {
			error = Common::String::format("theme %u needs an id of a-z, 0-9 and _", themes.size() + 1);
			return false;
		}
		for (const HolidayTheme &other : themes) {
			if (other.id == theme.id) {
				error = theme.id + " is there twice";
				return false;
			}
		}
		if (!readVariant(entry, "secular", theme.secular) || !readVariant(entry, "faith", theme.faith)) {
			error = theme.id + " needs a name in both styles";
			return false;
		}
		themes.push_back(theme);
	}

	_themes = themes;
	_basicThumbnail = readString(readObject(root.get(), "basic"), "thumbnail");
	_previewTheme = readString(root.get(), "preview");
	return true;
}

Common::String HolidayThemes::getPreview(HolidayStyle style) const {
	if (style == kHolidayStyleBasic)
		return _basicThumbnail;
	for (const HolidayTheme &theme : _themes) {
		if (theme.id == _previewTheme)
			return style == kHolidayStyleSecular ? theme.secular.thumbnail : theme.faith.thumbnail;
	}
	return Common::String();
}

HolidayStyle HolidaySettings::getStyle() {
	const Common::String value = ConfMan.get(kStyleKey, Common::ConfigManager::kApplicationDomain);
	for (uint i = 0; i < ARRAYSIZE(kStyleValues); ++i) {
		if (value == kStyleValues[i])
			return (HolidayStyle)i;
	}
	return kDefaultHolidayStyle;
}

void HolidaySettings::setStyle(HolidayStyle style) {
	save(kStyleKey, kStyleValues[style]);
}

bool HolidaySettings::getBirthdays() {
	bool on = false;
	return Common::parseBool(ConfMan.get(kBirthdaysKey, Common::ConfigManager::kApplicationDomain), on) && on;
}

void HolidaySettings::setBirthdays(bool on) {
	save(kBirthdaysKey, on ? "true" : "false");
}

bool HolidaySettings::isThemeOn(const Common::String &id) {
	Common::StringTokenizer off(ConfMan.get(kOffKey, Common::ConfigManager::kApplicationDomain), ",");
	while (!off.empty()) {
		if (off.nextToken() == id)
			return false;
	}
	return true;
}

void HolidaySettings::setThemeOn(const Common::String &id, bool on) {
	if (on == isThemeOn(id))
		return;
	// Ids this version doesn't know stay, for a version that does
	Common::String value;
	Common::StringTokenizer off(ConfMan.get(kOffKey, Common::ConfigManager::kApplicationDomain), ",");
	while (!off.empty()) {
		const Common::String other = off.nextToken();
		if (other != id)
			value += (value.empty() ? "" : ",") + other;
	}
	if (!on)
		value += (value.empty() ? "" : ",") + id;
	save(kOffKey, value);
}

} // End of namespace GUI
