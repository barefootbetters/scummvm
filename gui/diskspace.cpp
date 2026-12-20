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

// The platform's own calls for file sizes and free space
#define FORBIDDEN_SYMBOL_ALLOW_ALL

#if defined(WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef ARRAYSIZE
#elif defined(POSIX)
#include <sys/stat.h>
#if defined(__linux__) || defined(__ANDROID__) || defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
#define HAVE_STATVFS
#include <sys/statvfs.h>
#endif
#endif

#include "gui/diskspace.h"

#include "common/fs.h"

namespace GUI {

#if defined(WIN32)
static Common::Array<wchar_t> wideName(const Common::String &utf8) {
	Common::Array<wchar_t> wide;
	const int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
	if (len <= 0)
		return wide;
	wide.resize(len);
	MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &wide[0], len);
	return wide;
}
#endif

static uint64 fileBytes(const Common::String &native) {
#if defined(WIN32)
	const Common::Array<wchar_t> wide = wideName(native);
	WIN32_FILE_ATTRIBUTE_DATA data;
	if (wide.empty() || !GetFileAttributesExW(&wide[0], GetFileExInfoStandard, &data))
		return 0;
	return ((uint64)data.nFileSizeHigh << 32) | data.nFileSizeLow;
#elif defined(POSIX)
	struct stat st;
	if (stat(native.c_str(), &st) != 0)
		return 0;
	return (uint64)st.st_size;
#else
	Common::SeekableReadStream *stream = Common::FSNode(Common::Path(native, Common::Path::kNativeSeparator)).createReadStream();
	const uint64 size = stream ? (uint64)MAX<int64>(stream->size(), 0) : 0;
	delete stream;
	return size;
#endif
}

static uint64 folderBytes(const Common::FSNode &dir, int depth) {
	Common::FSList list;
	if (depth > 32 || !dir.getChildren(list, Common::FSNode::kListAll, true))
		return 0;
	uint64 total = 0;
	for (const auto &node : list) {
		if (node.isDirectory())
			total += folderBytes(node, depth + 1);
		else
			total += fileBytes(node.getPath().toString(Common::Path::kNativeSeparator));
	}
	return total;
}

uint64 folderBytes(const Common::Path &folder) {
	return folderBytes(Common::FSNode(folder), 0);
}

bool freeDiskBytes(const Common::Path &path, uint64 &bytes) {
	const Common::String native = path.toString(Common::Path::kNativeSeparator);
#if defined(WIN32)
	const Common::Array<wchar_t> wide = wideName(native);
	ULARGE_INTEGER avail;
	if (wide.empty() || !GetDiskFreeSpaceExW(&wide[0], &avail, nullptr, nullptr))
		return false;
	bytes = avail.QuadPart;
	return true;
#elif defined(HAVE_STATVFS)
	struct statvfs vfs;
	if (statvfs(native.c_str(), &vfs) != 0)
		return false;
	bytes = (uint64)vfs.f_bavail * vfs.f_frsize;
	return true;
#else
	(void)native;
	return false;
#endif
}

} // End of namespace GUI
