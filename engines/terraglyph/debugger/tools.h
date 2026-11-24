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

#ifndef TERRAGLYPH_DEBUGGER_TOOLS_H
#define TERRAGLYPH_DEBUGGER_TOOLS_H

#include "terraglyph/graphics/room.h"

namespace Terraglyph {

/** A placement kind's name, as the hit overlay's console lines show it. */
const char *getHitKindName(Room::Kind kind);

/** The hit overlay's colour (RGB565) for a placement kind. */
uint16 getHitKindColor(Room::Kind kind);

/** @p pixel blended half and half with @p color (both RGB565). */
uint16 blendHitColor(uint16 pixel, uint16 color);

} // End of namespace Terraglyph

#endif // TERRAGLYPH_DEBUGGER_TOOLS_H
