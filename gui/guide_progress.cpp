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

#include "gui/guide_progress.h"

#include "common/algorithm.h"
#include "common/formats/json.h"

namespace GUI {

const char *const GuideProgress::kSetNames[kSetCount] = { "visited", "opened", "found", "badges" };

bool GuideProgress::add(uint set, const Common::String &id) {
	if (_sets[set].contains(id))
		return false;
	_sets[set][id] = true;
	return true;
}

bool GuideProgress::setUnaided(bool unaided) {
	if (_unaided == unaided)
		return false;
	_unaided = unaided;
	return true;
}

bool GuideProgress::addTime(uint32 time) {
	uint place = 0;
	while (place < _bestTimes.size() && _bestTimes[place] <= time)
		place++;
	_bestTimes.insert_at(place, time);
	if (_bestTimes.size() > kMaxTimes)
		_bestTimes.resize(kMaxTimes);
	return place == 0;
}

Common::String GuideProgress::write() const {
	Common::JSONObject root;
	root["format"] = new Common::JSONValue((long long int)1);
	for (uint i = 0; i < kSetCount; i++) {
		Common::Array<Common::String> ids;
		for (Set::const_iterator it = _sets[i].begin(); it != _sets[i].end(); ++it)
			ids.push_back(it->_key);
		Common::sort(ids.begin(), ids.end());

		Common::JSONArray list;
		for (uint j = 0; j < ids.size(); j++)
			list.push_back(new Common::JSONValue(ids[j]));
		root[kSetNames[i]] = new Common::JSONValue(list);
	}

	root["unaided"] = new Common::JSONValue(_unaided);
	Common::JSONArray times;
	for (uint i = 0; i < _bestTimes.size(); i++)
		times.push_back(new Common::JSONValue((long long int)_bestTimes[i]));
	root["bestTimes"] = new Common::JSONValue(times);

	const Common::JSONValue value(root);
	return Common::JSON::stringify(&value);
}

bool GuideProgress::parse(const Common::String &json) {
	Common::JSONValue *root = Common::JSON::parse(json);
	bool good = root && root->isObject() && root->hasChild("format") &&
		root->child("format")->isIntegerNumber() && root->child("format")->asIntegerNumber() == 1;

	// Anything may be missing, as from a file of an older version
	GuideProgress read;
	for (uint i = 0; i < kSetCount && good; i++) {
		if (!root->hasChild(kSetNames[i]))
			continue;
		if (!root->child(kSetNames[i])->isArray()) {
			good = false;
			break;
		}
		const Common::JSONArray &list = root->child(kSetNames[i])->asArray();
		for (uint j = 0; j < list.size() && good; j++) {
			good = list[j]->isString();
			if (good)
				read.add(i, list[j]->asString());
		}
	}

	if (good && root->hasChild("unaided")) {
		good = root->child("unaided")->isBool();
		if (good)
			read._unaided = root->child("unaided")->asBool();
	}

	if (good && root->hasChild("bestTimes")) {
		good = root->child("bestTimes")->isArray();
		const Common::JSONArray times = good ? root->child("bestTimes")->asArray() : Common::JSONArray();
		for (uint i = 0; i < times.size() && good; i++) {
			good = times[i]->isIntegerNumber() && times[i]->asIntegerNumber() >= 0 && times[i]->asIntegerNumber() <= 0x7fffffff;
			if (good)
				read.addTime((uint32)times[i]->asIntegerNumber());
		}
	}
	delete root;

	if (good)
		*this = read;
	return good;
}

} // End of namespace GUI
