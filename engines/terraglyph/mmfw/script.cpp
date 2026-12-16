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

#include "common/debug.h"
#include "common/endian.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/stream.h"
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/script.h"

namespace Terraglyph {

// The scripts' block, as Jinx's Scooby.exe reads it (0x41A180), little-endian:
//   u16  version, 12
//   u16  the strings' Mac script, -1 for none (0x419820)
//   u16  Unknown
//   u32  base: the first object a negative reference reaches (0x419DB0)
//   u32  how many objects it reaches
//   u16  ID offset, added to a reference's archive ID (0x419DB0)
//   u16  T, the types; T x u16, each type's record size
//   names: u16 count, u32 length, count x u32 offsets, length bytes of
//          NUL-ended names (the types')
//   N x u32 each object's record count; N x u16 each object's type
//   names, as above (the objects')
// The block ends at the first member. See docs/formats/mmfw-scripts.md.
static const uint16 kVersion = 12;

// Object fields are split into an archive ID and an index by this (0x419DB0).
static const uint32 kObjectsPerId = 0x7FFF;

static const uint kApplicationFields = 51;

namespace {

/** Reads the block with every field checked against its end. */
class BlockReader {
public:
	BlockReader(const Common::Array<byte> &block) : _block(block), _pos(0), _fault() {}

	bool has(uint32 bytes) {
		if (!_fault.empty())
			return false;
		if (bytes > _block.size() - _pos) {
			_fault = Common::String::format("the block's field at 0x%x (%u bytes) runs past its end 0x%x", _pos, bytes, _block.size());
			return false;
		}
		return true;
	}
	uint16 u16() {
		if (!has(2))
			return 0;
		_pos += 2;
		return READ_LE_UINT16(&_block[_pos - 2]);
	}
	uint32 u32() {
		if (!has(4))
			return 0;
		_pos += 4;
		return READ_LE_UINT32(&_block[_pos - 4]);
	}
	const byte *take(uint32 bytes) {
		if (!has(bytes) || bytes == 0)
			return nullptr;
		_pos += bytes;
		return &_block[_pos - bytes];
	}

	// A count, a length, the offsets and the NUL-ended names.
	bool names(const char *what, Common::Array<Common::String> &out) {
		const uint16 count = u16();
		const uint32 length = u32();
		if (!has(4 * (uint32)count) || !has(4 * (uint32)count + length)) {
			if (_fault.hasPrefix("the block's"))
				_fault = Common::String::format("the %u %s names (%u bytes) run past the block", count, what, length);
			return false;
		}
		const byte *table = take(4 * count);
		const byte *text = take(length);
		out.resize(count);
		for (uint i = 0; i < count; i++) {
			const uint32 o = READ_LE_UINT32(table + 4 * i);
			const byte *z = o < length ? (const byte *)memchr(text + o, 0, length - o) : nullptr;
			if (!z) {
				_fault = Common::String::format("%s name %u at offset %u doesn't end inside the names", what, i, o);
				return false;
			}
			out[i] = Common::String((const char *)text + o, z - (text + o));
		}
		return true;
	}

	uint32 pos() const { return _pos; }
	const Common::String &fault() const { return _fault; }

private:
	const Common::Array<byte> &_block;
	uint32 _pos;
	Common::String _fault;
};

} // End of anonymous namespace

bool MmfwScripts::open() {
	const char *fn = _archive.getFileName().c_str();
	if (_archive.getTag() != "Scripts") {
		warning("MMFW %s: a %s archive, not scripts", fn, _archive.getTag().c_str());
		return false;
	}
	Common::Array<byte> block;
	if (!_archive.readTypeBlock(block)) {
		warning("MMFW %s: cannot read the scripts' block", fn);
		return false;
	}

	Common::String fault = readBlock(block);
	if (fault.empty())
		fault = checkObjects();
	if (fault.empty())
		fault = checkReferences();
	if (!fault.empty()) {
		warning("MMFW %s: %s", fn, fault.c_str());
		_objects.clear();
		_data.clear();
		_byName.clear();
		return false;
	}
	debugC(1, kDebugResource, "MMFW %s: %u objects of %u types, base %u", fn, _objects.size(), _typeNames.size(), _base);
	return true;
}

Common::String MmfwScripts::readBlock(const Common::Array<byte> &block) {
	BlockReader r(block);
	const uint16 version = r.u16();
	if (!r.fault().empty())
		return r.fault();
	if (version != kVersion)
		return Common::String::format("the scripts' block's version is %u, not %u", version, kVersion);
	r.u16(); // the strings' script: all three titles have none
	r.u16();
	_base = r.u32();
	_reach = r.u32();
	_idOffset = r.u16();
	const uint16 types = r.u16();
	const byte *sizes = r.take(2 * (uint32)types);
	if (!r.fault().empty())
		return r.fault();
	_typeSizes.resize(types);
	for (uint t = 0; t < types; t++)
		_typeSizes[t] = READ_LE_UINT16(sizes + 2 * t);
	if (!r.names("type", _typeNames))
		return r.fault();
	if (_typeNames.size() != types)
		return Common::String::format("%u type names for %u types", _typeNames.size(), types);

	const uint32 n = _archive.getMemberCount();
	const byte *counts = r.take(4 * n);
	const byte *kinds = r.take(2 * n);
	Common::Array<Common::String> names;
	if (!r.names("object", names))
		return r.fault();
	if (names.size() != n)
		return Common::String::format("%u object names for %u members", names.size(), n);
	if (r.pos() != block.size())
		return Common::String::format("the scripts' block ends at 0x%x of its 0x%x bytes, not at the first member", r.pos(), block.size());
	if (n == 0 || (uint64)_base + _reach - 1 != n - 1)
		return Common::String::format("references reach objects %u to %u, but the last object is %d", _base, (uint32)(_base + _reach - 1), (int)n - 1);

	_objects.resize(n);
	const uint32 first = _archive.getMemberAt(0).offset;
	for (uint32 i = 0; i < n; i++) {
		Object &o = _objects[i];
		o.name = names[i];
		o.records = READ_LE_UINT32(counts + 4 * i);
		o.type = READ_LE_UINT16(kinds + 2 * i);
		o.offset = _archive.getMemberAt(i).offset - first;
		o.size = _archive.getMemberAt(i).size;
		o.strings = 0;
		if (!_byName.contains(o.name))
			_byName[o.name] = i;
	}
	return Common::String();
}

Common::String MmfwScripts::checkObjects() {
	// Every object's type before any size, then every size before reading
	// a member, so each fault is reported by its own check.
	for (uint i = 0; i < _objects.size(); i++) {
		if (_objects[i].type >= _typeNames.size())
			return Common::String::format("object %u (%s) has type %u, past the %u types", i, _objects[i].name.c_str(), _objects[i].type, _typeNames.size());
	}
	for (uint i = 0; i < _objects.size(); i++) {
		const Object &o = _objects[i];
		const uint64 records = (uint64)o.records * _typeSizes[o.type];
		if (records > o.size)
			return Common::String::format("object %u (%s): %u records of %u bytes don't fit its %u bytes", i, o.name.c_str(), o.records, _typeSizes[o.type], o.size);
		const Common::String &type = _typeNames[o.type];
		if (records < o.size && type != "Animation" && type != "SceneSplashScreen")
			return Common::String::format("object %u (%s): %u bytes after its records, which a %s doesn't have", i, o.name.c_str(), (uint32)(o.size - records), type.c_str());
		if (records == o.size && type == "Animation")
			return Common::String::format("object %u (%s): an Animation without its name", i, o.name.c_str());
	}

	// Every member, in one array.
	const uint32 first = _archive.getMemberAt(0).offset;
	const MmfwArchive::Member &last = _archive.getMemberAt(_objects.size() - 1);
	_data.resize(last.offset + last.size - first);
	for (uint i = 0; i < _objects.size(); i++) {
		const Object &o = _objects[i];
		if (o.size == 0)
			continue;
		Common::SeekableReadStream *s = _archive.createReadStreamAt(i);
		const bool ok = s && s->read(&_data[o.offset], o.size) == o.size;
		delete s;
		if (!ok)
			return Common::String::format("object %u (%s): cannot read its %u bytes", i, o.name.c_str(), o.size);
	}

	// The strings after the records: whole, non-empty and NUL-ended; one,
	// its name, after an Animation's.
	for (uint i = 0; i < _objects.size(); i++) {
		Object &o = _objects[i];
		uint32 p = o.offset + o.records * _typeSizes[o.type];
		const uint32 end = o.offset + o.size;
		while (p < end) {
			const byte *z = (const byte *)memchr(&_data[p], 0, end - p);
			if (!z)
				return Common::String::format("object %u (%s): a string after its records isn't NUL-ended", i, o.name.c_str());
			if (z == &_data[p])
				return Common::String::format("object %u (%s): an empty string after its records", i, o.name.c_str());
			o.strings++;
			p = z - &_data[0] + 1;
		}
		if (_typeNames[o.type] == "Animation" && o.strings != 1)
			return Common::String::format("object %u (%s): %u strings after an Animation's records, not 1", i, o.name.c_str(), o.strings);
	}
	return Common::String();
}

Common::String MmfwScripts::checkReferences() const {
	// The object fields of the mapped types, each to the type the game's
	// code expects of it, or to any object.
	for (uint i = 0; i < _objects.size(); i++) {
		const Object &o = _objects[i];
		const Common::String &type = _typeNames[o.type];
		Common::Array<uint16> offsets;
		Common::Array<const char *> wanted;
		if (type == "MummyApplication") {
			if (_typeSizes[o.type] < 4 * kApplicationFields)
				return Common::String::format("object %u (%s): a MummyApplication of %u bytes, not %u", i, o.name.c_str(), _typeSizes[o.type], 4 * kApplicationFields);
			for (uint k = 0; k < kApplicationFields; k++) {
				offsets.push_back(4 * k);
				wanted.push_back(4 * k == kApplicationMainMenu ? "MainMenuScene" : nullptr);
			}
		} else if (type == "MainMenuScene") {
			if (_typeSizes[o.type] < 20)
				return Common::String::format("object %u (%s): a MainMenuScene of %u bytes, not 20", i, o.name.c_str(), _typeSizes[o.type]);
			offsets.push_back(16);
			wanted.push_back("ThreeStateButton");
		}
		for (uint r = 0; r < o.records; r++) {
			for (uint k = 0; k < offsets.size(); k++) {
				const int32 v = (int32)READ_LE_UINT32(getRecord(i, r) + offsets[k]);
				if (v == 0)
					continue;
				const int target = resolveObject(v);
				if (target < 0)
					return Common::String::format("object %u (%s): record %u at %u: reference %d is past the last object %u, or in another archive",
					                              i, o.name.c_str(), r, offsets[k], v, _objects.size() - 1);
				if (wanted[k] && _typeNames[_objects[target].type] != wanted[k])
					return Common::String::format("object %u (%s): record %u at %u: reference %d is object %d, a %s, not a %s",
					                              i, o.name.c_str(), r, offsets[k], v, target, _typeNames[_objects[target].type].c_str(), wanted[k]);
			}
		}
	}

	// The record sizes the readers below assume.
	static const struct { const char *type; uint16 size; } kSizes[] = {
		{ "ThreeStateButton", 26 }, { "Picture", 10 }, { "Sound", 4 }
	};
	for (uint t = 0; t < _typeNames.size(); t++) {
		for (uint k = 0; k < ARRAYSIZE(kSizes); k++) {
			if (_typeNames[t] == kSizes[k].type && _typeSizes[t] != kSizes[k].size)
				return Common::String::format("type %s has %u-byte records, not %u", kSizes[k].type, _typeSizes[t], kSizes[k].size);
		}
	}
	return Common::String();
}

int MmfwScripts::findObject(const Common::String &name) const {
	uint index;
	return _byName.tryGetVal(name, index) ? (int)index : -1;
}

const byte *MmfwScripts::getRecord(uint index, uint record) const {
	const Object &o = _objects[index];
	return &_data[o.offset + record * _typeSizes[o.type]];
}

int MmfwScripts::resolveObject(int32 value) const {
	if (value == 0)
		return -1;
	const uint64 g = value < 0 ? (uint64)_base + (uint64)(-(int64)value) - 1 : (uint64)value - 1;
	const uint64 id = g / kObjectsPerId + _idOffset;
	const uint64 index = g % kObjectsPerId;
	if (id != _archive.getArchiveId() || index >= _objects.size())
		return -1;
	return (int)index;
}

int MmfwScripts::getRoot() const {
	return _archive.getArchiveId() == 0 && !_objects.empty() ? 0 : -1;
}

bool MmfwScripts::getMainMenuScene(uint index, MainMenuScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "MainMenuScene" || _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.music.value = READ_LE_UINT32(r + 4);
	scene.sounds[0].value = READ_LE_UINT32(r + 8);
	scene.sounds[1].value = READ_LE_UINT32(r + 12);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 16));
	return true;
}

bool MmfwScripts::getButtons(uint index, Common::Array<ThreeStateButton> &buttons) const {
	buttons.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "ThreeStateButton")
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		ThreeStateButton b;
		b.id = READ_LE_UINT32(r);
		b.layer = READ_LE_UINT16(r + 4);
		b.x = (int16)READ_LE_UINT16(r + 6);
		b.y = (int16)READ_LE_UINT16(r + 8);
		b.pictures[0].value = READ_LE_UINT32(r + 10);
		b.pictures[1].value = READ_LE_UINT32(r + 18);
		b.pictures[2].value = READ_LE_UINT32(r + 14);
		b.cursor = READ_LE_UINT32(r + 22);
		buttons.push_back(b);
	}
	return true;
}

bool MmfwScripts::getPictures(uint index, Common::Array<Picture> &pictures) const {
	pictures.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Picture")
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		Picture p;
		p.picture.value = READ_LE_UINT32(r);
		p.x = (int16)READ_LE_UINT16(r + 4);
		p.y = (int16)READ_LE_UINT16(r + 6);
		p.layer = READ_LE_UINT16(r + 8);
		pictures.push_back(p);
	}
	return true;
}

bool MmfwScripts::getSounds(uint index, Common::Array<Resource> &sounds) const {
	sounds.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Sound")
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		Resource s;
		s.value = READ_LE_UINT32(getRecord(index, i));
		sounds.push_back(s);
	}
	return true;
}

bool MmfwScripts::getCursorSet(uint index, Common::Array<int> &cursors) const {
	cursors.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "CursorSet" || _typeSizes[_objects[index].type] < 4)
		return false;
	for (uint i = 0; i < _objects[index].records; i++)
		cursors.push_back(resolveObject((int32)READ_LE_UINT32(getRecord(index, i))));
	return true;
}

bool MmfwScripts::getCursor(uint index, Cursor &cursor) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Cursor" || _typeSizes[_objects[index].type] < 20 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	cursor.id = READ_LE_UINT32(r);
	cursor.hotX = (int16)READ_LE_UINT16(r + 4);
	cursor.hotY = (int16)READ_LE_UINT16(r + 6);
	cursor.frameTime = READ_LE_UINT32(r + 8);
	cursor.pictures = resolveObject((int32)READ_LE_UINT32(r + 12));
	cursor.field10 = READ_LE_UINT32(r + 16);
	return true;
}

bool MmfwScripts::getRawPictures(uint index, Common::Array<Resource> &pictures) const {
	pictures.clear();
	if (index >= _objects.size() || _typeSizes[_objects[index].type] < 4)
		return false;
	const Common::String &type = _typeNames[_objects[index].type];
	// Case File #1 names the same 4-byte list PictureList.
	if (type != "RawPicture" && type != "PictureList")
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		Resource p;
		p.value = READ_LE_UINT32(getRecord(index, i));
		pictures.push_back(p);
	}
	return true;
}

bool MmfwScripts::getQuitScene(uint index, QuitScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "QuitScene" || _typeSizes[_objects[index].type] < 20 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.field4.value = READ_LE_UINT32(r + 4);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 8));
	scene.animation = resolveObject((int32)READ_LE_UINT32(r + 12));
	scene.exitScene = READ_LE_UINT32(r + 16);
	return true;
}

bool MmfwScripts::getSoundScene(uint index, SoundScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "SoundScene" || _typeSizes[_objects[index].type] < 32 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.field4.value = READ_LE_UINT32(r + 4);
	scene.effects.value = READ_LE_UINT32(r + 8);
	scene.dialog.value = READ_LE_UINT32(r + 12);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 16));
	for (uint k = 0; k < 3; k++)
		scene.sliders[k] = resolveObject((int32)READ_LE_UINT32(r + 20 + 4 * k));
	return true;
}

bool MmfwScripts::getSlider(uint index, Slider &slider) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Slider" || _typeSizes[_objects[index].type] < 18 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	slider.layer = READ_LE_UINT16(r);
	slider.x0 = (int16)READ_LE_UINT16(r + 2);
	slider.y0 = (int16)READ_LE_UINT16(r + 4);
	slider.x1 = (int16)READ_LE_UINT16(r + 6);
	slider.y1 = (int16)READ_LE_UINT16(r + 8);
	slider.knob.value = READ_LE_UINT32(r + 10);
	slider.cursor = READ_LE_UINT32(r + 14);
	return true;
}

bool MmfwScripts::getSignInScene(uint index, SignInScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "SignInScene" || _typeSizes[_objects[index].type] < 56 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.music.value = READ_LE_UINT32(r + 4);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 8));
	scene.name = resolveObject((int32)READ_LE_UINT32(r + 12));
	scene.list = resolveObject((int32)READ_LE_UINT32(r + 16));
	scene.letters = resolveObject((int32)READ_LE_UINT32(r + 20));
	scene.click.value = READ_LE_UINT32(r + 24);
	for (uint k = 0; k < kSignInLines; k++)
		scene.lines[k].value = READ_LE_UINT32(r + 28 + 4 * k);
	scene.idleTime = READ_LE_UINT32(r + 52);
	return true;
}

bool MmfwScripts::getLetters(uint index, Common::Array<Letter> &letters) const {
	letters.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Letter" || _typeSizes[_objects[index].type] < 8)
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		Letter l;
		l.id = READ_LE_UINT32(r);
		l.picture.value = READ_LE_UINT32(r + 4);
		letters.push_back(l);
	}
	return true;
}

bool MmfwScripts::getTextDisplay(uint index, TextDisplay &display) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "TextDisplay" || _typeSizes[_objects[index].type] < 10 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	display.layer = READ_LE_UINT16(r);
	display.x = (int16)READ_LE_UINT16(r + 2);
	display.y = (int16)READ_LE_UINT16(r + 4);
	display.font = resolveObject((int32)READ_LE_UINT32(r + 6));
	return true;
}

bool MmfwScripts::getListRows(uint index, Common::Array<ListRow> &rows) const {
	rows.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "SelectableTextDisplay" || _typeSizes[_objects[index].type] < 22)
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		ListRow row;
		row.layer = READ_LE_UINT16(r);
		row.x = (int16)READ_LE_UINT16(r + 2);
		row.y = (int16)READ_LE_UINT16(r + 4);
		row.font = resolveObject((int32)READ_LE_UINT32(r + 6));
		row.highlightFont = resolveObject((int32)READ_LE_UINT32(r + 10));
		row.bar.value = READ_LE_UINT32(r + 14);
		row.barX = (int16)READ_LE_UINT16(r + 18);
		row.barY = (int16)READ_LE_UINT16(r + 20);
		rows.push_back(row);
	}
	return true;
}

bool MmfwScripts::getLetterMap(uint index, Common::Array<LetterMapEntry> &map) const {
	map.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "CharacterToLetterMap" || _typeSizes[_objects[index].type] < 6)
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		LetterMapEntry e;
		e.character = r[0];
		e.field1 = r[1];
		e.id = READ_LE_UINT32(r + 2);
		map.push_back(e);
	}
	return true;
}

bool MmfwScripts::getLevelScene(uint index, LevelScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "LevelScene" || _typeSizes[_objects[index].type] < 24 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.music.value = READ_LE_UINT32(r + 4);
	for (uint k = 0; k < 3; k++)
		scene.voices[k].value = READ_LE_UINT32(r + 8 + 4 * k);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 20));
	return true;
}

bool MmfwScripts::getObjectList(uint index, const char *type, Common::Array<int> &objects) const {
	objects.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != type || _typeSizes[_objects[index].type] < 10)
		return false;
	for (uint i = 0; i < _objects[index].records; i++)
		objects.push_back(resolveObject((int32)READ_LE_UINT32(getRecord(index, i) + 2)));
	return true;
}

bool MmfwScripts::getClueInformation(uint index, ClueInformation &clue) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "ClueInformation" || _typeSizes[_objects[index].type] < 32 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	clue.id = (int32)READ_LE_UINT32(r);
	clue.suspect = (int32)READ_LE_UINT32(r + 4);
	clue.pictures[0].value = READ_LE_UINT32(r + 8);
	clue.pictures[1].value = READ_LE_UINT32(r + 16);
	clue.pictures[2].value = READ_LE_UINT32(r + 12);
	clue.text = resolveObject((int32)READ_LE_UINT32(r + 20));
	clue.voice.value = READ_LE_UINT32(r + 24);
	clue.rule = (int32)READ_LE_UINT32(r + 28);
	return true;
}

bool MmfwScripts::getSuspectInformation(uint index, SuspectInformation &suspect) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "SuspectInformation" || _typeSizes[_objects[index].type] < 12 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	suspect.id = (int32)READ_LE_UINT32(r);
	suspect.button = (int32)READ_LE_UINT32(r + 4);
	suspect.voice.value = READ_LE_UINT32(r + 8);
	return true;
}

bool MmfwScripts::getSuspectsScene(uint index, SuspectsScene &scene) const {
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "SuspectsAndCluesScene" || _typeSizes[_objects[index].type] < 32 ||
	    _objects[index].records < 1)
		return false;
	const byte *r = getRecord(index, 0);
	scene.background.value = READ_LE_UINT32(r);
	scene.music.value = READ_LE_UINT32(r + 4);
	scene.arrival.value = READ_LE_UINT32(r + 8);
	scene.finalArrival.value = READ_LE_UINT32(r + 12);
	scene.buttons = resolveObject((int32)READ_LE_UINT32(r + 16));
	scene.idle = resolveObject((int32)READ_LE_UINT32(r + 20));
	scene.finalIdle = resolveObject((int32)READ_LE_UINT32(r + 24));
	scene.idleTime = READ_LE_UINT32(r + 28);
	return true;
}

bool MmfwScripts::getAnimationSteps(uint index, Common::Array<AnimationStep> &steps) const {
	steps.clear();
	if (index >= _objects.size() || _typeNames[_objects[index].type] != "Animation" || _typeSizes[_objects[index].type] != 10)
		return false;
	for (uint i = 0; i < _objects[index].records; i++) {
		const byte *r = getRecord(index, i);
		AnimationStep s;
		s.op = READ_LE_UINT16(r);
		for (uint k = 0; k < 4; k++)
			s.v[k] = (int16)READ_LE_UINT16(r + 2 + 2 * k);
		s.u = READ_LE_UINT32(r + 2);
		steps.push_back(s);
	}
	return true;
}

Common::Array<MmfwScripts::ResourceField> MmfwScripts::getResourceFields(const Common::String &type) {
	Common::Array<ResourceField> f;
	ResourceField x;
	if (type == "MainMenuScene") {
		static const uint16 kOffsets[] = { 0, 4, 8, 12 };
		for (uint k = 0; k < ARRAYSIZE(kOffsets); k++) {
			x.offset = kOffsets[k];
			x.picture = k == 0;
			f.push_back(x);
		}
	} else if (type == "ThreeStateButton") {
		static const uint16 kOffsets[] = { 10, 14, 18 };
		for (uint k = 0; k < ARRAYSIZE(kOffsets); k++) {
			x.offset = kOffsets[k];
			x.picture = true;
			f.push_back(x);
		}
	} else if (type == "Picture" || type == "Sound") {
		x.offset = 0;
		x.picture = type == "Picture";
		f.push_back(x);
	}
	return f;
}

const MmfwArchive *MmfwScripts::findResource(const Common::Array<const MmfwArchive *> &archives, Resource resource, bool picture) {
	if (resource.isNone())
		return nullptr;
	for (const MmfwArchive *a : archives) {
		if (a->getTag() == (picture ? "Pictures" : "Sounds") && a->getArchiveId() == resource.getArchiveId())
			return resource.getMember() < a->getMemberCount() ? a : nullptr;
	}
	return nullptr;
}

uint MmfwScripts::checkScripts(const Common::Array<const MmfwArchive *> &archives) const {
	const char *fn = _archive.getFileName().c_str();
	uint failed = 0, landed = 0, none = 0;
	for (uint i = 0; i < _objects.size(); i++) {
		const Object &o = _objects[i];
		const Common::String &type = _typeNames[o.type];

		// The object fields were checked by open(); count them here.
		if (type == "MummyApplication" || type == "MainMenuScene") {
			const uint fields = type == "MummyApplication" ? kApplicationFields : 1;
			for (uint r = 0; r < o.records; r++) {
				for (uint k = 0; k < fields; k++) {
					const uint offset = type == "MummyApplication" ? 4 * k : 16;
					if (READ_LE_UINT32(getRecord(i, r) + offset) == 0)
						none++;
					else
						landed++;
				}
			}
		}

		Common::String fault;
		const Common::Array<ResourceField> fields = getResourceFields(type);
		for (uint r = 0; r < o.records && fault.empty(); r++) {
			for (const ResourceField &f : fields) {
				Resource res;
				res.value = READ_LE_UINT32(getRecord(i, r) + f.offset);
				if (res.isNone()) {
					none++;
				} else if (findResource(archives, res, f.picture)) {
					landed++;
				} else {
					fault = Common::String::format("record %u at %u: resource 0x%08x is in no open %s archive", r, f.offset, res.value, f.picture ? "pictures" : "sounds");
					break;
				}
			}
		}

		if (!fault.empty()) {
			debugC(3, kDebugResource, "script %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), type.c_str(), fault.c_str());
			failed++;
			continue;
		}
		Common::MemoryReadStream s(o.size ? &_data[o.offset] : nullptr, o.size);
		debugC(3, kDebugResource, "script %s %u %s %s records %u bytes %u strings %u %s", fn, i, o.name.c_str(), type.c_str(),
		       o.records, o.size, o.strings, Common::computeStreamMD5AsString(s).c_str());
	}
	debugC(3, kDebugResource, "script check %s: %u objects, %u references landed, %u none, %u failed", fn, _objects.size(), landed, none, failed);
	return failed;
}

} // End of namespace Terraglyph
