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

#ifndef TERRAGLYPH_FORMATS_MMFW_ARCHIVE_H
#define TERRAGLYPH_FORMATS_MMFW_ARCHIVE_H

#include "common/archive.h"
#include "common/array.h"
#include "common/fs.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/path.h"
#include "common/str.h"

namespace Terraglyph {

/**
 * A Gen 2 MMFW archive (Jinx at the Sphinx): the films (.MMF), pictures
 * (.MMP), sounds (.MMA) and scripts (.mms). One header, an offset table
 * ending at the file size, then, except in the scripts, a 32-byte name for
 * each member.
 *
 * The members are named by those names, ignoring case; each member's stream
 * is its span from the offset table. The scripts archive is little-endian
 * and has no names, so its members are named by index, #0000 on; the
 * scripts' block names their objects (mmfw_script.h).
 */
class MmfwArchive : public Common::Archive {
public:
	struct Member {
		Common::String name;
		uint32 offset;
		uint32 size;
	};

	MmfwArchive();
	~MmfwArchive() override;

	/**
	 * Read and check the header, the offset table and the names. Returns
	 * false, after a warning naming the fault, if the file is missing or
	 * malformed. The first opens through the search path, the second a file
	 * by its node.
	 */
	bool open(const Common::Path &filename);
	bool open(const Common::FSNode &node);
	void close();
	bool isOpen() const { return _open; }

	// Common::Archive API
	bool hasFile(const Common::Path &path) const override;
	int listMembers(Common::ArchiveMemberList &list) const override;
	const Common::ArchiveMemberPtr getMember(const Common::Path &path) const override;
	Common::SeekableReadStream *createReadStreamForMember(const Common::Path &path) const override;

	/** The archive's file name, for logs. */
	const Common::String &getFileName() const { return _fileName; }
	/** The content tag after "MMFW ": Films, Pictures, Sounds or Scripts. */
	const Common::String &getTag() const { return _tag; }
	/** True for an "MM" archive, false for the scripts' "II". */
	bool isBigEndian() const { return _bigEndian; }
	/** The u16 at 0x18, the ID the original game registers the archive under. */
	uint16 getArchiveId() const { return _archiveId; }

	uint getMemberCount() const { return _members.size(); }
	const Member &getMemberAt(uint index) const { return _members[index]; }
	/** A member's index by name, ignoring case, or -1. */
	int findMember(const Common::String &name) const;
	/** A member's stream by index, or nullptr if the file can't be opened. */
	Common::SeekableReadStream *createReadStreamAt(uint index) const;

	/**
	 * Read the block of the archive's own type, from the end of the index to
	 * the first member. Returns false if it can't be read.
	 */
	bool readTypeBlock(Common::Array<byte> &block) const;

	/**
	 * Read every member back through createReadStreamForMember() and check
	 * its size. Logs on the resource channel at level 3 and returns the
	 * number that failed.
	 */
	uint checkMembers() const;

private:
	bool readIndex(Common::SeekableReadStream &file);
	void logIndex() const;
	Common::SeekableReadStream *openFile() const;

	Common::Path _path;
	Common::FSNode _node;
	bool _byNode;
	bool _open;
	Common::String _fileName;
	Common::String _tag;
	bool _bigEndian;
	uint16 _archiveId;
	Common::Array<Member> _members;
	Common::HashMap<Common::String, uint, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo> _index;
};

} // End of namespace Terraglyph

#endif // TERRAGLYPH_FORMATS_MMFW_ARCHIVE_H
