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

#include "gui/guide_sidecar.h"

#include "common/formats/json.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/util.h"

#include <math.h>

namespace GUI {

typedef Common::HashMap<Common::String, bool> IdSet;

namespace {

/** Deeper than any good file, and shallow enough for the JSON parser. */
const int kMaxDepth = 16;

/**
 * Reads values out of a JSON object and remembers the first problem, so that
 * the code below can read on without checking after each one.
 */
class Reader {
public:
	Reader(Common::String &error) : _error(error) { _error.clear(); }

	bool failed() const { return !_error.empty(); }

	void fail(const Common::String &where, const char *problem) {
		if (_error.empty())
			_error = where + ": " + problem;
	}

	Common::JSONValue *find(Common::JSONValue *object, const char *key) const {
		return object && object->isObject() ? object->child(key) : nullptr;
	}

	Common::JSONValue *object(Common::JSONValue *parent, const char *key, const Common::String &where) {
		Common::JSONValue *value = find(parent, key);
		if (value && value->isObject())
			return value;
		fail(where + key, "must be an object");
		return nullptr;
	}

	/** A list, which may be left out. */
	Common::JSONArray list(Common::JSONValue *parent, const char *key, const Common::String &where) {
		Common::JSONValue *value = find(parent, key);
		if (!value)
			return Common::JSONArray();
		if (value->isArray())
			return value->asArray();
		fail(where + key, "must be a list");
		return Common::JSONArray();
	}

	Common::String string(Common::JSONValue *parent, const char *key, const Common::String &where) {
		Common::JSONValue *value = find(parent, key);
		if (value && value->isString() && !value->asString().empty())
			return value->asString();
		fail(where + key, "must be text, and not empty");
		return Common::String();
	}

	Common::U32String text(Common::JSONValue *parent, const char *key, const Common::String &where) {
		return Common::U32String(string(parent, key, where), Common::kUtf8);
	}

	int64 integer(Common::JSONValue *value, const Common::String &where, int64 lowest, int64 highest) {
		if (!value || !value->isIntegerNumber()) {
			fail(where, "must be a whole number");
			return lowest;
		}
		const int64 number = value->asIntegerNumber();
		if (number < lowest || number > highest) {
			fail(where, "is out of range");
			return lowest;
		}
		return number;
	}

	/** A list of exactly @p count whole numbers. */
	Common::Array<int> numbers(Common::JSONValue *value, uint count, int highest, const Common::String &where) {
		Common::Array<int> result;
		if (!value || !value->isArray() || value->asArray().size() != count) {
			fail(where, count == 2 ? "must be two whole numbers" : "must be four whole numbers");
		} else {
			for (uint i = 0; i < count; i++)
				result.push_back((int)integer(value->asArray()[i], where, 0, highest));
		}
		result.resize(count);
		return result;
	}

	Common::Array<GuideCondition> conditions(Common::JSONValue *parent, const char *key, const Common::String &where) {
		Common::Array<GuideCondition> result;
		const Common::JSONArray values = list(parent, key, where);
		for (uint i = 0; i < values.size() && !failed(); i++) {
			const Common::String place = Common::String::format("%s%s[%u].", where.c_str(), key, i);
			GuideCondition condition;
			condition.flag = string(values[i], "flag", place);
			condition.equals = (int)integer(find(values[i], "equals"), place + "equals", -0x7fffffff, 0x7fffffff);
			result.push_back(condition);
		}
		return result;
	}

	/** An id that nothing else in the same list has. */
	Common::String uniqueId(Common::JSONValue *parent, IdSet &seen, const Common::String &where) {
		const Common::String id = string(parent, "id", where);
		if (!failed() && seen.contains(id))
			fail(where + "id", "is used twice");
		seen[id] = true;
		return id;
	}

	/** The id of a room in the file's own list. */
	Common::String knownRoom(Common::JSONValue *parent, const IdSet &rooms, const Common::String &where) {
		const Common::String id = string(parent, "room", where);
		if (!failed() && !rooms.contains(id))
			fail(where + "room", "isn't in the list of rooms");
		return id;
	}

private:
	Common::String &_error;
};

Common::String place(const char *list, uint index) {
	return Common::String::format("%s[%u].", list, index);
}

/** Keep what the JSON parser can't take away from it. */
bool isParseable(const Common::String &json, Common::String &error) {
	if (json.size() > GuideSidecar::kMaxSize) {
		error = "the file is too big";
		return false;
	}

	int depth = 0;
	bool inString = false;
	for (uint i = 0; i < json.size(); i++) {
		const char c = json[i];
		if (c == '\0') {
			error = "the file isn't text";
			return false;
		}
		if (inString) {
			if (c == '\\')
				i++;
			else if (c == '"')
				inString = false;
		} else if (c == '"') {
			inString = true;
		} else if (c == '[' || c == '{') {
			if (++depth > kMaxDepth) {
				error = "the file is nested too deep";
				return false;
			}
		} else if (c == ']' || c == '}') {
			depth--;
		}
	}
	return true;
}

/** Parse a file and check that it is an object of a format we know. */
Common::JSONValue *parseFile(const Common::String &json, Common::String &error) {
	if (!isParseable(json, error))
		return nullptr;

	Common::JSONValue *root = Common::JSON::parse(json);
	if (!root || !root->isObject()) {
		error = "the file isn't valid JSON";
		delete root;
		return nullptr;
	}

	Reader reader(error);
	if (reader.integer(reader.find(root, "format"), "format", 0, 0x7fffffff) != 1)
		reader.fail("format", "is one this version doesn't know");
	if (reader.failed()) {
		delete root;
		return nullptr;
	}
	return root;
}

void readObjects(Reader &reader, Common::JSONValue *root, const char *key, bool gameWide, const IdSet &rooms, IdSet &ids, Common::Array<GuideObject> &objects) {
	const Common::JSONArray values = reader.list(root, key, "");
	for (uint i = 0; i < values.size() && !reader.failed(); i++) {
		const Common::String where = place(key, i);
		GuideObject object;
		object.id = reader.uniqueId(values[i], ids, where);
		object.label = reader.text(values[i], "label", where);
		// One of the whole game can be something that happens instead
		if (gameWide)
			object.foundWhen = reader.conditions(values[i], "foundWhen", where);
		if (object.foundWhen.empty()) {
			object.room = reader.knownRoom(values[i], rooms, where);
			const Common::Array<int> area = reader.numbers(reader.find(values[i], "area"), 4, 0x3fff, where + "area");
			if (!reader.failed() && (area[0] >= area[2] || area[1] >= area[3]))
				reader.fail(where + "area", "must be left, top, right, bottom");
			if (!reader.failed())
				object.area = Common::Rect(area[0], area[1], area[2], area[3]);
		} else if (reader.find(values[i], "room") || reader.find(values[i], "area")) {
			reader.fail(where + "foundWhen", "can't go with a room and an area");
		}
		objects.push_back(object);
	}
}

/** A badge's rule, and what the guide needs for it. */
GuideBadge::Rule readRule(Reader &reader, Common::JSONValue *badge, const GuideSidecar &sidecar, const Common::String &where) {
	const Common::String name = reader.string(badge, "rule", where);
	if (name == "no-hints") {
		if (sidecar.tips.empty())
			reader.fail(where + "rule", "needs tips");
		return GuideBadge::kNoHints;
	}
	if (name == "all-found") {
		if (sidecar.getObjectCount() == 0)
			reader.fail(where + "rule", "needs something to find");
		return GuideBadge::kAllFound;
	}
	if (name == "beat-time") {
		if (!sidecar.targetTime)
			reader.fail(where + "rule", "needs speedPlay.targetMinutes");
		return GuideBadge::kBeatTime;
	}
	if (name != "all-rooms")
		reader.fail(where + "rule", "is one this version doesn't know");
	return GuideBadge::kAllRooms;
}

} // End of anonymous namespace

bool isPlainGuideName(const Common::String &name) {
	if (name.empty() || name.size() > 64)
		return false;
	for (uint i = 0; i < name.size(); i++) {
		if (!Common::isAlnum(name[i]) && name[i] != '-' && name[i] != '_')
			return false;
	}
	return true;
}

Common::U32String GuideSidecar::getRoomName(const Common::String &id) const {
	for (uint i = 0; i < rooms.size(); i++) {
		if (rooms[i].id == id)
			return rooms[i].name;
	}
	return Common::U32String();
}

bool GuideSidecar::parse(const Common::String &json, Common::String &error) {
	*this = GuideSidecar();

	Common::JSONValue *root = parseFile(json, error);
	if (!root)
		return false;

	Reader reader(error);
	game = reader.string(root, "game", "");

	Common::JSONValue *match = reader.object(root, "match", "");
	engine = reader.string(match, "engine", "match.");
	gameId = reader.string(match, "gameid", "match.");
	file = reader.string(match, "file", "match.");
	fileSize = reader.integer(reader.find(match, "size"), "match.size", 0, 0x7fffffff);
	fileMD5 = reader.string(match, "md5", "match.");

	theme = reader.find(root, "theme") ? reader.string(root, "theme", "") : Common::String("default");
	if (!reader.failed() && !isPlainGuideName(theme))
		reader.fail("theme", "may only have letters, digits, - and _");

	IdSet roomIds;
	Common::JSONArray values = reader.list(root, "rooms", "");
	for (uint i = 0; i < values.size() && !reader.failed(); i++) {
		GuideRoom room;
		room.id = reader.uniqueId(values[i], roomIds, place("rooms", i));
		room.name = reader.text(values[i], "name", place("rooms", i));
		rooms.push_back(room);
	}

	IdSet tipIds;
	values = reader.list(root, "tips", "");
	for (uint i = 0; i < values.size() && !reader.failed(); i++) {
		const Common::String where = place("tips", i);
		GuideTip tip;
		tip.id = reader.uniqueId(values[i], tipIds, where);
		tip.room = reader.knownRoom(values[i], roomIds, where);
		tip.showWhen = reader.conditions(values[i], "showWhen", where);
		const Common::JSONArray steps = reader.list(values[i], "steps", where);
		if (steps.empty() || steps.size() > 3)
			reader.fail(where + "steps", "must have one to three texts");
		for (uint j = 0; j < steps.size() && !reader.failed(); j++) {
			if (!steps[j]->isString() || steps[j]->asString().empty())
				reader.fail(where + "steps", "must be texts, and not empty");
			else
				tip.steps.push_back(Common::U32String(steps[j]->asString(), Common::kUtf8));
		}
		tips.push_back(tip);
	}

	if (!reader.failed() && reader.find(root, "map")) {
		Common::JSONValue *map = reader.object(root, "map", "");
		const Common::Array<int> size = reader.numbers(reader.find(map, "size"), 2, 0x3fff, "map.size");
		mapSize = Common::Point(size[0], size[1]);
		if (size[0] == 0 || size[1] == 0)
			reader.fail("map.size", "can't be zero");

		IdSet mapped;
		values = reader.list(map, "areas", "map.");
		for (uint i = 0; i < values.size() && !reader.failed(); i++) {
			const Common::String where = place("map.areas", i);
			GuideMapArea area;
			area.room = reader.knownRoom(values[i], roomIds, where);
			if (!reader.failed() && mapped.contains(area.room))
				reader.fail(where + "room", "is on the map twice");
			mapped[area.room] = true;

			const Common::JSONArray corners = reader.list(values[i], "shape", where);
			if (corners.size() < 3)
				reader.fail(where + "shape", "needs three corners or more");
			for (uint j = 0; j < corners.size() && !reader.failed(); j++) {
				const Common::Array<int> corner = reader.numbers(corners[j], 2, 0x3fff, where + "shape");
				if (corner[0] > mapSize.x || corner[1] > mapSize.y)
					reader.fail(where + "shape", "goes outside the map");
				area.shape.push_back(Common::Point(corner[0], corner[1]));
			}
			area.unlockedWhen = reader.conditions(values[i], "unlockedWhen", where);
			mapAreas.push_back(area);
		}
	}

	// The two lists of objects share their ids, as found ones are saved by id
	IdSet objectIds;
	readObjects(reader, root, "findIt", false, roomIds, objectIds, findIt);
	readObjects(reader, root, "findItGameWide", true, roomIds, objectIds, findItGameWide);
	if (!reader.failed() && reader.find(root, "screen")) {
		const Common::Array<int> size = reader.numbers(reader.find(root, "screen"), 2, 0x3fff, "screen");
		if (size[0] == 0 || size[1] == 0)
			reader.fail("screen", "can't be zero");
		screen = Common::Point(size[0], size[1]);
	}

	IdSet factIds;
	values = reader.list(root, "facts", "");
	for (uint i = 0; i < values.size() && !reader.failed(); i++) {
		GuideFact fact;
		fact.id = reader.uniqueId(values[i], factIds, place("facts", i));
		fact.room = reader.knownRoom(values[i], roomIds, place("facts", i));
		fact.text = reader.text(values[i], "text", place("facts", i));
		facts.push_back(fact);
	}

	if (!reader.failed() && reader.find(root, "speedPlay")) {
		Common::JSONValue *speed = reader.object(root, "speedPlay", "");
		speedPlay = true;
		if (reader.find(speed, "targetMinutes"))
			targetTime = (uint32)reader.integer(reader.find(speed, "targetMinutes"), "speedPlay.targetMinutes", 1, 6000) * 60000;
	}

	IdSet badgeIds;
	values = reader.list(root, "badges", "");
	for (uint i = 0; i < values.size() && !reader.failed(); i++) {
		GuideBadge badge;
		badge.id = reader.uniqueId(values[i], badgeIds, place("badges", i));
		badge.rule = readRule(reader, values[i], *this, place("badges", i));
		badge.name = reader.text(values[i], "name", place("badges", i));
		badges.push_back(badge);
	}

	delete root;

	if (reader.failed()) {
		// The error may be this object's caller's only clue: keep it
		*this = GuideSidecar();
		return false;
	}
	return true;
}

//
// Themes
//

// The launcher's palette (theme/tvapp in the app's own repository)
GuideTheme::GuideTheme()
	: panel{58, 36, 58}, border{120, 84, 120}, text{250, 250, 250}, heading{215, 196, 129},
	  tab{89, 46, 89}, tabText{250, 250, 250}, focus{148, 166, 10}, focusText{42, 26, 42} {
}

static double luminance(const GuideTheme::Color &color) {
	const byte channels[3] = { color.r, color.g, color.b };
	const double weights[3] = { 0.2126, 0.7152, 0.0722 };
	double sum = 0;
	for (int i = 0; i < 3; i++) {
		const double value = channels[i] / 255.0;
		sum += weights[i] * (value <= 0.03928 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4));
	}
	return sum;
}

/** Whether text stands out by 4.5 to 1, the usual rule for readable text. */
static bool isReadable(const GuideTheme::Color &text, const GuideTheme::Color &background) {
	const double a = luminance(text) + 0.05, b = luminance(background) + 0.05;
	return MAX(a, b) / MIN(a, b) >= 4.5;
}

static bool parseColor(const Common::String &value, GuideTheme::Color &color) {
	if (value.size() != 7 || value[0] != '#')
		return false;
	uint number = 0;
	for (uint i = 1; i < 7; i++) {
		if (!Common::isXDigit(value[i]))
			return false;
		const char c = value[i];
		number = number * 16 + (Common::isDigit(c) ? c - '0' : (c | 0x20) - 'a' + 10);
	}
	color.r = number >> 16;
	color.g = number >> 8;
	color.b = number;
	return true;
}

bool GuideTheme::parse(const Common::String &json, Common::String &error) {
	Common::JSONValue *root = parseFile(json, error);
	if (!root)
		return false;

	GuideTheme theme;
	Reader reader(error);
	const struct {
		const char *key;
		Color *color;
	} colors[] = {
		{ "panel", &theme.panel }, { "border", &theme.border }, { "text", &theme.text },
		{ "heading", &theme.heading }, { "tab", &theme.tab }, { "tabText", &theme.tabText },
		{ "focus", &theme.focus }, { "focusText", &theme.focusText }
	};
	for (uint i = 0; i < ARRAYSIZE(colors); i++) {
		if (reader.find(root, colors[i].key) && !parseColor(reader.string(root, colors[i].key, ""), *colors[i].color))
			reader.fail(colors[i].key, "must be a color such as #3a243a");
	}
	if (!isReadable(theme.text, theme.panel) || !isReadable(theme.heading, theme.panel))
		reader.fail("text", "is too close to the panel's color to read");
	if (!isReadable(theme.tabText, theme.tab) || !isReadable(theme.focusText, theme.focus))
		reader.fail("tabText", "is too close to its background to read");

	if (reader.find(root, "header")) {
		theme.header = reader.string(root, "header", "");
		if (!reader.failed() && (!theme.header.hasSuffix(".png") || !isPlainGuideName(theme.header.substr(0, theme.header.size() - 4))))
			reader.fail("header", "must be a PNG file beside the theme");
	}
	delete root;

	if (reader.failed())
		return false;
	*this = theme;
	return true;
}

} // End of namespace GUI
