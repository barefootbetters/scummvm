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
#include "common/file.h"
#include "common/substream.h"
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/mmfw_archive.h"

namespace Terraglyph {

// Layout, as Jinx's Scooby.exe reads it (0x418120, 0x418A60):
//   0x00  char[16]  "MMFW <Type>", NUL-padded
//   0x10  "MM" or "II", the byte order of every later number
//   0x12  u16       version, 3
//   0x14  u32       checksum of bytes 0x18 to the end (not checked here,
//                   nor by the game)
//   0x18  u16       archive ID
//   0x1A  u32 x 2   build stamps
//   0x22  u16       member count N
//   0x24  u32 x N+1 member offsets, ascending; the last is the file size
//   then  u16       0                    ("MM" archives only)
//   then  char[32] x N  names, NUL-padded  ("MM" archives only)
//   then  u32 x N                          ("MM" archives only)
//   then  a block of the archive's type, then the members
// The scripts archive is the one "II" archive; it has no names, so its
// members are named by index, #0000 on, as tools/Get-MmfwIndex.ps1 lists
// them.
// See docs/formats/mmfw-container.md in the TerraGlyph repository.
static const uint32 kHeaderSize = 0x24;
static const uint32 kNameSize = 32;

/**
 * Where the index ends: the offset table, then in an "MM" archive the zero
 * u16, the names and the u32 a member.
 */
static uint32 getIndexEnd(uint32 count, bool bigEndian) {
	const uint32 table = kHeaderSize + 4 * (count + 1);
	return bigEndian ? table + 2 + (kNameSize + 4) * count : table;
}

static const char *const kTags[] = { "Films", "Pictures", "Sounds", "Scripts" };

MmfwArchive::MmfwArchive() : _byNode(false), _open(false), _bigEndian(true), _archiveId(0) {
}

MmfwArchive::~MmfwArchive() {
	close();
}

void MmfwArchive::close() {
	_path.clear();
	_node = Common::FSNode();
	_byNode = false;
	_open = false;
	_fileName.clear();
	_tag.clear();
	_bigEndian = true;
	_archiveId = 0;
	_members.clear();
	_index.clear();
}

bool MmfwArchive::open(const Common::Path &filename) {
	close();

	Common::File file;
	if (!file.open(filename)) {
		warning("MMFW: cannot open %s", filename.toString().c_str());
		return false;
	}
	_path = filename;
	_fileName = filename.baseName();
	if (!readIndex(file)) {
		close();
		return false;
	}
	_open = true;
	return true;
}

bool MmfwArchive::open(const Common::FSNode &node) {
	close();

	Common::File file;
	if (!file.open(node)) {
		warning("MMFW: cannot open %s", node.getPath().toString(Common::Path::kNativeSeparator).c_str());
		return false;
	}
	_node = node;
	_byNode = true;
	_fileName = node.getName();
	if (!readIndex(file)) {
		close();
		return false;
	}
	_open = true;
	return true;
}

bool MmfwArchive::readIndex(Common::SeekableReadStream &file) {
	const char *fn = _fileName.c_str();
	const uint32 fileSize = file.size();

	byte header[kHeaderSize];
	if (file.read(header, kHeaderSize) != kHeaderSize) {
		warning("MMFW %s: file is %u bytes, shorter than the 0x%x-byte header", fn, fileSize, kHeaderSize);
		return false;
	}

	// The tag string: the game compares the first 16 bytes, as a C string,
	// with its class's tag.
	if (memcmp(header, "MMFW ", 5) != 0) {
		warning("MMFW %s: bad magic %02x %02x %02x %02x, not \"MMFW\"", fn, header[0], header[1], header[2], header[3]);
		return false;
	}
	const char *nul = (const char *)memchr(header + 5, 0, 11);
	const Common::String tag((const char *)header + 5, nul ? nul - (const char *)(header + 5) : 11);
	bool known = false;
	for (uint i = 0; i < ARRAYSIZE(kTags); i++)
		known = known || tag == kTags[i];
	if (!nul || !known) {
		warning("MMFW %s: unknown tag \"MMFW %s\"", fn, tag.c_str());
		return false;
	}
	for (const byte *p = (const byte *)nul; p < header + 16; p++) {
		if (*p) {
			warning("MMFW %s: tag \"MMFW %s\" is not NUL-padded", fn, tag.c_str());
			return false;
		}
	}

	// The byte-order mark and the version.
	// The byte-order mark and the version. Only the scripts are
	// little-endian, and only they.
	const bool little = header[0x10] == 'I' && header[0x11] == 'I';
	if (little ? READ_LE_UINT16(header + 0x12) != 3 : (header[0x10] != 'M' || header[0x11] != 'M' || READ_BE_UINT16(header + 0x12) != 3)) {
		warning("MMFW %s: bad marker %02x %02x %02x %02x, not MM 00 03 or II 03 00", fn,
		        header[0x10], header[0x11], header[0x12], header[0x13]);
		return false;
	}
	if (little != (tag == "Scripts")) {
		warning("MMFW %s: a %s %s archive; only the scripts are little-endian", fn, little ? "little-endian" : "big-endian", tag.c_str());
		return false;
	}

	_tag = tag;
	_bigEndian = !little;
	_archiveId = little ? READ_LE_UINT16(header + 0x18) : READ_BE_UINT16(header + 0x18);
	const uint32 count = little ? READ_LE_UINT16(header + 0x22) : READ_BE_UINT16(header + 0x22);

	// The offset table, then the zero u16, the names and a u32 a member,
	// must all lie before the first member.
	const uint32 tableEnd = kHeaderSize + 4 * (count + 1);
	if (tableEnd > fileSize) {
		warning("MMFW %s: the offset table for %u members ends at 0x%x, past the file's end 0x%x", fn, count, tableEnd, fileSize);
		return false;
	}
	Common::Array<uint32> offsets(count + 1);
	for (uint32 i = 0; i <= count; i++)
		offsets[i] = little ? file.readUint32LE() : file.readUint32BE();
	if (file.err()) {
		warning("MMFW %s: cannot read the offset table", fn);
		return false;
	}
	for (uint32 i = 0; i <= count; i++) {
		if (offsets[i] > fileSize) {
			warning("MMFW %s: offset %u (0x%x) is past the file's end 0x%x", fn, i, offsets[i], fileSize);
			return false;
		}
		if (i > 0 && offsets[i] < offsets[i - 1]) {
			warning("MMFW %s: offset %u (0x%x) is below offset %u (0x%x)", fn, i, offsets[i], i - 1, offsets[i - 1]);
			return false;
		}
	}
	if (offsets[count] != fileSize) {
		warning("MMFW %s: the last offset 0x%x is not the file size 0x%x", fn, offsets[count], fileSize);
		return false;
	}
	const uint32 indexEnd = getIndexEnd(count, _bigEndian);
	if (count > 0 && offsets[0] < indexEnd) {
		warning("MMFW %s: member 0 at 0x%x starts inside the index, which ends at 0x%x", fn, offsets[0], indexEnd);
		return false;
	}

	if (little) {
		_members.resize(count);
		for (uint32 i = 0; i < count; i++) {
			Member &m = _members[i];
			m.name = Common::String::format("#%04u", i);
			m.offset = offsets[i];
			m.size = offsets[i + 1] - offsets[i];
			_index[m.name] = i;
		}
		logIndex();
		return true;
	}

	const uint16 zero = file.readUint16BE();
	if (file.err() || zero != 0) {
		warning("MMFW %s: the u16 after the offset table is 0x%04x, not 0", fn, zero);
		return false;
	}

	_members.resize(count);
	char buf[kNameSize];
	for (uint32 i = 0; i < count; i++) {
		if (file.read(buf, kNameSize) != kNameSize) {
			warning("MMFW %s: the names are truncated at record %u", fn, i);
			return false;
		}
		const char *end = (const char *)memchr(buf, 0, kNameSize);
		if (!end || end == buf) {
			warning("MMFW %s: name record %u is %s", fn, i, end ? "empty" : "not NUL-terminated");
			return false;
		}

		Member &m = _members[i];
		m.name = Common::String(buf, end - buf);
		m.offset = offsets[i];
		m.size = offsets[i + 1] - offsets[i];
		if (_index.contains(m.name))
			warning("MMFW %s: duplicate name %s (records %u and %u); keeping the first", fn, m.name.c_str(), _index[m.name], i);
		else
			_index[m.name] = i;
	}

	logIndex();
	return true;
}

void MmfwArchive::logIndex() const {
	const char *fn = _fileName.c_str();
	debugC(1, kDebugResource, "MMFW %s: %s, %s, ID 0x%04x, %u members", fn, _tag.c_str(),
	       _bigEndian ? "big-endian" : "little-endian", _archiveId, _members.size());
	for (uint32 i = 0; i < _members.size(); i++)
		debugC(2, kDebugResource, "mmfw %s %u %s 0x%x %u", fn, i, _members[i].name.c_str(), _members[i].offset, _members[i].size);
}

bool MmfwArchive::readTypeBlock(Common::Array<byte> &block) const {
	// readIndex() checked that member 0 starts at or after the index's end.
	const uint32 start = getIndexEnd(_members.size(), _bigEndian);
	const uint32 end = _members.empty() ? start : _members[0].offset;
	block.resize(end - start);
	if (block.empty())
		return true;
	Common::SeekableReadStream *file = openFile();
	const bool ok = file && file->seek(start) && file->read(&block[0], block.size()) == block.size();
	delete file;
	return ok;
}

int MmfwArchive::findMember(const Common::String &name) const {
	uint index;
	return _index.tryGetVal(name, index) ? (int)index : -1;
}

uint MmfwArchive::checkMembers() const {
	// Read each member through the archive interface, to its end.
	byte buf[4096];
	uint failed = 0;
	for (const Member &m : _members) {
		Common::SeekableReadStream *s = createReadStreamForMember(Common::Path(m.name));
		uint32 got = 0;
		if (s) {
			while (!s->eos() && !s->err()) {
				const uint32 n = s->read(buf, sizeof(buf));
				got += n;
				if (n < sizeof(buf))
					break;
			}
		}
		const bool ok = s && !s->err() && (uint32)s->size() == m.size && got == m.size;
		if (!ok) {
			debugC(3, kDebugResource, "mmfw check %s %s FAIL: read %u of %u", _fileName.c_str(), m.name.c_str(), got, m.size);
			failed++;
		}
		delete s;
	}
	debugC(3, kDebugResource, "mmfw check %s: %u members, %u failed", _fileName.c_str(), _members.size(), failed);
	return failed;
}

Common::SeekableReadStream *MmfwArchive::openFile() const {
	Common::File *file = new Common::File();
	const bool ok = _byNode ? file->open(_node) : file->open(_path);
	if (!ok) {
		delete file;
		return nullptr;
	}
	return file;
}

bool MmfwArchive::hasFile(const Common::Path &path) const {
	return findMember(path.toString()) >= 0;
}

int MmfwArchive::listMembers(Common::ArchiveMemberList &list) const {
	for (const Member &m : _members)
		list.push_back(Common::ArchiveMemberPtr(new Common::GenericArchiveMember(m.name, *this)));
	return _members.size();
}

const Common::ArchiveMemberPtr MmfwArchive::getMember(const Common::Path &path) const {
	if (!hasFile(path))
		return Common::ArchiveMemberPtr();
	return Common::ArchiveMemberPtr(new Common::GenericArchiveMember(path, *this));
}

Common::SeekableReadStream *MmfwArchive::createReadStreamForMember(const Common::Path &path) const {
	const int index = findMember(path.toString());
	return index < 0 ? nullptr : createReadStreamAt(index);
}

Common::SeekableReadStream *MmfwArchive::createReadStreamAt(uint index) const {
	Common::SeekableReadStream *file = openFile();
	if (!file)
		return nullptr;
	const Member &m = _members[index];
	return new Common::SeekableSubReadStream(file, m.offset, m.offset + m.size, DisposeAfterUse::YES);
}

} // End of namespace Terraglyph
