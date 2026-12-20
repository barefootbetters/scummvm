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

#ifndef GUI_DISKSPACE_H
#define GUI_DISKSPACE_H

#include "common/path.h"

namespace GUI {

/**
 * The bytes in a folder's files, through every subfolder (up to 32 deep).
 * The path is in the form Common::Path::toString(Common::Path::kNativeSeparator)
 * gives back. Files that can't be read count as 0.
 */
uint64 folderBytes(const Common::Path &folder);

/**
 * The bytes free to this user on the storage that holds path. False where
 * the platform can't tell.
 */
bool freeDiskBytes(const Common::Path &path, uint64 &bytes);

} // End of namespace GUI

#endif
