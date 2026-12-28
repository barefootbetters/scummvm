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
#include "common/file.h"
#include "common/textconsole.h"
#include "detectivebarbie/names.h"

namespace DetectiveBarbie {

void Names::load() {
	loadFile("pinames.lst", _list);
	_count = _list.size() < 4 ? 0 : MIN<int>(READ_LE_UINT32(&_list[0]), (_list.size() - 4) / kEntrySize);
	if (!_count)
		error("There are no names in pinames.lst");
}

Common::String Names::name(int index) const {
	const char *p = (const char *)&_list[4 + index * kEntrySize];
	return Common::String(p, Common::strnlen(p, kEntrySize));
}

int Names::find(const Common::String &start) const {
	int low = 0, high = _count;
	while (low < high) {
		const int middle = (low + high) / 2;
		if (name(middle) < start)
			low = middle + 1;
		else
			high = middle;
	}
	return low < _count && name(low).hasPrefix(start) ? low : -1;
}

// The index has the names in groups, by their first two letters
bool Names::recording(const Common::String &name, Bytes &wpk) const {
	enum { kRecordSize = 28 };
	Bytes index;
	loadFile("pinames.hix", index);
	const uint32 groups = READ_LE_UINT32(&index[0]);
	const byte *pairs = &index[4], *starts = pairs + groups * 2, *counts = starts + groups * 4, *records = counts + groups * 4;
	const byte *end = &index[0] + index.size();
	for (uint32 i = 0; i < groups; i++) {
		if (name.size() < 2 || pairs[i * 2] != (byte)name[0] || pairs[i * 2 + 1] != (byte)name[1])
			continue;
		const byte *p = records + READ_LE_UINT32(starts + i * 4) * kRecordSize;
		for (uint32 n = READ_LE_UINT32(counts + i * 4); n && p + kRecordSize <= end; n--, p += kRecordSize) {
			if (name != Common::String((const char *)p, Common::strnlen((const char *)p, kEntrySize)))
				continue;
			Common::File sounds;
			if (!sounds.open("pinames.hug"))
				return false;
			wpk.resize(READ_LE_UINT32(p + 24));
			sounds.seek(READ_LE_UINT32(p + 20));
			return !wpk.empty() && sounds.read(&wpk[0], wpk.size()) == wpk.size();
		}
	}
	return false;
}

Common::String Names::display(const Common::String &name) {
	Common::String out(name);
	for (uint i = 0; i < out.size(); i++) {
		if (!i || out[i - 1] == ' ' || out[i - 1] == '-')
			out.setChar(toupper(out[i]), i);
	}
	return out;
}

} // End of namespace DetectiveBarbie
