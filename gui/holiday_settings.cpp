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

#include <math.h>

namespace GUI {

namespace {

const char *const kStyleKey = "holiday_style";
const char *const kSideArtKey = "holiday_side_art";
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

float readNumber(const Common::JSONValue *object, const char *key, float fallback, float lowest, float highest) {
	const Common::JSONObject &fields = object->asObject();
	if (!fields.contains(key))
		return fallback;
	const Common::JSONValue *value = fields[key];
	if (value->isIntegerNumber())
		return CLIP<float>(value->asIntegerNumber(), lowest, highest);
	return value->isNumber() ? CLIP<float>(value->asNumber(), lowest, highest) : fallback;
}

/** A color such as "#2A1A2A". */
bool readColor(const Common::String &text, HolidayColor &color) {
	if (text.size() != 7 || text[0] != '#')
		return false;
	for (uint i = 1; i < text.size(); ++i) {
		if (!Common::isXDigit(text[i]))
			return false;
	}
	const unsigned long rgb = strtoul(text.c_str() + 1, nullptr, 16);
	color = HolidayColor(rgb >> 16, rgb >> 8, rgb);
	return true;
}

/** Only a plain name, so that a theme can't reach out of its folder. */
bool isFileName(const Common::String &name) {
	for (const char c : name) {
		if (!Common::isAlnum(c) && c != '-' && c != '_' && c != '.')
			return false;
	}
	return !name.empty();
}

Common::String readFile(const Common::JSONValue *object, const char *key) {
	const Common::String name = readString(object, key);
	return isFileName(name) ? name : Common::String();
}

/**
 * Nothing may flash: a fade takes this long at least. It's far slower than
 * the three flashes a second that can harm.
 */
const float kShortestFade = 1.5f;
const int kMostSprites = 80;

HolidayEffect readEffect(const Common::JSONValue *object) {
	HolidayEffect effect;
	effect.image = readFile(object, "image");
	effect.count = (int)readNumber(object, "count", 1, 0, kMostSprites);
	effect.left = readNumber(object, "left", 0, 0, 1);
	effect.top = readNumber(object, "top", 0, 0, 1);
	effect.right = readNumber(object, "right", 1, effect.left, 1);
	effect.bottom = readNumber(object, "bottom", 1, effect.top, 1);
	effect.minSize = readNumber(object, "minSize", 0.02f, 0.001f, 1);
	effect.maxSize = readNumber(object, "maxSize", effect.minSize, effect.minSize, 1);
	effect.speedX = readNumber(object, "speedX", 0, -0.5f, 0.5f);
	effect.speedY = readNumber(object, "speedY", 0, -0.5f, 0.5f);
	effect.sway = readNumber(object, "sway", 0, 0, 0.2f);
	effect.swaySeconds = readNumber(object, "swaySeconds", 5, kShortestFade, 120);
	effect.maxOpacity = readNumber(object, "maxOpacity", 1, 0, 1);
	effect.minOpacity = readNumber(object, "minOpacity", effect.maxOpacity, 0, effect.maxOpacity);
	effect.fadeSeconds = readNumber(object, "fadeSeconds", 0, 0, 120);
	if (effect.fadeSeconds > 0)
		effect.fadeSeconds = MAX(effect.fadeSeconds, kShortestFade);
	return effect;
}

const uint kMostFilmPictures = 100;

HolidayFilm readFilm(const Common::JSONValue *look) {
	HolidayFilm film;
	const Common::JSONValue *object = readObject(look, "film");
	if (!object)
		return film;
	film.shown = (int)readNumber(object, "shown", 5, 2, 10);
	film.secondsEach = readNumber(object, "secondsEach", 4, 2, 60);
	const Common::JSONObject &fields = object->asObject();
	if (fields.contains("images") && fields["images"]->isArray()) {
		for (const Common::JSONValue *entry : fields["images"]->asArray()) {
			if (film.images.size() < kMostFilmPictures && entry->isString() && isFileName(entry->asString()))
				film.images.push_back(entry->asString());
		}
	}
	return film;
}

/** Anything left out or badly written is left at the Basic look. */
void readLook(const Common::JSONValue *object, HolidayVariant &variant) {
	variant.name = Common::U32String(readString(object, "name"), Common::kUtf8);
	variant.thumbnail = readFile(object, "thumbnail");
	variant.background = readFile(object, "background");
	variant.frame = readFile(object, "frame");
	variant.corner = readFile(object, "corner");
	variant.jingle = readFile(object, "jingle");
	variant.music = readFile(object, "music");
	variant.film = readFilm(object);
	if (const Common::JSONValue *art = readObject(object, "sideArt")) {
		variant.sideArtLeft = readFile(art, "left");
		variant.sideArtRight = readFile(art, "right");
	}

	if (const Common::JSONValue *colors = readObject(object, "colors")) {
		for (const auto &entry : colors->asObject()) {
			HolidayColor color;
			if (entry._value->isString() && readColor(entry._value->asString(), color))
				variant.colors[entry._key] = color;
		}
	}
	const Common::JSONObject &fields = object->asObject();
	if (fields.contains("effects") && fields["effects"]->isArray()) {
		for (const Common::JSONValue *entry : fields["effects"]->asArray()) {
			if (!entry->isObject())
				continue;
			const HolidayEffect effect = readEffect(entry);
			if (!effect.image.empty() && effect.count > 0)
				variant.effects.push_back(effect);
		}
	}
}

bool readVariant(const Common::JSONValue *theme, const char *key, HolidayVariant &variant) {
	const Common::JSONValue *object = readObject(theme, key);
	if (!object)
		return false;
	readLook(object, variant);
	return !variant.name.empty();
}

/** A number from 0 to 1 that is always the same for a copy and a purpose. */
float scatter(int index, int purpose) {
	uint32 value = (uint32)(index * 7 + purpose + 1) * 2654435761U;
	value ^= value >> 15;
	value *= 2246822519U;
	value ^= value >> 13;
	return (value & 0xffff) / 65535.0f;
}

/** Bring a place that moved past one edge back in at the other. */
float wrap(float value, float low, float high) {
	const float range = high - low;
	if (range <= 0)
		return low;
	value = fmodf(value - low, range);
	return low + (value < 0 ? value + range : value);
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
	_basic = HolidayVariant();
	_birthday = BirthdayLook();
	_panelOpacity = 1.0f;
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
		if (!theme.from.parse(readString(entry, "from")) || !theme.to.parse(readString(entry, "to"))) {
			error = theme.id + " needs dates such as 11-01 or easter-28 in from and to";
			return false;
		}
		theme.priority = (int)readNumber(entry, "priority", 1, 0, 1000);
		themes.push_back(theme);
	}

	_themes = themes;
	if (const Common::JSONValue *basic = readObject(root.get(), "basic"))
		readLook(basic, _basic);
	if (const Common::JSONValue *birthday = readObject(root.get(), "birthday")) {
		_birthday.balloon = readFile(birthday, "balloon");
		_birthday.banner = readFile(birthday, "banner");
		_birthday.cake = readFile(birthday, "cake");
		_birthday.jingle = readFile(birthday, "jingle");
	}
	// Thinner than this, the titles on it would be hard to read
	_panelOpacity = readNumber(root.get(), "panelOpacity", 1.0f, 0.5f, 1.0f);
	_previewTheme = readString(root.get(), "preview");
	return true;
}

Common::String HolidayThemes::getPreview(HolidayStyle style) const {
	if (style == kHolidayStyleBasic)
		return _basic.thumbnail;
	for (const HolidayTheme &theme : _themes) {
		if (theme.id == _previewTheme)
			return style == kHolidayStyleSecular ? theme.secular.thumbnail : theme.faith.thumbnail;
	}
	return Common::String();
}

static float luminance(const HolidayColor &color) {
	const byte parts[] = { color.r, color.g, color.b };
	float linear[3];
	for (int i = 0; i < 3; ++i) {
		const float value = parts[i] / 255.0f;
		linear[i] = value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f);
	}
	return 0.2126f * linear[0] + 0.7152f * linear[1] + 0.0722f * linear[2];
}

float contrastOf(const HolidayColor &a, const HolidayColor &b) {
	const float first = luminance(a) + 0.05f, second = luminance(b) + 0.05f;
	return first > second ? first / second : second / first;
}

HolidayColor blendColors(const HolidayColor &under, const HolidayColor &over, float opacity) {
	return HolidayColor((byte)(under.r + (over.r - under.r) * opacity + 0.5f), (byte)(under.g + (over.g - under.g) * opacity + 0.5f),
		(byte)(under.b + (over.b - under.b) * opacity + 0.5f));
}

static const float kReadable = 4.5f;

HolidayColor readableOn(const HolidayColor &text, const Common::Array<HolidayColor> &surfaces) {
	const HolidayColor choices[] = { text, HolidayColor(255, 255, 255), HolidayColor(0, 0, 0) };
	HolidayColor best = text;
	float bestContrast = 0;
	for (const HolidayColor &choice : choices) {
		float lowest = 21;
		for (const HolidayColor &surface : surfaces)
			lowest = MIN(lowest, contrastOf(choice, surface));
		if (lowest > bestContrast) {
			bestContrast = lowest;
			best = choice;
		}
		if (bestContrast >= kReadable)
			break;
	}
	return best;
}

float solidEnough(const HolidayColor &color, const HolidayColor &text, const HolidayColor &darkest, const HolidayColor &brightest, float opacity, float contrast) {
	for (; opacity < 1; opacity += 0.02f) {
		if (contrastOf(text, blendColors(darkest, color, opacity)) >= contrast &&
				contrastOf(text, blendColors(brightest, color, opacity)) >= contrast)
			return opacity;
	}
	return 1;
}

void HolidayTheme::getNextDates(const HolidayDate &today, HolidayDate &first, HolidayDate &last) const {
	const int year = to.dayNumber(today.year) < today.dayNumber() ? today.year + 1 : today.year;
	first = HolidayDate::fromDayNumber(from.dayNumber(year));
	last = HolidayDate::fromDayNumber(to.dayNumber(year));
}

const HolidayTheme *HolidayThemes::findTheme(const HolidayDate &date) const {
	const int day = date.dayNumber();
	const HolidayTheme *found = nullptr;
	for (const HolidayTheme &theme : _themes) {
		if (day >= theme.from.dayNumber(date.year) && day <= theme.to.dayNumber(date.year) &&
				(!found || theme.priority > found->priority))
			found = &theme;
	}
	return found;
}

HolidayEffect::Sprite HolidayEffect::getSprite(int index, uint32 milliseconds) const {
	const float seconds = milliseconds / 1000.0f;
	const float turn = 2 * (float)M_PI;
	// Each copy has its own pace, so they don't move as one sheet
	const float pace = 0.7f + 0.6f * scatter(index, 0);

	Sprite sprite;
	sprite.size = minSize + (maxSize - minSize) * scatter(index, 1);
	// One that moves goes all the way out before it comes back
	const float edgeX = speedX != 0 ? sprite.size / 2 : 0;
	const float edgeY = speedY != 0 ? sprite.size / 2 : 0;
	sprite.x = wrap(left + (right - left) * scatter(index, 2) + speedX * pace * seconds, left - edgeX, right + edgeX);
	sprite.y = wrap(top + (bottom - top) * scatter(index, 3) + speedY * pace * seconds, top - edgeY, bottom + edgeY);
	sprite.x += sway * sinf(turn * (seconds / swaySeconds + scatter(index, 4)));
	sprite.opacity = maxOpacity;
	if (fadeSeconds > 0) {
		const float wave = 0.5f - 0.5f * cosf(turn * (seconds / fadeSeconds + scatter(index, 5)));
		sprite.opacity = minOpacity + (maxOpacity - minOpacity) * wave;
	}
	return sprite;
}

int HolidayFilm::getPicture(bool rightStrip, int place, uint32 milliseconds, int count, float &offset) const {
	const uint32 each = MAX<uint32>((uint32)(secondsEach * 1000), 1);
	const int passed = (milliseconds / each) % count;
	offset = place - (milliseconds % each) / (float)each;
	const int index = (passed + place) % count;
	return rightStrip ? count - 1 - index : index;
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

bool HolidaySettings::getSideArt() {
	// One never set is empty, which parseBool takes for off
	const Common::String value = ConfMan.get(kSideArtKey, Common::ConfigManager::kApplicationDomain);
	bool on = true;
	return value.empty() || !Common::parseBool(value, on) || on;
}

void HolidaySettings::setSideArt(bool on) {
	save(kSideArtKey, on ? "true" : "false");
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
