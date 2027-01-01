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

#include "common/algorithm.h"
#include "common/debug.h"
#include "common/endian.h"
#include "common/hashmap.h"
#include "common/md5.h"
#include "common/memstream.h"
#include "common/system.h"
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/input.h"
#include "terraglyph/mmfw/mystery.h"
#include "terraglyph/mmfw/picture.h"
#include "terraglyph/mmfw/room.h"
#include "terraglyph/mmfw/sound.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

int pickMouth(const Common::Array<byte> &lip, uint32 place, const Common::Array<byte> &thresholds, int previous) {
	if (thresholds.empty())
		return 0;
	const uint32 at = place / 40;
	const uint32 level = at < lip.size() ? (uint32)(int32)(int8)lip[at] : 0;
	int mouth = (int)thresholds.size() - 1;
	for (uint k = 0; k < thresholds.size(); k++) {
		if (level < thresholds[k]) {
			mouth = (int)k;
			break;
		}
	}
	return CLIP(mouth, previous - 1, previous + 1);
}

Common::String describeMouths(const Common::Array<byte> &lip, uint32 lengthMs, const Common::Array<byte> &thresholds, uint32 tick) {
	static const char kDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
	Common::String out;
	int previous = 0;
	for (uint32 t = 0; tick && t < lengthMs; t += tick) {
		previous = pickMouth(lip, t, thresholds, previous);
		out += kDigits[MIN(previous, 35)];
	}
	return out;
}

namespace {

/**
 * Draw @p src at @p at, over what is there if it @p blend s: source over
 * destination, the frame staying opaque, as the other Gen 2 scenes draw.
 */
void drawLayer(Graphics::ManagedSurface &dst, const Graphics::ManagedSurface &src, const Common::Point &at, bool blend,
			   const Common::Rect &clip = Common::Rect(0x7FFF, 0x7FFF)) {
	const Common::Rect area = Common::Rect(at.x, at.y, at.x + src.w, at.y + src.h).findIntersectingRect(Common::Rect(dst.w, dst.h)).findIntersectingRect(clip);
	if (area.isEmpty())
		return;
	if (!blend) {
		dst.blitFrom(src, Common::Rect(area.left - at.x, area.top - at.y, area.right - at.x, area.bottom - at.y), Common::Point(area.left, area.top));
		return;
	}
	for (int y = area.top; y < area.bottom; y++) {
		for (int x = area.left; x < area.right; x++) {
			uint8 a, r, g, b;
			src.format.colorToARGB(src.getPixel(x - at.x, y - at.y), a, r, g, b);
			if (a == 0)
				continue;
			if (a < 255) {
				uint8 da, dr, dg, db;
				dst.format.colorToARGB(dst.getPixel(x, y), da, dr, dg, db);
				r = (r * a + dr * (255 - a) + 127) / 255;
				g = (g * a + dg * (255 - a) + 127) / 255;
				b = (b * a + db * (255 - a) + 127) / 255;
			}
			dst.setPixel(x, y, dst.format.ARGBToColor(255, r, g, b));
		}
	}
}

Common::String md5Text(const Common::String &text) {
	Common::MemoryReadStream s((const byte *)text.c_str(), text.size());
	return Common::computeStreamMD5AsString(s);
}

int32 s32At(const byte *p, uint off) { return (int32)READ_LE_UINT32(p + off); }
int16 s16At(const byte *p, uint off) { return (int16)READ_LE_UINT16(p + off); }
uint16 u16At(const byte *p, uint off) { return READ_LE_UINT16(p + off); }

const char *const kRoomTypes[] = {
	"GameCenterScene", "CommonInteractionScene", "Sequence", "SequenceSet", "ExitSequenceSet", "SceneAndGameState", "Avatar",
	"AvatarInstance", "LipsPicture", "Dialog", "LogicStatementPool", "LogicStatement", "AnimationObject", "PictureObject", "Clickable",
	"ExitMolecule", "SequenceIDs"
};
const uint16 kRoomSizes[] = { 4, 10, 10, 8, 8, 8, 10, 14, 6, 8, 4, 10, 14, 22, 12, 22, 4 };

/** What a tag's or op's value is: "pict", "snd", "film", "obj:<Type>" or "num"; nullptr if the reader doesn't have it */
const char *roomTagKind(uint16 tag) {
	static const char *const kKinds[] = {
		"pict", "snd", "obj:ExitMolecule", "obj:AvatarInstance", "obj:ExitSequenceSet", "obj:ExitSequenceSet", "num", "num",
		"obj:Clickable", "obj:ToolbarScene", "obj:PictureObject", "obj:AnimationObject", "obj:CharacterWithSound", nullptr,
		"obj:CharacterWithSound", "obj:SequenceIDs", "obj:CharacterWithSound", "obj:SequenceIDs", nullptr, "obj:LogicStatementPool",
		"obj:LogicStatementPool", "obj:SceneAndGameState", "obj:SceneAndGameState", "obj:SequenceSet"
	};
	return tag < ARRAYSIZE(kKinds) ? kKinds[tag] : nullptr;
}

const char *avatarTagKind(uint16 tag) {
	// Tag 7 is Scrappy's hint, a sound (0x43FF90, WP-159).
	static const char *const kKinds[] = { "num", "obj:Animation", "num", "num", "num", "num", "obj:LipsPicture", "snd" };
	return tag < ARRAYSIZE(kKinds) ? kKinds[tag] : nullptr;
}

const char *sequenceOpKind(uint16 op) {
	// The player's cases (0x440490); 20 and 22 aren't among them.
	if (op == 1)
		return "snd";
	if (op == 4)
		return "film";
	if (op == 5)
		return "obj:Animation";
	if (op == 28)
		return "obj:PictureObject";
	if (op > 34 || op == 20 || op == 22)
		return nullptr;
	return "num";
}

/** The rooms' checks, as the probe's RoomRows() makes them */
class RoomChecker {
public:
	RoomChecker(const MmfwScripts &sc, const TerraglyphEngine &engine) : _sc(sc), _engine(engine) {
		_states.resize(sc.getCount());
	}

	void run();
	uint log() const;
	/** The clicks' block (WP-158): the CharacterWithSound lines and the notes */
	uint logClicks() const;
	bool roomLine(uint i, uint r, Common::String &out, Common::String &fault) const;
	/** Record r of a CharacterWithSound as text (WP-158) */
	bool clickLine(uint i, uint r, Common::String &out, Common::String &fault) const;
	/** Throws by returning false with @p fault set */
	bool named(int32 v, const char *kind, Common::String &out, Common::String &fault) const;

private:
	struct State {
		bool room = false;   // of a room type
		bool click = false;  // a CharacterWithSound (WP-158)
		bool hashed = false; // its lines made
		Common::String fault;
		Common::String md5;
	};
	/** An op 13 or 14 in a sequence a room may play, and whether the room has its ID */
	struct Hide {
		uint sequence;
		uint step;
		uint room;
		bool has;
	};

	const Common::String &typeOf(uint i) const { return _sc.getTypeName(_sc.getObject(i).type); }
	int32 field(uint i, uint r, uint off) const { return s32At(_sc.getRecord(i, r), off); }
	uint16 tag(uint i, uint r) const { return u16At(_sc.getRecord(i, r), 0); }
	Common::String roomFault(uint i) const;
	Common::String roomCheck(uint i);
	int32 avatarValue(uint i, uint16 t) const;
	int objectOf(int32 v) const { return _sc.resolveObject(v); }
	Common::Array<uint> tagObjects(uint room, uint16 t) const;

	const MmfwScripts &_sc;
	const TerraglyphEngine &_engine;
	Common::Array<State> _states;
	Common::HashMap<int, Common::String> _seqFaults;
	Common::Array<Common::String> _notes;
	Common::Array<Hide> _hides;
	Common::Array<Common::String> _clickNotes;
};

bool RoomChecker::clickLine(uint i, uint r, Common::String &out, Common::String &fault) const {
	const byte *p = _sc.getRecord(i, r);
	Common::String a;
	if (!named(s32At(p, 4), "snd", a, fault))
		return false;
	out = Common::String::format("avatar %d %s", s32At(p, 0), a.c_str());
	return true;
}

bool RoomChecker::named(int32 v, const char *kind, Common::String &out, Common::String &fault) const {
	const Common::String k(kind);
	if (k == "num") {
		out = Common::String::format("%d", v);
		return true;
	}
	if (k.hasPrefix("obj")) {
		if (v == 0) {
			out = "none";
			return true;
		}
		const int index = objectOf(v);
		if (index < 0) {
			fault = Common::String::format("reference %d doesn't land in this archive", v);
			return false;
		}
		const Common::String want = k.substr(4);
		if (!want.empty() && typeOf(index) != want) {
			fault = Common::String::format("reference %d is object %d, a %s, not a %s", v, index, typeOf(index).c_str(), want.c_str());
			return false;
		}
		out = Common::String::format("object %d %s", index, _sc.getObject(index).name.c_str());
		return true;
	}
	const uint32 u = (uint32)v;
	if (u == 0xFFFFFFFF) {
		out = "none";
		return true;
	}
	const char *tagName = k == "pict" ? "Pictures" : k == "film" ? "Films" : "Sounds";
	const uint16 id = u >> 16, member = u & 0xFFFF;
	for (const MmfwArchive *a : _engine.getMmfwArchives()) {
		if (a->getTag() != tagName || a->getArchiveId() != id)
			continue;
		if (member >= a->getMemberCount()) {
			fault = Common::String::format("resource 0x%08X is member %u of %s, which has %u", u, member, a->getFileName().c_str(), a->getMemberCount());
			return false;
		}
		out = Common::String::format("%s %u", a->getFileName().c_str(), member);
		return true;
	}
	fault = Common::String::format("resource 0x%08X: no %s archive with ID %u in the folder", u, tagName, id);
	return false;
}

bool RoomChecker::roomLine(uint i, uint r, Common::String &out, Common::String &fault) const {
	const Common::String &type = typeOf(i);
	const byte *p = _sc.getRecord(i, r);
	Common::String a, b, c;
	if (type == "GameCenterScene") {
		if (!named(s32At(p, 0), "obj:CommonInteractionScene", a, fault))
			return false;
		out = "room " + a;
	} else if (type == "CommonInteractionScene" || type == "Sequence" || type == "Avatar" || type == "LogicStatement") {
		const uint16 t = u16At(p, 0);
		const char *kind = "num";
		if (type == "CommonInteractionScene")
			kind = roomTagKind(t);
		else if (type == "Sequence")
			kind = sequenceOpKind(t);
		else if (type == "Avatar")
			kind = avatarTagKind(t);
		if (!kind || (type == "LogicStatement" && t > 14)) {
			fault = Common::String::format("%s %u, which Jinx's reader doesn't have", type == "Sequence" ? "op" : "tag", t);
			return false;
		}
		if (!named(s32At(p, 2), kind, a, fault))
			return false;
		out = Common::String::format("%u %s", t, a.c_str());
	} else if (type == "SequenceSet") {
		if (!named(s32At(p, 4), "obj:Sequence", a, fault))
			return false;
		out = Common::String::format("%d %s", s32At(p, 0), a.c_str());
	} else if (type == "ExitSequenceSet") {
		out = Common::String::format("scene %d sequence %d", s32At(p, 0), s32At(p, 4));
	} else if (type == "SceneAndGameState") {
		if (s32At(p, 4) < 0 || s32At(p, 4) >= (int32)MmfwGameState::kFlags) {
			fault = Common::String::format("flag %d, past the game state's 91", s32At(p, 4));
			return false;
		}
		out = Common::String::format("scene %d flag %d", s32At(p, 0), s32At(p, 4));
	} else if (type == "AvatarInstance") {
		if (!named(s32At(p, 0), "obj:Avatar", a, fault) || !named(s32At(p, 10), "obj:Dialog", b, fault))
			return false;
		out = Common::String::format("%s at (%d, %d) layer %u dialog %s", a.c_str(), s16At(p, 4), s16At(p, 6), u16At(p, 8), b.c_str());
	} else if (type == "LipsPicture") {
		if (!named(s32At(p, 0), "pict", a, fault))
			return false;
		out = Common::String::format("%s %u %u", a.c_str(), p[4], p[5]);
	} else if (type == "Dialog") {
		out = Common::String::format("%d %d", s32At(p, 0), s32At(p, 4));
	} else if (type == "LogicStatementPool") {
		if (!named(s32At(p, 0), "obj:LogicStatement", a, fault))
			return false;
		out = a;
	} else if (type == "AnimationObject") {
		if (!named(s32At(p, 6), "obj:Animation", a, fault))
			return false;
		out = Common::String::format("id %d layer %u %s cursor %d", s32At(p, 0), u16At(p, 4), a.c_str(), s32At(p, 10));
	} else if (type == "PictureObject") {
		// Its second value is Scrappy's hint, a sound (0x453E40, WP-159).
		if (!named(s32At(p, 4), "pict", a, fault) || !named(s32At(p, 14), "snd", b, fault))
			return false;
		out = Common::String::format("id %d %s layer %u at (%d, %d) %s cursor %d", s32At(p, 0), a.c_str(), u16At(p, 8), s16At(p, 10), s16At(p, 12),
		                             b.c_str(), s32At(p, 18));
	} else if (type == "Clickable") {
		if (!named(s32At(p, 8), "obj:Animation", a, fault))
			return false;
		out = Common::String::format("id %d layer %u %u %s", s32At(p, 0), u16At(p, 4), u16At(p, 6), a.c_str());
	} else if (type == "ExitMolecule") {
		// Its fifth field is Scrappy's hint, a sound (0x43FF70, WP-159).
		if (!named(s32At(p, 14), "snd", a, fault))
			return false;
		out = Common::String::format("scene %d (%d, %d)-(%d, %d) layer %u %s cursor %d", s32At(p, 0), s16At(p, 4), s16At(p, 6), s16At(p, 8),
		                             s16At(p, 10), u16At(p, 12), a.c_str(), s32At(p, 18));
	} else if (type == "SequenceIDs") {
		out = Common::String::format("%d", s32At(p, 0));
	} else {
		fault = "not a room type";
		return false;
	}
	return true;
}

int32 RoomChecker::avatarValue(uint i, uint16 t) const {
	for (uint r = 0; r < _sc.getObject(i).records; r++) {
		if (tag(i, r) == t)
			return field(i, r, 2);
	}
	return 0;
}

Common::String RoomChecker::roomFault(uint i) const {
	const MmfwScripts::Object &o = _sc.getObject(i);
	const Common::String &type = typeOf(i);
	if (o.records == 0)
		return "no records";
	if (type == "Sequence") {
		// The value ops and the ops they follow: 1 after 0, 3 after 2 or 6, 30 after 29, 32 after 31.
		static const struct { uint16 value; uint16 after[2]; } kValueOps[] = { { 1, { 0, 0xFFFF } }, { 3, { 2, 6 } }, { 30, { 29, 0xFFFF } }, { 32, { 31, 0xFFFF } } };
		for (uint r = 0; r < o.records; r++) {
			const uint16 op = tag(i, r);
			const int32 v = field(i, r, 2);
			const Common::String at = Common::String::format("step %u: ", r);
			for (const auto &vo : kValueOps) {
				if (vo.value != op)
					continue;
				if (r == 0 || (tag(i, r - 1) != vo.after[0] && tag(i, r - 1) != vo.after[1])) {
					if (vo.after[1] == 0xFFFF)
						return at + Common::String::format("op %u isn't after op %u", op, vo.after[0]);
					return at + Common::String::format("op %u isn't after op %u or %u", op, vo.after[0], vo.after[1]);
				}
			}
			for (const auto &vo : kValueOps) {
				if ((vo.after[0] == op || vo.after[1] == op) && (r + 1 >= o.records || tag(i, r + 1) != vo.value))
					return at + Common::String::format("op %u isn't followed by op %u", op, vo.value);
			}
			if (op == 29 && (v < 0 || v >= (int32)MmfwGameState::kSlots))
				return at + Common::String::format("slot %d, past the game state's 26", v);
			if (op == 31 && (v < 0 || v >= (int32)MmfwGameState::kFlags))
				return at + Common::String::format("flag %d, past the game state's 91", v);
			if (op == 32 && v != 0 && v != 1)
				return at + Common::String::format("flag value %d, not 0 or 1", v);
			if (op == 34 && v <= 0)
				return at + Common::String::format("a wait of %d ms", v);
		}
	} else if (type == "Avatar") {
		uint seen[8] = { 0 };
		for (uint r = 0; r < o.records; r++)
			seen[tag(i, r)]++;
		for (uint t = 0; t < 6; t++) {
			if (seen[t] != 1)
				return Common::String::format("tag %u %u times, not once", t, seen[t]);
		}
		if (seen[6] == 0)
			return "no mouths (tag 6)";
		if (seen[7] > 1)
			return Common::String::format("tag 7 %u times", seen[7]);
		const int ai = objectOf(avatarValue(i, 1));
		MmfwAnimation anim;
		if (ai < 0 || !anim.load(_sc, ai, _engine.getResourceArchives()) || !anim.getFault().empty())
			return Common::String::format("its animation %d fails its own check", ai);
		bool found = false;
		for (int16 l : anim.getLabels())
			found = found || l == avatarValue(i, 2);
		if (!found)
			return Common::String::format("its animation has no label %d (tag 2, at rest)", avatarValue(i, 2));
		if (avatarValue(i, 3) < 0 || avatarValue(i, 3) >= anim.getSprites())
			return Common::String::format("its mouth sprite %d, but the animation has %d", avatarValue(i, 3), anim.getSprites());
	} else if (type == "Dialog") {
		// 0x42E980 keeps each sound but -1 for the avatar's lines (WP-158).
		for (uint r = 0; r < o.records; r++) {
			Common::String out, fault;
			if (field(i, r, 4) != -1 && !named(field(i, r, 4), "snd", out, fault))
				return Common::String::format("record %u: %s", r, fault.c_str());
		}
	} else if (type == "LogicStatement") {
		uint results = 0;
		for (uint r = 0; r < o.records; r++) {
			const uint16 t = tag(i, r);
			const Common::String at = Common::String::format("record %u: ", r);
			if (t == 8) {
				const int32 op = field(i, r, 2);
				if (op < 0 || op > 5)
					return at + Common::String::format("comparison %d, not 0-5 (0x437A08)", op);
				for (uint k = 1; k <= 2; k++) {
					if (r + k >= o.records || tag(i, r + k) < 9 || tag(i, r + k) > 13)
						return at + "a comparison not followed by two operands (tags 9-13)";
				}
				r += 2;
			} else if (t >= 9 && t <= 13) {
				return at + Common::String::format("an operand (tag %u) with no comparison before it", t);
			} else if (t == 14) {
				results++;
				if (r != o.records - 1)
					return at + "its sequence (tag 14) isn't the last record";
			}
		}
		if (results != 1)
			return Common::String::format("%u sequences (tag 14), not 1", results);
	}
	return Common::String();
}

Common::Array<uint> RoomChecker::tagObjects(uint room, uint16 t) const {
	Common::Array<uint> list;
	for (uint r = 0; r < _sc.getObject(room).records; r++) {
		if (tag(room, r) == t) {
			const int i = objectOf(field(room, r, 2));
			if (i >= 0)
				list.push_back(i);
		}
	}
	return list;
}

Common::String RoomChecker::roomCheck(uint room) {
	Common::HashMap<int32, int> sets;
	for (uint s : tagObjects(room, 23)) {
		if (!_states[s].fault.empty())
			return Common::String::format("its sequence set %u fails its own check", s);
		for (uint r = 0; r < _sc.getObject(s).records; r++)
			sets[field(s, r, 0)] = objectOf(field(s, r, 4));
	}
	Common::Array<int32> placed;
	for (uint list : tagObjects(room, 3)) {
		if (!_states[list].fault.empty())
			return Common::String::format("its avatars %u fail their own check", list);
		for (uint r = 0; r < _sc.getObject(list).records; r++) {
			const int a = objectOf(field(list, r, 0));
			if (a < 0 || !_states[a].fault.empty())
				return Common::String::format("its avatar %d fails its own check", a);
			placed.push_back(avatarValue(a, 0));
		}
	}
	// The IDs ops 13 and 14 may name: its still pictures and animations (WP-158).
	Common::Array<int32> shown;
	static const uint16 kShownTags[] = { 10, 11 };
	for (uint16 t : kShownTags) {
		for (uint p : tagObjects(room, t)) {
			if (!_states[p].fault.empty())
				return Common::String::format("tag %u's %u fails its own check", t, p);
			for (uint r = 0; r < _sc.getObject(p).records; r++)
				shown.push_back(field(p, r, 0));
		}
	}
	// Its lines' avatars (tags 12, 14, 16).
	static const uint16 kLineTags[] = { 12, 14, 16 };
	for (uint16 t : kLineTags) {
		for (uint s : tagObjects(room, t)) {
			if (!_states[s].fault.empty())
				return Common::String::format("tag %u's %u fails its own check", t, s);
			for (uint r = 0; r < _sc.getObject(s).records; r++) {
				if (Common::find(placed.begin(), placed.end(), field(s, r, 0)) == placed.end())
					_seqFaults[s] = Common::String::format("record %u: avatar %d, which room %u %s doesn't place", r, field(s, r, 0), room,
					                                       _sc.getObject(room).name.c_str());
			}
		}
	}
	const auto want = [&sets](int32 id, const Common::String &what) {
		return sets.contains(id) ? Common::String() : Common::String::format("%s names sequence %d, which its sets don't have", what.c_str(), id);
	};
	Common::String f;
	for (uint r = 0; r < _sc.getObject(room).records && f.empty(); r++) {
		if (tag(room, r) == 6)
			f = want(field(room, r, 2), "tag 6");
	}
	static const uint16 kIdTags[] = { 4, 5, 15, 17 };
	for (uint16 t : kIdTags) {
		for (uint s : tagObjects(room, t)) {
			if (!_states[s].fault.empty())
				return Common::String::format("tag %u's %u fails its own check", t, s);
			const bool exits = typeOf(s) == "ExitSequenceSet";
			for (uint r = 0; r < _sc.getObject(s).records && f.empty(); r++)
				f = want(field(s, r, exits ? 4 : 0), Common::String::format("tag %u's %s", t, _sc.getObject(s).name.c_str()));
		}
	}
	// An exit's scene with no sequences in the exit set leaves at once
	// (0x43E3F0, when 0x437AC0 gives -1): noted (WP-158).
	Common::Array<int32> leaving;
	for (uint s : tagObjects(room, 5)) {
		for (uint r = 0; r < _sc.getObject(s).records; r++)
			leaving.push_back(field(s, r, 0));
	}
	for (uint e : tagObjects(room, 2)) {
		if (!_states[e].fault.empty())
			return Common::String::format("its exits %u fail their own check", e);
		for (uint r = 0; r < _sc.getObject(e).records; r++) {
			if (Common::find(leaving.begin(), leaving.end(), field(e, r, 0)) == leaving.end())
				_clickNotes.push_back(Common::String::format("%u %s: its exit to scene %d has no sequences in its exit set (tag 5), so it leaves at once",
				                                             room, _sc.getObject(room).name.c_str(), field(e, r, 0)));
		}
	}
	static const uint16 kPoolTags[] = { 19, 20 };
	for (uint16 t : kPoolTags) {
		for (uint pool : tagObjects(room, t)) {
			if (!_states[pool].fault.empty())
				return Common::String::format("tag %u's %u fails its own check", t, pool);
			for (uint r = 0; r < _sc.getObject(pool).records && f.empty(); r++) {
				const int st = objectOf(field(pool, r, 0));
				if (st < 0 || !_states[st].fault.empty())
					return Common::String::format("statement %d fails its own check", st);
				// A statement whose sequence the room's sets lack is noted: Jinx's
				// pizzeria without Turnbuckles names one (107).
				const int32 id = field(st, _sc.getObject(st).records - 1, 2);
				if (!sets.contains(id))
					_notes.push_back(Common::String::format("%u %s: statement %s names sequence %d, which its sets don't have", room,
					                                        _sc.getObject(room).name.c_str(), _sc.getObject(st).name.c_str(), id));
			}
		}
	}
	if (!f.empty())
		return f;
	// Each sequence's speakers and players (ops 0 and 2, found by 0x437A20).
	for (const auto &e : sets) {
		const int s = e._value;
		if (s < 0 || !_states[s].fault.empty())
			continue;
		for (uint r = 0; r < _sc.getObject(s).records; r++) {
			if ((tag(s, r) == 0 || tag(s, r) == 2) && Common::find(placed.begin(), placed.end(), field(s, r, 2)) == placed.end())
				_seqFaults[s] = Common::String::format("step %u: op %u names avatar %d, which room %u %s doesn't place", r, tag(s, r), field(s, r, 2),
				                                       room, _sc.getObject(room).name.c_str());
			// Ops 13 and 14 (0x437F30), judged over every room that may play it.
			if (tag(s, r) == 13 || tag(s, r) == 14)
				_hides.push_back(Hide{ (uint)s, r, room, Common::find(shown.begin(), shown.end(), field(s, r, 2)) != shown.end() });
			// Ops 17 and 18 (0x438320, 0x438420; WP-167): the ID goes in the
			// room's idle list, which the timer plays, so it must be in the
			// sets of every room that may play the sequence.
			if ((tag(s, r) == 17 || tag(s, r) == 18) && !sets.contains(field(s, r, 2)) && !_seqFaults.contains(s))
				_seqFaults[s] = Common::String::format("step %u: op %u names sequence %d, which room %u %s's sets don't have", r, tag(s, r),
				                                       field(s, r, 2), room, _sc.getObject(room).name.c_str());
		}
	}
	return Common::String();
}

void RoomChecker::run() {
	// Each object on its own, the avatars' and statements' parts first.
	for (uint i = 0; i < _sc.getCount(); i++) {
		State &st = _states[i];
		const Common::String &type = typeOf(i);
		if (type == "CharacterWithSound") {
			// WP-158: an avatar's ID and a sound, 8 bytes.
			st.click = true;
			if (_sc.getTypeSize(_sc.getObject(i).type) != 8) {
				st.fault = Common::String::format("a CharacterWithSound of %u bytes, not 8", _sc.getTypeSize(_sc.getObject(i).type));
				continue;
			}
			if (_sc.getObject(i).records == 0) {
				st.fault = "no records";
				continue;
			}
			Common::String lines;
			for (uint r = 0; r < _sc.getObject(i).records; r++) {
				Common::String line, fault;
				if (!clickLine(i, r, line, fault)) {
					st.fault = Common::String::format("record %u: %s", r, fault.c_str());
					break;
				}
				lines += (r ? "\n" : "") + line;
			}
			if (st.fault.empty()) {
				st.hashed = true;
				st.md5 = md5Text(lines);
			}
			continue;
		}
		for (uint k = 0; k < ARRAYSIZE(kRoomTypes); k++) {
			if (type != kRoomTypes[k])
				continue;
			st.room = true;
			if (_sc.getTypeSize(_sc.getObject(i).type) != kRoomSizes[k]) {
				st.fault = Common::String::format("a %s of %u bytes, not %u", type.c_str(), _sc.getTypeSize(_sc.getObject(i).type), kRoomSizes[k]);
				break;
			}
			Common::String lines;
			for (uint r = 0; r < _sc.getObject(i).records; r++) {
				Common::String line, fault;
				if (!roomLine(i, r, line, fault)) {
					st.fault = Common::String::format("record %u: %s", r, fault.c_str());
					break;
				}
				lines += (r ? "\n" : "") + line;
			}
			if (st.fault.empty()) {
				st.hashed = true;
				st.md5 = md5Text(lines);
			}
			break;
		}
	}
	for (uint i = 0; i < _sc.getCount(); i++) {
		if (_states[i].hashed && _states[i].fault.empty() && _states[i].room && typeOf(i) != "CommonInteractionScene")
			_states[i].fault = roomFault(i);
	}
	// Then each room, which may fault a sequence it plays.
	for (uint i = 0; i < _sc.getCount(); i++) {
		if (_states[i].hashed && _states[i].fault.empty() && typeOf(i) == "CommonInteractionScene")
			_states[i].fault = roomCheck(i);
	}
	// An op 13 or 14 whose ID no room that may play it has is a fault; one
	// only some lack is noted: there 0x437F30 does nothing (WP-158).
	Common::Array<uint> judged;
	for (uint h = 0; h < _hides.size(); h++) {
		const uint key = _hides[h].sequence * 4096 + _hides[h].step;
		if (Common::find(judged.begin(), judged.end(), key) != judged.end())
			continue;
		judged.push_back(key);
		const uint s = _hides[h].sequence, r = _hides[h].step;
		Common::String lacking;
		for (const Hide &x : _hides) {
			if (x.sequence != s || x.step != r)
				continue;
			if (!x.has)
				lacking += Common::String::format("%s%u %s", lacking.empty() ? "" : ", ", x.room, _sc.getObject(x.room).name.c_str());
		}
		const Common::String what = Common::String::format("step %u: op %u names ID %d", r, tag(s, r), field(s, r, 2));
		bool all = true;
		for (const Hide &x : _hides)
			all = all && (x.sequence != s || x.step != r || !x.has);
		if (all) {
			if (!_seqFaults.contains(s))
				_seqFaults[s] = what + ", which no room that plays it has as a still picture or animation";
		} else if (!lacking.empty()) {
			_clickNotes.push_back(Common::String::format("%u %s: %s, which %s lacks, so there it does nothing", s, _sc.getObject(s).name.c_str(),
			                                             what.c_str(), lacking.c_str()));
		}
	}
	for (const auto &e : _seqFaults) {
		if (_states[e._key].fault.empty())
			_states[e._key].fault = e._value;
	}
}

uint RoomChecker::log() const {
	const char *fn = _sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < _sc.getCount(); i++) {
		const State &st = _states[i];
		if (!st.room)
			continue;
		objects++;
		const MmfwScripts::Object &o = _sc.getObject(i);
		if (!st.fault.empty()) {
			debugC(3, kDebugResource, "room %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), typeOf(i).c_str(), st.fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "room %s %u %s %s %u records, md5 %s", fn, i, o.name.c_str(), typeOf(i).c_str(), o.records, st.md5.c_str());
		}
	}
	for (const Common::String &n : _notes)
		debugC(3, kDebugResource, "room note: %s", n.c_str());
	debugC(3, kDebugResource, "room check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

uint RoomChecker::logClicks() const {
	const char *fn = _sc.getArchive().getFileName().c_str();
	uint objects = 0, failed = 0;
	for (uint i = 0; i < _sc.getCount(); i++) {
		const State &st = _states[i];
		if (!st.click)
			continue;
		objects++;
		const MmfwScripts::Object &o = _sc.getObject(i);
		if (!st.fault.empty()) {
			debugC(3, kDebugResource, "clicks %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), typeOf(i).c_str(), st.fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "clicks %s %u %s %s %u records, md5 %s", fn, i, o.name.c_str(), typeOf(i).c_str(), o.records, st.md5.c_str());
		}
	}
	for (const Common::String &n : _clickNotes)
		debugC(3, kDebugResource, "clicks note: %s", n.c_str());
	debugC(3, kDebugResource, "clicks check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

// The toolbar's types (WP-159), as tools/Get-MmfwScript.ps1's ToolbarRows()
// gives them: their sizes, and what each ToolbarScene tag names (the child
// scene's switch at 0x444AAC; tag 0 the molecule's, 0x444EF0).
const char *const kToolbarTypes[] = {
	"ToolbarScene", "ToolbarData", "InventorySlots", "InventoryData", "AnimationInstance", "Picture", "PictureWithoutLayer", "RawPictureList"
};
const uint16 kToolbarSizes[] = { 10, 20, 28, 8, 10, 10, 8, 10 };

const char *toolbarTagKind(uint16 tag) {
	static const char *const kKinds[] = {
		"obj:ToolbarData", "obj:Picture", "obj:Picture", "obj:InventorySlots", "obj:AnimationInstance", "obj:AnimationInstance",
		"obj:RawPictureList", "point", "obj:AvatarInstance", "obj:PictureWithoutLayer", "obj:InventoryData"
	};
	return tag < ARRAYSIZE(kKinds) ? kKinds[tag] : nullptr;
}

class ToolbarChecker {
public:
	ToolbarChecker(const MmfwScripts &sc, const TerraglyphEngine &engine) : _sc(sc), _room(sc, engine) {}
	uint run();

private:
	bool line(uint i, uint r, Common::String &out, Common::String &fault) const;
	Common::String wholeFault(uint i) const;
	const Common::String &typeOf(uint i) const { return _sc.getTypeName(_sc.getObject(i).type); }

	const MmfwScripts &_sc;
	RoomChecker _room;
	Common::Array<uint32> _cursorIds;
	bool _cursors = false;
};

bool ToolbarChecker::line(uint i, uint r, Common::String &out, Common::String &fault) const {
	const Common::String &type = typeOf(i);
	const byte *p = _sc.getRecord(i, r);
	Common::String a, b;
	if (type == "ToolbarScene") {
		const uint16 t = u16At(p, 0);
		const char *kind = toolbarTagKind(t);
		if (!kind) {
			fault = Common::String::format("tag %u, which Jinx's reader doesn't have", t);
			return false;
		}
		if (Common::String(kind) == "point") {
			out = Common::String::format("%u (%d, %d)", t, s16At(p, 2), s16At(p, 4));
			return true;
		}
		if (!_room.named(s32At(p, 2), kind, a, fault))
			return false;
		out = Common::String::format("%u %s", t, a.c_str());
	} else if (type == "ToolbarData") {
		out = Common::String::format("(%d, %d)-(%d, %d) shut at %d, a step every %d ms of %d px", s16At(p, 0), s16At(p, 2), s16At(p, 4), s16At(p, 6),
		                             s32At(p, 8), s32At(p, 12), s32At(p, 16));
	} else if (type == "InventorySlots") {
		if (!_room.named(s32At(p, 0), "pict", a, fault) || !_room.named(s32At(p, 4), "pict", b, fault))
			return false;
		out = Common::String::format("empty %s full %s at (%d, %d) (%d, %d) (%d, %d) (%d, %d) layers %u %u", a.c_str(), b.c_str(), s16At(p, 8),
		                             s16At(p, 10), s16At(p, 12), s16At(p, 14), s16At(p, 16), s16At(p, 18), s16At(p, 20), s16At(p, 22), u16At(p, 24),
		                             u16At(p, 26));
	} else if (type == "InventoryData") {
		if (!_room.named(s32At(p, 4), "pict", a, fault))
			return false;
		out = Common::String::format("item %d %s cursor %d", s32At(p, 0), a.c_str(), s32At(p, 0) + (int32)MmfwRoom::kItemCursorBase);
	} else if (type == "AnimationInstance") {
		if (!_room.named(s32At(p, 0), "obj:Animation", a, fault))
			return false;
		out = Common::String::format("%s at (%d, %d) layer %u", a.c_str(), s16At(p, 4), s16At(p, 6), u16At(p, 8));
	} else if (type == "Picture") {
		if (!_room.named(s32At(p, 0), "pict", a, fault))
			return false;
		out = Common::String::format("%s at (%d, %d) layer %u", a.c_str(), s16At(p, 4), s16At(p, 6), u16At(p, 8));
	} else if (type == "PictureWithoutLayer") {
		if (!_room.named(s32At(p, 0), "pict", a, fault))
			return false;
		out = Common::String::format("%s at (%d, %d)", a.c_str(), s16At(p, 4), s16At(p, 6));
	} else if (type == "RawPictureList") {
		if (!_room.named(s32At(p, 2), "pict", a, fault))
			return false;
		out = Common::String::format("%u %s %d", u16At(p, 0), a.c_str(), s32At(p, 6));
	} else {
		fault = "not a toolbar type";
		return false;
	}
	return true;
}

Common::String ToolbarChecker::wholeFault(uint i) const {
	const MmfwScripts::Object &o = _sc.getObject(i);
	const Common::String &type = typeOf(i);
	if (o.records == 0)
		return "no records";
	if (type == "ToolbarScene") {
		// Tag 0 once (0x444EF0); 1 to 9 at most once each; 10 any number.
		uint seen[11] = { 0 };
		for (uint r = 0; r < o.records; r++)
			seen[u16At(_sc.getRecord(i, r), 0)]++;
		if (seen[0] != 1)
			return Common::String::format("tag 0 %u times, not once", seen[0]);
		for (uint t = 1; t < 10; t++) {
			if (seen[t] > 1)
				return Common::String::format("tag %u %u times", t, seen[t]);
		}
	} else if (type == "ToolbarData") {
		const byte *p = _sc.getRecord(i, 0);
		if (o.records != 1)
			return Common::String::format("%u records, not 1", o.records);
		if (s32At(p, 12) <= 0 || s32At(p, 16) <= 0)
			return Common::String::format("a step every %d ms of %d px", s32At(p, 12), s32At(p, 16));
	} else if (type == "InventoryData") {
		// Its cursor, 0x8A + its number (0x43EE20), in the application's set.
		for (uint r = 0; r < o.records; r++) {
			const int32 item = s32At(_sc.getRecord(i, r), 0);
			if (item < 0 || item == MmfwRoom::kNoItem)
				return Common::String::format("record %u: item %d, which 0x443E50 takes as no item", r, item);
			const uint32 cursor = (uint32)item + MmfwRoom::kItemCursorBase;
			if (_cursors && Common::find(_cursorIds.begin(), _cursorIds.end(), cursor) == _cursorIds.end())
				return Common::String::format("record %u: item %d's cursor %u isn't in the application's cursor set", r, item, cursor);
		}
	}
	return Common::String();
}

uint ToolbarChecker::run() {
	const char *fn = _sc.getArchive().getFileName().c_str();
	// The application's cursors (MummyApplication +0xBC), for the items'.
	const int root = _sc.getRoot();
	Common::Array<int> set;
	if (root >= 0 && _sc.getTypeName(_sc.getObject(root).type) == "MummyApplication") {
		const int si = _sc.resolveObject((int32)READ_LE_UINT32(_sc.getRecord(root, 0) + MmfwScripts::kApplicationCursors));
		if (si >= 0 && _sc.getCursorSet(si, set)) {
			_cursors = true;
			for (int c : set) {
				MmfwScripts::Cursor cur;
				if (c >= 0 && _sc.getCursor(c, cur))
					_cursorIds.push_back(cur.id);
			}
		}
	}
	uint objects = 0, failed = 0;
	for (uint i = 0; i < _sc.getCount(); i++) {
		const Common::String &type = typeOf(i);
		int k = -1;
		for (uint t = 0; t < ARRAYSIZE(kToolbarTypes); t++) {
			if (type == kToolbarTypes[t])
				k = (int)t;
		}
		if (k < 0)
			continue;
		objects++;
		const MmfwScripts::Object &o = _sc.getObject(i);
		Common::String fault, lines;
		if (_sc.getTypeSize(o.type) != kToolbarSizes[k])
			fault = Common::String::format("a %s of %u bytes, not %u", type.c_str(), _sc.getTypeSize(o.type), kToolbarSizes[k]);
		for (uint r = 0; fault.empty() && r < o.records; r++) {
			Common::String l, f;
			if (!line(i, r, l, f))
				fault = Common::String::format("record %u: %s", r, f.c_str());
			lines += (r ? "\n" : "") + l;
		}
		if (fault.empty())
			fault = wholeFault(i);
		if (!fault.empty()) {
			debugC(3, kDebugResource, "toolbar %s %u %s %s FAIL: %s", fn, i, o.name.c_str(), type.c_str(), fault.c_str());
			failed++;
		} else {
			debugC(3, kDebugResource, "toolbar %s %u %s %s %u records, md5 %s", fn, i, o.name.c_str(), type.c_str(), o.records, md5Text(lines).c_str());
		}
	}
	bool items = false;
	for (uint i = 0; i < _sc.getCount(); i++)
		items = items || typeOf(i) == "InventoryData";
	if (!_cursors && items)
		debugC(3, kDebugResource, "toolbar note %s: its application isn't a MummyApplication with a cursor set (+0xBC), so the items' cursors aren't checked", fn);
	debugC(3, kDebugResource, "toolbar check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

/** The labels Scooby's class plays at once (0x42F690's table, 0x42F72C); it queues the rest until its rest label's key 1 (WP-173) */
bool isUnqueuedLabel(int16 label) {
	static const int16 kLabels[] = { 26, 27, 28, 29, 32, 33, 65, 66, 67, 72, 73, 74, 75, 234, 236, 238, 240 };
	return Common::find(kLabels, kLabels + ARRAYSIZE(kLabels), label) != kLabels + ARRAYSIZE(kLabels);
}

} // End of anonymous namespace

uint checkToolbarObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	bool gen2 = false;
	for (uint t = 0; t < sc.getTypeCount(); t++)
		gen2 = gen2 || sc.getTypeName(t) == "MummyApplication" || sc.getTypeName(t) == "BonusApplication";
	if (!gen2) {
		debugC(3, kDebugResource, "toolbar check %s: not a Gen 2 application, not checked", sc.getArchive().getFileName().c_str());
		return 0;
	}
	ToolbarChecker checker(sc, engine);
	return checker.run();
}

uint checkRoomObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	// Jinx's and Activity Challenge's layouts only: Case File #1 (Gen 3) has
	// the same type names laid out its own way.
	bool gen2 = false;
	for (uint t = 0; t < sc.getTypeCount(); t++)
		gen2 = gen2 || sc.getTypeName(t) == "MummyApplication" || sc.getTypeName(t) == "BonusApplication";
	if (!gen2) {
		debugC(3, kDebugResource, "room check %s: not a Gen 2 application, not checked", sc.getArchive().getFileName().c_str());
		return 0;
	}
	RoomChecker checker(sc, engine);
	checker.run();
	return checker.log();
}

uint checkClickObjects(const MmfwScripts &sc, const TerraglyphEngine &engine) {
	bool gen2 = false;
	for (uint t = 0; t < sc.getTypeCount(); t++)
		gen2 = gen2 || sc.getTypeName(t) == "MummyApplication" || sc.getTypeName(t) == "BonusApplication";
	if (!gen2) {
		debugC(3, kDebugResource, "clicks check %s: not a Gen 2 application, not checked", sc.getArchive().getFileName().c_str());
		return 0;
	}
	RoomChecker checker(sc, engine);
	checker.run();
	return checker.logClicks();
}

Common::String describeGenericScene(const MmfwScripts &sc, uint index, int &room) {
	// 0x44DF40 opens the one field as the room's record, for the room base
	// (0x401CB0, 0x4353C0).
	room = -1;
	const MmfwScripts::Object &o = sc.getObject(index);
	if (sc.getTypeSize(o.type) != 4)
		return Common::String::format("FAIL: a GenericScene of %u bytes, not 4", sc.getTypeSize(o.type));
	if (o.records != 1)
		return Common::String::format("FAIL: %u records, not 1", o.records);
	const int32 v = s32At(sc.getRecord(index, 0), 0);
	if (v == 0)
		return "FAIL: its room is none";
	const int i = sc.resolveObject(v);
	if (i < 0)
		return Common::String::format("FAIL: its room: reference %d doesn't land", v);
	const Common::String &type = sc.getTypeName(sc.getObject(i).type);
	if (type != "CommonInteractionScene")
		return Common::String::format("FAIL: its room: reference %d is object %d, a %s, not a CommonInteractionScene", v, i, type.c_str());
	room = i;
	return Common::String::format("room object %d %s", i, sc.getObject(i).name.c_str());
}

uint checkGenericScenes(const MmfwScripts &sc) {
	const char *fn = sc.getArchive().getFileName().c_str();
	bool gen2 = false;
	for (uint t = 0; t < sc.getTypeCount(); t++)
		gen2 = gen2 || sc.getTypeName(t) == "MummyApplication" || sc.getTypeName(t) == "BonusApplication";
	if (!gen2) {
		debugC(3, kDebugResource, "generic scene check %s: not a Gen 2 application, not checked", fn);
		return 0;
	}
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		if (sc.getTypeName(o.type) != "GenericScene")
			continue;
		objects++;
		int room;
		const Common::String line = describeGenericScene(sc, i, room);
		if (room < 0)
			failed++;
		debugC(3, kDebugResource, "generic scene %s %u %s GenericScene %s", fn, i, o.name.c_str(), line.c_str());
	}
	debugC(3, kDebugResource, "generic scene check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

uint checkChances(const MmfwScripts &sc) {
	// 0x43C650 reads offsets 4, 8 and 12 of theCommonApplicationData into the
	// stage's +0x4F0 to +0x4F8; 0x43CFE0 picks one by level; 0x43E6B0 plays
	// tag 7's sequence when a draw of 0 to 100 is under it (WP-168).
	const char *fn = sc.getArchive().getFileName().c_str();
	bool gen2 = false;
	for (uint t = 0; t < sc.getTypeCount(); t++)
		gen2 = gen2 || sc.getTypeName(t) == "MummyApplication" || sc.getTypeName(t) == "BonusApplication";
	if (!gen2) {
		debugC(3, kDebugResource, "chance check %s: not a Gen 2 application, not checked", fn);
		return 0;
	}
	uint objects = 0, failed = 0;
	for (uint i = 0; i < sc.getCount(); i++) {
		const MmfwScripts::Object &o = sc.getObject(i);
		if (sc.getTypeName(o.type) != "CommonApplicationData")
			continue;
		objects++;
		Common::String line;
		if (sc.getTypeSize(o.type) < 20 || o.records < 1) {
			line = Common::String::format("FAIL: %u records of %u bytes, not one of 20", o.records, sc.getTypeSize(o.type));
		} else {
			const byte *p = sc.getRecord(i, 0);
			const int32 c[3] = { s32At(p, 4), s32At(p, 8), s32At(p, 12) };
			line = Common::String::format("Spooky %d, Spookier %d, Spooktacular %d", c[0], c[1], c[2]);
			for (uint k = 0; k < 3; k++) {
				if (c[k] < 0 || c[k] > 100) {
					line = Common::String::format("FAIL: the chance at level %u is %d, not 0 to 100; ", k, c[k]) + line;
					break;
				}
			}
		}
		if (line.hasPrefix("FAIL"))
			failed++;
		debugC(3, kDebugResource, "chance %s %u %s CommonApplicationData %s", fn, i, o.name.c_str(), line.c_str());
	}
	debugC(3, kDebugResource, "chance check %s: %u objects, %u failed", fn, objects, failed);
	return failed;
}

bool isRoomType(const Common::String &type) {
	for (uint k = 0; k < ARRAYSIZE(kRoomTypes); k++) {
		if (type == kRoomTypes[k])
			return true;
	}
	return false;
}

Common::String describeRoomRecord(const MmfwScripts &sc, const TerraglyphEngine &engine, uint index, uint record) {
	if (index >= sc.getCount() || record >= sc.getObject(index).records || !isRoomType(sc.getTypeName(sc.getObject(index).type)))
		return "FAIL: not a record of a room type";
	RoomChecker checker(sc, engine);
	Common::String line, fault;
	return checker.roomLine(index, record, line, fault) ? line : "FAIL: " + fault;
}

MmfwRoom::MmfwRoom(TerraglyphEngine &engine, MmfwGameState &state) : _engine(engine), _state(state) {
}

MmfwRoom::~MmfwRoom() {
	close();
}

int32 MmfwRoom::findTagged(uint16 tag) const {
	for (const MmfwTagged &t : _records) {
		if (t.tag == tag)
			return t.value;
	}
	return 0;
}

int MmfwRoom::findSequence(int32 id) const {
	// The room's sequence sets (tag 23), in record order.
	for (const MmfwTagged &t : _records) {
		if (t.tag != 23)
			continue;
		const int set = _scripts->resolveObject(t.value);
		if (set < 0 || _scripts->getTypeName(_scripts->getObject(set).type) != "SequenceSet" || _scripts->getTypeSize(_scripts->getObject(set).type) != 8)
			continue;
		for (uint r = 0; r < _scripts->getObject(set).records; r++) {
			const byte *p = _scripts->getRecord(set, r);
			if (s32At(p, 0) == id)
				return _scripts->resolveObject(s32At(p, 4));
		}
	}
	return -1;
}

int MmfwRoom::findAvatar(int32 id) const {
	for (uint k = 0; k < _avatars.size(); k++) {
		if (_avatars[k]->id == id)
			return (int)k;
	}
	return -1;
}

bool MmfwRoom::load(const MmfwScripts &sc, int room, int scene, Common::String &summary) {
	_scripts = &sc;
	_room = room;
	_scene = scene;
	if (room < 0 || (uint)room >= sc.getCount() || sc.getTypeName(sc.getObject(room).type) != "CommonInteractionScene" || !readTagged(sc, room, _records)) {
		warning("MMFW: object %d isn't a CommonInteractionScene with records; scene %d can't be built", room, scene);
		return false;
	}
	_name = sc.getObject(room).name;
	// The base writes its scene to slot 2 (0x4353C0).
	_state.slots[MmfwGameState::kSlotScene] = (uint32)scene;

	const auto objectOfType = [&](int32 v, const char *type) {
		const int i = sc.resolveObject(v);
		return i >= 0 && sc.getTypeName(sc.getObject(i).type) == type ? i : -1;
	};
	const auto fail = [&](uint r, const Common::String &what) {
		warning("MMFW: %s, record %u: %s; left out", _name.c_str(), r, what.c_str());
	};
	Common::String outOfScope;
	for (uint r = 0; r < _records.size(); r++) {
		const MmfwTagged &t = _records[r];
		switch (t.tag) {
		case 0: {
			MmfwScripts::Resource bg = { (uint32)t.value };
			const Common::String wrong = decodeScenePicture(_engine, bg, _background, _backgroundBlend);
			if (!wrong.empty())
				fail(r, "its background, " + wrong);
			break;
		}
		case 1:
			_music.value = (uint32)t.value;
			break;
		case 2: {
			const int e = objectOfType(t.value, "ExitMolecule");
			if (e < 0 || sc.getTypeSize(sc.getObject(e).type) != 22) {
				fail(r, "its exits aren't an ExitMolecule");
				break;
			}
			for (uint k = 0; k < sc.getObject(e).records; k++) {
				const byte *p = sc.getRecord(e, k);
				Exit x;
				x.scene = s32At(p, 0);
				x.rect = Common::Rect(s16At(p, 4), s16At(p, 6), MAX(s16At(p, 4), s16At(p, 8)), MAX(s16At(p, 6), s16At(p, 10)));
				x.layer = u16At(p, 12);
				x.hint = s32At(p, 14);
				x.cursor = (uint32)s32At(p, 18);
				_exits.push_back(x);
			}
			break;
		}
		case 3: {
			const int list = objectOfType(t.value, "AvatarInstance");
			if (list < 0 || sc.getTypeSize(sc.getObject(list).type) != 14) {
				fail(r, "its gang isn't an AvatarInstance");
				break;
			}
			for (uint k = 0; k < sc.getObject(list).records; k++) {
				Common::String wrong;
				Common::SharedPtr<Avatar> a = loadAvatar(sc.getRecord(list, k), wrong);
				if (!a) {
					warning("MMFW: %s, avatar %u of %s: %s; left out", _name.c_str(), k, sc.getObject(list).name.c_str(), wrong.c_str());
					continue;
				}
				_avatars.push_back(a);
			}
			break;
		}
		case 9: {
			// The toolbar (WP-159): the ToolbarMolecule (0x444EF0) at +0xF0.
			Common::String wrong;
			if (!loadToolbar(t.value, wrong)) {
				fail(r, "its toolbar, " + wrong);
				_toolbar = Toolbar();
			}
			break;
		}
		case 12: {
			// The wrong item's lines (+0xF4, +0xFC), said in turn (0x437FD0).
			const int s = objectOfType(t.value, "CharacterWithSound");
			if (s < 0 || sc.getTypeSize(sc.getObject(s).type) != 8) {
				fail(r, "its wrong item's lines aren't a CharacterWithSound");
				break;
			}
			for (uint k = 0; k < sc.getObject(s).records; k++) {
				_wrongAvatars.push_back(s32At(sc.getRecord(s, k), 0));
				_wrongSounds.push_back(s32At(sc.getRecord(s, k), 4));
			}
			break;
		}
		case 8:
		case 11: {
			const char *type = t.tag == 8 ? "Clickable" : "AnimationObject";
			const int list = objectOfType(t.value, type);
			if (list < 0 || sc.getTypeSize(sc.getObject(list).type) != (t.tag == 8 ? 12 : 14)) {
				fail(r, Common::String::format("it isn't a %s", type));
				break;
			}
			for (uint k = 0; k < sc.getObject(list).records; k++) {
				const byte *p = sc.getRecord(list, k);
				Placed pl;
				pl.id = s32At(p, 0);
				const int anim = objectOfType(s32At(p, t.tag == 8 ? 8 : 6), "Animation");
				pl.player.reset(new MmfwAnimPlayer());
				if (anim < 0 || !pl.player->load(sc, anim, _engine, (int16)u16At(p, 4))) {
					warning("MMFW: %s, %s %u of %s can't run; left out", _name.c_str(), type, k, sc.getObject(list).name.c_str());
					continue;
				}
				pl.name = sc.getObject(anim).name;
				if (t.tag == 8) {
					pl.clicks = u16At(p, 6); // its click labels, from 2 (0x431CF0)
					// One its animation lacks still takes its turn, as in the
					// game, and the click shows nothing (WP-170).
					const Common::Array<int16> &labels = pl.player->getAnimation().getLabels();
					for (uint n = 2; n < pl.clicks + 2; n++) {
						if (Common::find(labels.begin(), labels.end(), (int16)n) == labels.end()) {
							warning("MMFW: %s, object %d %s, record %u: clickable %d has %u click labels, but its %s has no label %u", _name.c_str(), list,
							        sc.getObject(list).name.c_str(), k, pl.id, pl.clicks, pl.name.c_str(), n);
							break;
						}
					}
				} else {
					pl.cursor = (uint32)s32At(p, 10);
				}
				pl.player->setSilent(_silent);
				// It starts at its first frame, as an avatar at its rest
				// label (Inferred, WP-158: a clickable's label 1 is its rest).
				if (!pl.player->getAnimation().getLabels().empty())
					pl.player->gotoLabel(pl.player->getAnimation().getLabels()[0]);
				(t.tag == 8 ? _clickables : _animations).push_back(pl);
			}
			break;
		}
		case 10: {
			const int list = objectOfType(t.value, "PictureObject");
			if (list < 0 || sc.getTypeSize(sc.getObject(list).type) != 22) {
				fail(r, "it isn't a PictureObject");
				break;
			}
			for (uint k = 0; k < sc.getObject(list).records; k++) {
				const byte *p = sc.getRecord(list, k);
				Still s;
				s.id = s32At(p, 0);
				s.hint = s32At(p, 14);
				s.cursor = (uint32)s32At(p, 18);
				s.layer = u16At(p, 8);
				s.at = Common::Point(s16At(p, 10), s16At(p, 12));
				const Common::String bad = decodeScenePicture(_engine, MmfwScripts::Resource{ (uint32)s32At(p, 4) }, s.surface, s.blend);
				if (!bad.empty()) {
					warning("MMFW: %s, picture %u of %s: %s; left out", _name.c_str(), k, sc.getObject(list).name.c_str(), bad.c_str());
					continue;
				}
				_stills.push_back(s);
			}
			break;
		}
		case 4: case 6: case 19: case 20: case 21: case 23:
			// The arrival's: read by arrive().
			break;
		case 17: {
			// The idle timer's first sequences (0x43666B, +0x124), a list ops
			// 17 to 19 change while the room is open (WP-167).
			const int s = sc.resolveObject(t.value);
			if (s < 0 || sc.getTypeSize(sc.getObject(s).type) != 4)
				break;
			for (uint k = 0; k < sc.getObject(s).records; k++)
				_idleList.push_back(s32At(sc.getRecord(s, k), 0));
			break;
		}
		case 5: case 7: case 14: case 15: case 16: case 18: case 22:
			// The clicks' and the idle timer's (WP-158): read when they run.
			break;
		default:
			// A tag the reader (0x436CE0) doesn't have: logged.
			outOfScope += Common::String::format("%s%u", outOfScope.empty() ? "" : ", ", t.tag);
			break;
		}
	}
	if (!_background) {
		warning("MMFW: %s has no background it can draw; scene %d can't be built", _name.c_str(), scene);
		return false;
	}
	checkStatementObjects();
	checkExitScenes();
	checkSceneNumbers();
	readApplicationData();
	// The room's constructor runs the refresh once (0x401CB0).
	refreshToolbar();
	buildRegions();
	Common::String toolbar = "no toolbar";
	if (_toolbar.built)
		toolbar = Common::String::format("the toolbar %s, shut at x %d, %u item pictures, Scrappy %s", _toolbar.name.c_str(), _toolbar.x,
		                                 _toolbar.items.size(), _toolbar.scrappy ? "placed" : "left out");
	summary = Common::String::format("%s (object %d) as scene %d: background %s, music %s, %u avatars, %u pictures, %u animations, %u clickables, "
	                                 "%u exits; %s; %u wrong item lines%s%s",
	                                 _name.c_str(), room, scene, _engine.describeResource(findTagged(0), true).c_str(),
	                                 _engine.describeResource(_music.value, false).c_str(), _avatars.size(), _stills.size(), _animations.size(),
	                                 _clickables.size(), _exits.size(), toolbar.c_str(), _wrongSounds.size(),
	                                 outOfScope.empty() ? "" : "; tags not read: ", outOfScope.c_str());
	return true;
}

void MmfwRoom::checkStatementObjects() const {
	for (const MmfwTagged &t : _records) {
		const int pool = t.tag == 19 || t.tag == 20 ? _scripts->resolveObject(t.value) : -1;
		if (pool < 0 || _scripts->getTypeSize(_scripts->getObject(pool).type) != 4)
			continue;
		for (uint k = 0; k < _scripts->getObject(pool).records; k++) {
			const int st = _scripts->resolveObject(s32At(_scripts->getRecord(pool, k), 0));
			Common::Array<MmfwTagged> conditions;
			if (st < 0 || !readTagged(*_scripts, st, conditions))
				continue;
			for (const MmfwTagged &c : conditions) {
				if (c.tag != 3)
					continue;
				bool placed = false;
				for (const Still &s : _stills)
					placed = placed || s.id == c.value;
				for (const Placed &p : _animations)
					placed = placed || p.id == c.value;
				if (!placed)
					warning("MMFW: %s, logic statement %d %s waits for a click on ID %d, which is neither a picture nor an animation of the room; it can't hold",
					        _name.c_str(), st, _scripts->getObject(st).name.c_str(), c.value);
			}
		}
	}
}

void MmfwRoom::checkExitScenes() const {
	const auto leads = [this](int32 scene) {
		for (const Exit &x : _exits)
			if (x.scene == scene)
				return true;
		return false;
	};
	for (const MmfwTagged &t : _records) {
		const int o = t.tag == 5 || t.tag == 19 || t.tag == 20 || t.tag == 22 ? _scripts->resolveObject(t.value) : -1;
		if (o < 0)
			continue;
		const uint size = _scripts->getTypeSize(_scripts->getObject(o).type);
		for (uint k = 0; k < _scripts->getObject(o).records; k++) {
			const int32 v = size >= 4 ? s32At(_scripts->getRecord(o, k), 0) : -1;
			if (t.tag == 5 || t.tag == 22) {
				if (size == 8 && !leads(v))
					warning("MMFW: %s, %s %d %s names scene %d, which no exit of the room leads to; it isn't used", _name.c_str(),
					        t.tag == 5 ? "exit sequences" : "first-time exits", o, _scripts->getObject(o).name.c_str(), v);
				continue;
			}
			const int st = size == 4 ? _scripts->resolveObject(v) : -1;
			Common::Array<MmfwTagged> conditions;
			if (st < 0 || !readTagged(*_scripts, st, conditions))
				continue;
			for (const MmfwTagged &c : conditions)
				if (c.tag == 4 && !leads(c.value))
					warning("MMFW: %s, logic statement %d %s waits for a click on the exit to scene %d, which the room doesn't have; it can't hold",
					        _name.c_str(), st, _scripts->getObject(st).name.c_str(), c.value);
		}
	}
}

void MmfwRoom::checkSceneNumbers() const {
	// The application's switch (0x402861): its table (0x403D30) has a case for
	// each scene but 30 and 39 to 49, and ends at 51.
	const auto hasCase = [](int32 scene) {
		return (scene >= 0 && scene <= 29) || (scene >= 31 && scene <= 38) || scene == 50 || scene == 51;
	};
	for (const Exit &x : _exits) {
		if (!hasCase(x.scene))
			warning("MMFW: %s, an exit leads to scene %d, which the game's switch has no case for", _name.c_str(), x.scene);
	}
	Common::Array<int32> entrances;
	static const uint16 kEntranceTags[] = { 4, 21 };
	for (const uint16 tag : kEntranceTags) {
		for (const MmfwTagged &t : _records) {
			const int set = t.tag == tag ? _scripts->resolveObject(t.value) : -1;
			if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8)
				continue;
			for (uint k = 0; k < _scripts->getObject(set).records; k++) {
				const int32 scene = s32At(_scripts->getRecord(set, k), 0);
				if (tag == 4)
					entrances.push_back(scene);
				else if (Common::find(entrances.begin(), entrances.end(), scene) == entrances.end())
					warning("MMFW: %s, first-time entrances %d %s names scene %d, which no entrance of the room is from; it isn't used", _name.c_str(), set,
					        _scripts->getObject(set).name.c_str(), scene);
			}
		}
	}
	for (const MmfwTagged &t : _records) {
		const int set = t.tag == 23 ? _scripts->resolveObject(t.value) : -1;
		if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8)
			continue;
		for (uint k = 0; k < _scripts->getObject(set).records; k++) {
			const int sequence = _scripts->resolveObject(s32At(_scripts->getRecord(set, k), 4));
			Common::Array<MmfwTagged> steps;
			if (sequence < 0 || !readTagged(*_scripts, sequence, steps))
				continue;
			for (uint n = 0; n < steps.size(); n++) {
				if (steps[n].tag == 9 && !hasCase(steps[n].value))
					warning("MMFW: %s, sequence %d %s, step %u goes to scene %d, which the game's switch has no case for", _name.c_str(), sequence,
					        _scripts->getObject(sequence).name.c_str(), n, steps[n].value);
			}
		}
	}
}

Common::String MmfwRoom::chooseEntrance(int previous, int32 &sequence) {
	sequence = -1;
	// The entrance set (tag 4): its sequences for the scene before.
	Common::Array<int32> ids;
	for (const MmfwTagged &t : _records) {
		const int set = t.tag == 4 ? _scripts->resolveObject(t.value) : -1;
		if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8)
			continue;
		for (uint r = 0; r < _scripts->getObject(set).records; r++) {
			const byte *p = _scripts->getRecord(set, r);
			if (s32At(p, 0) == previous)
				ids.push_back(s32At(p, 4));
		}
	}
	if (ids.empty())
		return Common::String::format("no entrance from scene %d", previous);
	// 0x437AF0: the first-time set (tag 21).
	int mode = 2;
	int32 flag = -1;
	for (const MmfwTagged &t : _records) {
		const int set = t.tag == 21 ? _scripts->resolveObject(t.value) : -1;
		if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8 || flag >= 0)
			continue;
		for (uint r = 0; r < _scripts->getObject(set).records && flag < 0; r++) {
			const byte *p = _scripts->getRecord(set, r);
			if (s32At(p, 0) == previous && s32At(p, 4) >= 0 && s32At(p, 4) < (int32)MmfwGameState::kFlags)
				flag = s32At(p, 4);
		}
	}
	if (flag >= 0) {
		mode = _state.flags[flag] ? 1 : 0;
		_state.flags[flag] = 1;
	}
	// 0x437BB0: the first; one at random after it; or any.
	uint pick;
	if (mode == 0) {
		pick = 0;
	} else if (mode == 1) {
		if (ids.size() < 2)
			return Common::String::format("from scene %d, flag %d set, and its one entrance is the first time's: none", previous, flag);
		pick = 1 + _engine.getRandomNumber(ids.size() - 2);
	} else {
		pick = _engine.getRandomNumber(ids.size() - 1);
	}
	sequence = ids[pick];
	_entranceMode = mode;
	_entrancePick = (int)pick;
	return Common::String::format("entrance from scene %d, %s, %u of %u: sequence %d", previous,
	                              mode == 0 ? Common::String::format("the first time (flag %d)", flag).c_str() :
	                              mode == 1 ? Common::String::format("again (flag %d set), one at random after the first", flag).c_str() :
	                                          "not in the first-time set, any at random",
	                              pick, ids.size(), sequence);
}

Common::String MmfwRoom::arrive(int previous, uint32 now) {
	Common::String chose;
	int32 sequence = -1;
	const byte mark = _scene >= 0 && _scene < (int)MmfwGameState::kMarks ? _state.marks[_scene] : 1;
	bool first = false;
	for (const MmfwTagged &t : _records)
		first = first || t.tag == 6;
	if (mark == 0 && first) {
		sequence = findTagged(6);
		_firstArrival = true;
		chose = Common::String::format("the first arrival, mark %u: sequence %d", mark, sequence);
	}
	// The logic pool (tag 19), its context (3, 3, ..., the scene before).
	const int32 logic[6] = { 3, 3, 0, 0, 0, previous };
	for (uint r = 0; r < _records.size() && chose.empty(); r++) {
		const int pool = _records[r].tag == 19 ? _scripts->resolveObject(_records[r].value) : -1;
		for (uint k = 0; pool >= 0 && k < _scripts->getObject(pool).records && chose.empty(); k++) {
			const int st = _scripts->resolveObject(s32At(_scripts->getRecord(pool, k), 0));
			Common::Array<MmfwTagged> conditions;
			if (st < 0 || !readTagged(*_scripts, st, conditions))
				continue;
			const int32 id = evaluateStatement(conditions, logic, _state, mark);
			if (id >= 0) {
				sequence = id;
				chose = Common::String::format("mark %u; logic statement %s: sequence %d", mark, _scripts->getObject(st).name.c_str(), id);
			}
		}
	}
	if (chose.empty())
		chose = Common::String::format("mark %u; ", mark) + chooseEntrance(previous, sequence);
	_arrivalSequence = sequence;
	if (sequence >= 0 && !playSequence(sequence, now))
		chose += ", which its sets don't have";

	// The startup pool (tag 20), each statement that holds run silently,
	// its context (5, 3, ..., the scene before).
	const int32 startup[6] = { 5, 3, 0, 0, 0, previous };
	for (const MmfwTagged &t : _records) {
		const int pool = t.tag == 20 ? _scripts->resolveObject(t.value) : -1;
		for (uint k = 0; pool >= 0 && k < _scripts->getObject(pool).records; k++) {
			const int st = _scripts->resolveObject(s32At(_scripts->getRecord(pool, k), 0));
			Common::Array<MmfwTagged> conditions;
			if (st < 0 || !readTagged(*_scripts, st, conditions))
				continue;
			const int32 id = evaluateStatement(conditions, startup, _state, mark);
			if (id < 0)
				continue;
			MmfwSequencePlayer silent;
			const int object = findSequence(id);
			chose += Common::String::format("; startup %s: sequence %d, silently", _scripts->getObject(st).name.c_str(), id);
			if (object >= 0 && silent.start(*_scripts, object, true))
				silent.run(*this, now);
		}
	}
	debugC(1, kDebugScript, "room %s: %s", _name.c_str(), chose.c_str());
	// The arrival's sequence plays through the sequence state, which then
	// sets the normal state; with none, the normal state now (WP-158).
	if (isBusy()) {
		_mode = kModeSequence;
		_exitSequence = false;
	} else {
		enterNormal(now);
	}
	return chose;
}

bool MmfwRoom::playSequence(int32 id, uint32 now) {
	const int object = findSequence(id);
	if (object < 0) {
		warning("MMFW: %s's sequence sets have no sequence %d", _name.c_str(), id);
		return false;
	}
	return playSequenceObject(object, now);
}

bool MmfwRoom::playSequenceObject(int object, uint32 now) {
	if (!_sequence.start(*_scripts, object, false))
		return false;
	_sequence.run(*this, now);
	return true;
}

bool MmfwRoom::say(int32 id, MmfwScripts::Resource sound, uint32 now) {
	const int k = findAvatar(id);
	if (k < 0) {
		warning("MMFW: %s, sequence %s: avatar %d isn't in the room, so its line %s isn't said", _name.c_str(), _sequence.getName().c_str(), id,
		        _engine.describeResource(sound.value, false).c_str());
		return false;
	}
	return sayAs(*_avatars[k], sound, now, _sequence.isRunning(), "sequence " + _sequence.getName());
}

bool MmfwRoom::sayAs(Avatar &a, MmfwScripts::Resource sound, uint32 now, bool fromSequence, const Common::String &who) {
	const MmfwArchive *archive = MmfwScripts::findResource(_engine.getResourceArchives(), sound, false);
	const MmfwSounds *sounds = archive ? _engine.getSounds(archive) : nullptr;
	if (!sounds || sound.getMember() >= sounds->getCount()) {
		warning("MMFW: %s, %s: %s's line 0x%08x is in no open sounds archive", _name.c_str(), who.c_str(), a.name.c_str(), sound.value);
		return false;
	}
	if (a.talking)
		lineEnded(a, now);
	a.line = sound;
	a.lip.clear();
	sounds->readLipSync(sound.getMember(), a.lip);
	a.lengthMs = sounds->getLengthMs(sound.getMember());
	if (!_silent && !_engine.playSound(*sounds, sound.getMember(), a.voice)) {
		warning("MMFW: %s: %s's line %s can't be played", _name.c_str(), a.name.c_str(), _engine.describeResource(sound.value, false).c_str());
		return false;
	}
	debugC(1, kDebugAudio, "room %s: %s says %s, %u ms, %u lip-sync bytes%s", _name.c_str(), a.name.c_str(),
	       _engine.describeResource(sound.value, false).c_str(), a.lengthMs, a.lip.size(), _silent ? ", silently" : "");
	// 0x4416C0: the talking label, with the stop (0x44172A), then the lips
	// every tick (tag 4). Scooby's class queues the line until his rest
	// label's key 1 (0x42F620), when nothing of his plays; here it starts at
	// once, so without the stop (WP-173).
	goLabel(a, kTalkLabel, !a.keyedClass);
	a.talking = true;
	a.fromSequence = fromSequence;
	a.startedAt = now;
	a.ticks = 0;
	a.mouth = 0;
	a.mouthsShown.clear();
	return true;
}

void MmfwRoom::tickMouth(Avatar &a, uint32 place) {
	static const char kDigits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
	a.mouth = pickMouth(a.lip, place, a.thresholds, a.ticks == 0 ? 0 : a.mouth);
	a.mouthsShown += kDigits[MIN(a.mouth, 35)];
	a.ticks++;
}

void MmfwRoom::lineEnded(Avatar &a, uint32 now) {
	if (!a.talking)
		return;
	a.talking = false;
	g_system->getMixer()->stopHandle(a.voice);
	SaidLine said;
	const Common::String mouths = describeMouths(a.lip, a.lengthMs, a.thresholds, a.tick);
	const MmfwArchive *archive = MmfwScripts::findResource(_engine.getResourceArchives(), a.line, false);
	said.probe = Common::String::format("mouths %s %s %u: %u ms, %u lip-sync bytes, %u ticks of %u ms, %s", a.name.c_str(),
	                                    archive ? archive->getFileName().c_str() : "?", a.line.getMember(), a.lengthMs, a.lip.size(), mouths.size(),
	                                    a.tick, mouths.c_str());
	said.shown = a.mouthsShown;
	debugC(2, kDebugScript, "room %s: line ended, %s; shown %s", _name.c_str(), said.probe.c_str(), said.shown.c_str());
	_said.push_back(said);
	// Back to rest when the line ends (Inferred: 0x440320 counts the line
	// done; the avatar's talking label loops until it's sent elsewhere), with
	// the stop (0x441B0C).
	goLabel(a, a.restLabel, true);
	// A sequence's line ends its wait (0x440320); a click's or the idle
	// timer's (0x42FF20) only the room's talking.
	if (a.fromSequence)
		_sequence.lineEnded();
	a.fromSequence = false;
}

void MmfwRoom::playLabel(int32 id, int32 label, uint32 now) {
	const int k = findAvatar(id);
	if (k < 0) {
		warning("MMFW: %s, sequence %s: avatar %d isn't in the room, so its label %d isn't played", _name.c_str(), _sequence.getName().c_str(), id,
		        label);
		return;
	}
	playFromRest(*_avatars[k], (int16)label, now);
}

void MmfwRoom::playFromRest(Avatar &a, int16 label, uint32 now) {
	// 0x441A10: the voice stopped and its line over, the rest label (0x441A2D),
	// then this one (0x441AE5), each with the stop. A label Scooby's class
	// queues starts in the game once nothing of his plays; here it starts at
	// once, so it cuts nothing.
	const bool stop = !a.keyedClass || isUnqueuedLabel(label);
	if (stop)
		cutLine(a, now);
	goLabel(a, a.restLabel, stop);
	goLabel(a, label, stop);
}

void MmfwRoom::cutLine(Avatar &a, uint32 now) {
	if (!a.talking)
		return;
	debugC(1, kDebugScript, "room %s: %s's line cut off after %u ms of %u", _name.c_str(), a.name.c_str(), now - a.startedAt, a.lengthMs);
	g_system->getMixer()->stopHandle(a.voice);
	// Its end is called back, as a whole line's is (0x40EAA0).
	if (a.fromSequence)
		_sequence.lineEnded();
	a.talking = a.fromSequence = false;
}

bool MmfwRoom::hasAvatarLabel(int32 id, int32 label) const {
	const int k = findAvatar(id);
	if (k < 0)
		return true;
	const Common::Array<int16> &labels = _avatars[k]->player->getAnimation().getLabels();
	return Common::find(labels.begin(), labels.end(), (int16)label) != labels.end();
}

bool MmfwRoom::playFilm(MmfwScripts::Resource film, uint32 now) {
	// 0x440F30: the room's view hidden (0x430750), and the film in its place.
	for (const MmfwArchive *a : _engine.getMmfwArchives()) {
		const MmfwFilms *films = a->getArchiveId() == film.getArchiveId() ? _engine.getFilms(a) : nullptr;
		if (films && film.getMember() < films->getCount())
			return startFilm(*films, film.getMember(), now);
	}
	warning("MMFW: %s, sequence %s: film 0x%08x is in no open films archive; skipped", _name.c_str(), _sequence.getName().c_str(), film.value);
	_films.push_back(ShownFilm());
	_films.back().name = Common::String::format("0x%08x", film.value);
	return false;
}

bool MmfwRoom::startFilm(const MmfwFilms &films, uint index, uint32 now) {
	Common::SharedPtr<MmfwFilmPlayer> p(new MmfwFilmPlayer());
	const bool started = p->start(films, index, _silent, now);
	_filmShown = ShownFilm();
	_filmShown.name = p->getName();
	_filmShown.startedAt = _filmShown.endedAt = now;
	if (!started) {
		_films.push_back(_filmShown);
		return false;
	}
	_film = p;
	_filmShown.first = hashScreen();
	debugC(1, kDebugScript, "room %s: film %s starts%s", _name.c_str(), _filmShown.name.c_str(), _silent ? ", silently" : "");
	return true;
}

void MmfwRoom::filmOver(uint32 now) {
	// 0x440370, or Escape: the room's view back (0x430770).
	const MmfwFilmReader &r = _film->getReader();
	_film->stopSounds();
	_filmShown.frames = r.getFrames();
	_filmShown.length = r.getDue();
	_filmShown.endedAt = now;
	_filmShown.waited = _film->getWaited();
	_filmShown.ended = _film->hasEnded() && r.getFault().empty();
	_filmShown.last = hashScreen();
	debugC(1, kDebugScript, "room %s: film %s %s, %u frames, %u ms, %u ms on the clock, %u of them waiting for its sound", _name.c_str(),
	       _filmShown.name.c_str(), _filmShown.ended ? "ended" : "stopped", _filmShown.frames, _filmShown.length, now - _filmShown.startedAt,
	       _film->getWaited());
	_films.push_back(_filmShown);
	_film.reset();
}

Common::String MmfwRoom::hashScreen() const {
	if (!_silent)
		return Common::String();
	Graphics::ManagedSurface frame;
	compose(frame);
	return hashRgba(frame.rawSurface());
}

Common::Array<MmfwRoom::ShownFilm> MmfwRoom::takeFilms() {
	Common::Array<ShownFilm> out;
	out.swap(_films);
	return out;
}

Common::String MmfwRoom::playSequenceAlone(int object, uint32 now) {
	if (_mode != kModeNormal || isBusy())
		return "the room is busy with " + describeUnquiet();
	// The sequence state, as the game plays every one: in the normal state
	// the idle timer would start another in its place. Set first, since the
	// sequence's own steps can leave the room.
	leaveNormal();
	_mode = kModeSequence;
	_exitSequence = false;
	return playSequenceObject(object, now) ? Common::String() : Common::String("it can't be read");
}

Common::String MmfwRoom::playFilmAlone(const MmfwFilms &films, uint index, uint32 now) {
	if (_mode != kModeNormal || isBusy())
		return "the room is busy with " + describeUnquiet();
	if (!startFilm(films, index, now))
		return "it can't be read (see the log for why)";
	// The sequence state with no sequence: update() ends it with the film.
	leaveNormal();
	_mode = kModeSequence;
	_exitSequence = false;
	return Common::String();
}

void MmfwRoom::stopFilm() {
	if (_film)
		filmOver(_now);
}

void MmfwRoom::stopAnimation() {
	// 0x439F60, and the room's view back.
	if (!_fullScreen)
		return;
	debugC(1, kDebugScript, "room %s: animation %s ended", _name.c_str(), _fullScreenPlayer->getAnimation().getName().c_str());
	_fullScreenPlayer->stopSounds();
	_fullScreenPlayer.reset();
	_fullScreen = false;
}

void MmfwRoom::cutLines(uint32 now) {
	// 0x4401A0: each of the room's avatars to label 2 through its +8
	// (0x441A10), which stops its voice first. Scrappy isn't one of them.
	for (const Common::SharedPtr<Avatar> &a : _avatars) {
		cutLine(*a, now);
		playLabel(a->id, 2, now);
	}
}

bool MmfwRoom::skip(uint32 now) {
	_now = now;
	if (_sequence.isRunning())
		_sequence.skip(*this, now);
	else if (_film)
		stopFilm(); // film_play's
	else
		return false;
	buildRegions();
	return true;
}

bool MmfwRoom::playAnimation(int object, uint32 now) {
	// 0x439E30: the room's view hidden (0x430750), and the animation in its
	// place, from label 1.
	Common::SharedPtr<MmfwAnimPlayer> p(new MmfwAnimPlayer());
	if (object < 0 || !p->load(*_scripts, object, _engine, 0)) {
		warning("MMFW: %s, sequence %s: animation %d can't run; skipped", _name.c_str(), _sequence.getName().c_str(), object);
		return false;
	}
	p->setSilent(_silent);
	p->gotoLabel(1);
	p->update(now);
	_fullScreenPlayer = p;
	_fullScreen = true;
	return true;
}

void MmfwRoom::setMusic(bool on) {
	_musicOn = on;
	if (_silent) {
		debugC(1, kDebugAudio, "room %s: music %s, silently", _name.c_str(), on ? "on" : "off");
		return;
	}
	if (on)
		_engine.playGen2Music(_music.value, true);
	else
		_engine.stopGen2Music();
}

bool MmfwRoom::update(uint32 now) {
	bool changed = false;
	_now = now;
	for (Avatar *ap : allAvatars()) {
		Avatar &a = *ap;
		if (a.keyHeld)
			continue;
		changed |= a.player->update(now);
		// Its keys (WP-158).
		for (int32 key = a.player->takeFiredKey(); key >= 0; key = a.player->takeFiredKey()) {
			if (key == 0) {
				goLabel(a, a.restLabel, false); // 0x4418A0: 0x4064C0 with its rest label, no stop
			} else if (key == 2) {
				a.keyHeld = true; // 0x441820: 0x406530, its time the hold
				break;
			} else if (key == 1 && a.keyedClass) {
				a.keyedBusy = false; // 0x42F810, with no label queued (+0x40)
			}
		}
	}
	for (const Placed &p : _animations) {
		if (p.shown)
			changed |= p.player->update(now);
	}
	for (const Placed &p : _clickables)
		changed |= p.player->update(now);
	if (_fullScreen) {
		changed |= _fullScreenPlayer->update(now);
		if (_fullScreenPlayer->hasEnded() || (_fullScreenPlayer->isHeld() && _fullScreenPlayer->getLabel() == MmfwAnimation::kEndLabel)) {
			stopAnimation();
			changed = true;
		}
	}
	if (_film) {
		changed |= _film->update(now);
		if (_film->hasEnded())
			filmOver(now);
	}
	// The toolbar's animations and its slide (WP-159).
	if (_toolbar.built) {
		changed |= _toolbar.van->update(now);
		changed |= _toolbar.snackBox->update(now);
		for (int32 key = _toolbar.snackBox->takeFiredKey(); key >= 0; key = _toolbar.snackBox->takeFiredKey()) {
			// 0x4428E0: label 231, the box at rest, and both digits shown
			// with the pictures they last held. With the stop (0x4428E8).
			_toolbar.snackBox->playLabel(231, true);
			if (_toolbar.digitsSet) {
				_toolbar.tens.shown = _toolbar.units.shown = true;
				_toolbar.digitsShown = true;
			}
			debugC(2, kDebugScript, "room %s: the snack box's key %d: label 231, the count %s", _name.c_str(), key,
			       _toolbar.digitsSet ? "shown again" : "has no digits");
			changed = true;
		}
		if (_toolbar.sliding && _toolbar.nextAt == 0)
			_toolbar.nextAt = now + _toolbar.interval;
		while (_toolbar.sliding && now >= _toolbar.nextAt) {
			_toolbar.nextAt += _toolbar.interval;
			slideTick();
			changed = true;
		}
	}
	Audio::Mixer *mixer = g_system->getMixer();
	for (Avatar *ap : allAvatars()) {
		Avatar &a = *ap;
		if (!a.talking)
			continue;
		// The lips every tick: silently, each tick at its own time; playing,
		// at the voice's own place (0x41C460).
		if (_silent) {
			while (a.ticks * a.tick < a.lengthMs && a.startedAt + a.ticks * a.tick <= now) {
				tickMouth(a, a.ticks * a.tick);
				changed = true;
			}
			if (now - a.startedAt >= a.lengthMs)
				lineEnded(a, now);
		} else if (!mixer->isSoundHandleActive(a.voice)) {
			lineEnded(a, now);
			changed = true;
		} else if (now >= a.startedAt + a.ticks * a.tick) {
			tickMouth(a, mixer->getSoundElapsedTime(a.voice));
			changed = true;
		}
	}
	if (_sequence.isRunning()) {
		const uint before = _sequence.getStep();
		_sequence.run(*this, now);
		changed |= _sequence.getStep() != before;
	}
	// Op 9 (WP-160): the application changes scene once the player's steps
	// have run as far as they go, whatever state the room is in.
	if (_opScene >= 0 && _mode != kModeLeave) {
		_mode = kModeLeave;
		_leaveScene = _opScene;
		_opScene = -1;
		debugC(1, kDebugScript, "room %s: op 9: the room leaves for scene %d", _name.c_str(), _leaveScene);
		changed = true;
	}
	// The sequence state's end (0x43F060) sets the state it holds: the
	// normal state, or for an exit's the leave state (WP-158).
	if (_mode == kModeSequence && !isBusy()) {
		if (_exitSequence) {
			_mode = kModeLeave;
			_leaveScene = _exitScene;
			debugC(1, kDebugScript, "room %s: the exit's sequence ended; the room leaves for scene %d", _name.c_str(), _leaveScene);
		} else {
			enterNormal(now);
		}
	}
	// The wrong item's line, once no one talks (+0x1F0, WP-159).
	if (_mode == kModeInvalidWait && !anyTalking()) {
		const Common::String said = sayWrongLine(now);
		debugC(1, kDebugScript, "room %s: the talking ended: %s", _name.c_str(), said.c_str());
		enterNormal(now);
		changed = true;
	}
	// The main menu's sound, then the leave state for scene 8 (0x435140).
	if (_mode == kModeSound && now >= _soundUntil) {
		_mode = kModeLeave;
		_leaveScene = kSceneMainMenu;
		debugC(1, kDebugScript, "room %s: the main menu's sound ended; the room leaves for scene %d", _name.c_str(), _leaveScene);
		changed = true;
	}
	// The idle timer, while the normal state holds (0x42FF30).
	if (_mode == kModeNormal && _idleRunning && now >= _idleAt) {
		idleTick(now);
		changed = true;
	}
	if (changed)
		buildRegions();
	return changed;
}

void MmfwRoom::close() {
	if (_closed || _room < 0)
		return;
	_closed = true;
	// 0x436D60: the mark for the room's scene, 1 (0x430F30).
	if (_scene >= 0 && _scene < (int)MmfwGameState::kMarks)
		_state.marks[_scene] = 1;
	for (Avatar *a : allAvatars()) {
		g_system->getMixer()->stopHandle(a->voice);
		a->player->stopSounds();
	}
	g_system->getMixer()->stopHandle(_effect);
	if (_toolbar.built) {
		_toolbar.van->stopSounds();
		_toolbar.snackBox->stopSounds();
	}
	for (const Placed &p : _animations)
		p.player->stopSounds();
	for (const Placed &p : _clickables)
		p.player->stopSounds();
	if (_fullScreenPlayer)
		_fullScreenPlayer->stopSounds();
	if (_film)
		_film->stopSounds();
	debugC(1, kDebugScript, "room %s closed: scene %d's mark set", _name.c_str(), _scene);
}

Common::Array<MmfwRoom::SaidLine> MmfwRoom::takeSaidLines() {
	Common::Array<SaidLine> out;
	out.swap(_said);
	return out;
}

bool MmfwRoom::spritesBounds(const MmfwAnimPlayer &player, const Common::Point &origin, Common::Rect &out) const {
	bool any = false;
	for (uint s = 0; s < player.getSpriteCount(); s++) {
		const MmfwAnimPlayer::Sprite &sp = player.getSprite(s);
		if (!sp.visible || !sp.surface)
			continue;
		const Common::Rect r(origin.x + sp.at.x, origin.y + sp.at.y, origin.x + sp.at.x + sp.surface->w, origin.y + sp.at.y + sp.surface->h);
		if (any)
			out.extend(r);
		else
			out = r;
		any = true;
	}
	return any;
}

void MmfwRoom::buildRegions() {
	_regions.clear();
	// The still pictures and animations (tags 10, 11) that show (WP-158).
	for (uint k = 0; k < _stills.size(); k++) {
		const Still &s = _stills[k];
		if (!s.shown || !s.surface)
			continue;
		Region r;
		r.kind = Region::kPicture;
		r.index = k;
		r.layer = s.layer;
		r.cursor = s.cursor;
		r.rect = Common::Rect(s.at.x, s.at.y, s.at.x + s.surface->w, s.at.y + s.surface->h);
		_regions.push_back(r);
	}
	for (uint k = 0; k < _animations.size(); k++) {
		if (!_animations[k].shown)
			continue;
		Region r;
		r.kind = Region::kAnimation;
		r.index = k;
		r.cursor = _animations[k].cursor;
		if (spritesBounds(*_animations[k].player, Common::Point(0, 0), r.rect)) {
			r.layer = _animations[k].player->getSprite(0).layer;
			_regions.push_back(r);
		}
	}
	for (uint k = 0; k < _avatars.size(); k++) {
		Region r;
		r.kind = Region::kAvatar;
		r.index = k;
		r.layer = _avatars[k]->layer;
		r.cursor = kBackgroundCursor;
		if (spritesBounds(*_avatars[k]->player, _avatars[k]->origin, r.rect))
			_regions.push_back(r);
	}
	for (uint k = 0; k < _clickables.size(); k++) {
		Region r;
		r.kind = Region::kClickable;
		r.index = k;
		r.layer = 0;
		r.cursor = kBackgroundCursor;
		if (spritesBounds(*_clickables[k].player, Common::Point(0, 0), r.rect)) {
			r.layer = _clickables[k].player->getSprite(0).layer;
			_regions.push_back(r);
		}
	}
	for (uint k = 0; k < _exits.size(); k++) {
		Region r;
		r.kind = Region::kExit;
		r.index = k;
		r.layer = _exits[k].layer;
		r.cursor = _exits[k].cursor;
		r.rect = _exits[k].rect;
		if (!r.rect.isEmpty())
			_regions.push_back(r);
	}
	// The toolbar's buttons (WP-159), over the room, within its viewport.
	static const int32 kIds[] = { kIdScrappy, kIdMysteryMachine, kIdSnackBox, kIdSlot0, kIdSlot0 + 1, kIdSlot0 + 2, kIdSlot0 + 3, kIdMainMenu,
	                              kIdSuspects, kIdDiary };
	for (int32 id : kIds) {
		Region r;
		r.kind = Region::kToolbar;
		r.index = id;
		r.layer = 0x8000 + (id >= kIdSlot0 && id < kIdSlot0 + 4 ? 301 : 201);
		r.cursor = kButtonCursor;
		if (toolbarBounds(id, r.rect))
			_regions.push_back(r);
	}
	// Topmost first. On one layer the game asks the sprite made last first
	// (0x4103E0, WP-172). The exits are made before the rest, in the order of
	// their records, so they come last, the last record first: the Pyramid
	// Interior's exits to 15 and 18 share a strip, which is 18's.
	Common::sort(_regions.begin(), _regions.end(), [](const Region &a, const Region &b) {
		if (a.layer != b.layer)
			return a.layer > b.layer;
		const bool exitA = a.kind == Region::kExit, exitB = b.kind == Region::kExit;
		return exitA != exitB ? exitB : exitA && a.index > b.index;
	});
}

int MmfwRoom::hitTest(const Common::Point &p) const {
	// Only regions are asked: every sprite the room draws while it takes
	// clicks has a region (0x406440 puts one into each animation's
	// sprites) or never hits, so none blocks one under it (WP-165). The
	// film player has none, but the room takes no clicks while it plays.
	if (isHidden())
		return -1;
	for (uint k = 0; k < _regions.size(); k++) {
		if (_regions[k].rect.contains(p) && regionHit(_regions[k], p))
			return (int)k;
	}
	return -1;
}

namespace {

/** Whether @p p hits @p surface, drawn at @p at: the game's test, mmfwPixelHits() */
bool hitsAt(const Graphics::ManagedSurface &surface, bool blend, const Common::Point &at, const Common::Point &p) {
	return mmfwPixelHits(surface, blend, p.x - at.x, p.y - at.y);
}

} // End of anonymous namespace

bool MmfwRoom::spriteHit(const MmfwAnimPlayer &player, const Common::Point &origin, const Common::Point &p) const {
	for (uint s = 0; s < player.getSpriteCount(); s++) {
		const MmfwAnimPlayer::Sprite &sp = player.getSprite(s);
		if (sp.visible && sp.surface && hitsAt(*sp.surface, sp.blend, origin + sp.at, p))
			return true;
	}
	return false;
}

bool MmfwRoom::regionHit(const Region &r, const Common::Point &p) const {
	// A click lands on the pixels of a shown sprite that the game's test
	// takes (mmfwPixelHits(), 0x425040), not its box's empty corners
	// (WP-158: else a gang member's box hides the clickables before it); an
	// exit is its rectangle (Inferred).
	switch (r.kind) {
	case Region::kAvatar:
		return spriteHit(*_avatars[r.index]->player, _avatars[r.index]->origin, p);
	case Region::kClickable:
		return spriteHit(*_clickables[r.index].player, Common::Point(0, 0), p);
	case Region::kAnimation:
		return spriteHit(*_animations[r.index].player, Common::Point(0, 0), p);
	case Region::kPicture:
		return hitsAt(*_stills[r.index].surface, _stills[r.index].blend, _stills[r.index].at, p);
	case Region::kToolbar:
		return toolbarHit(r.index, p);
	default:
		return true;
	}
}

bool MmfwRoom::findPoint(uint index, Common::Point &p) const {
	if (index >= _regions.size())
		return false;
	const Common::Rect &r = _regions[index].rect;
	for (int y = r.top + r.height() / 2; y < r.bottom; y++) {
		for (int x = r.left + r.width() / 2; x < r.right; x++) {
			if (hitTest(Common::Point(x, y)) == (int)index) {
				p = Common::Point(x, y);
				return true;
			}
		}
	}
	// Then the whole of it (WP-158), for a region another covers there.
	for (int y = r.top; y < r.bottom; y++) {
		for (int x = r.left; x < r.right; x++) {
			if (hitTest(Common::Point(x, y)) == (int)index) {
				p = Common::Point(x, y);
				return true;
			}
		}
	}
	return false;
}

Common::String MmfwRoom::describeUnquiet() const {
	Common::String out;
	const auto add = [&out](const Common::String &s) { out += (out.empty() ? "" : ", ") + s; };
	if (_mode == kModeSequence)
		add("a sequence");
	if (_mode == kModeInvalidWait)
		add("a wrong item's line waiting");
	if (_mode == kModeSound)
		add("the main menu's sound");
	if (_film)
		add("a film");
	if (_fullScreen)
		add("a full-screen animation");
	if (_toolbar.scrappy && _toolbar.scrappy->talking)
		add(_toolbar.scrappy->name + " talking");
	for (const Common::SharedPtr<Avatar> &a : _avatars) {
		if (a->talking)
			add(a->name + " talking");
		else if (isBusy(*a))
			add(Common::String::format("%s at label %d, busy", a->name.c_str(), a->player->getLabel()));
	}
	for (const Placed &c : _clickables) {
		if (!c.player->isHeld())
			add(Common::String::format("%s at label %d, not held", c.name.c_str(), c.player->getLabel()));
	}
	return out.empty() ? "nothing" : out;
}

uint32 MmfwRoom::getCursorAt(const Common::Point &p) const {
	// The stage's cursor mode (0x434370, WP-159): an item's or a snack's
	// everywhere; help's over what has a hint (Inferred: the region's +0x18),
	// else its other; the region's own otherwise.
	if (_mode == kModeInventory)
		return kItemCursorBase + (uint32)_held;
	if (_mode == kModeSnack)
		return kSnackCursor;
	const int k = hitTest(p);
	if (_mode == kModeHelp)
		return k >= 0 && getRegionHint(_regions[k]) != -1 ? kHelpCursor : kHelpCursorNone;
	return k >= 0 ? _regions[k].cursor : kBackgroundCursor;
}

Common::String MmfwRoom::describeClick(const Common::Point &p) const {
	const int k = hitTest(p);
	if (k < 0)
		return isBusy() ? "nothing, a sequence is playing" : "nothing, the background";
	const Region &r = _regions[k];
	switch (r.kind) {
	case Region::kAvatar:
		return Common::String::format("avatar %d %s", _avatars[r.index]->id, _avatars[r.index]->name.c_str());
	case Region::kClickable:
		return Common::String::format("clickable %d %s", _clickables[r.index].id, _clickables[r.index].name.c_str());
	case Region::kPicture:
		return Common::String::format("picture %d", _stills[r.index].id);
	case Region::kAnimation:
		return Common::String::format("animation %d %s", _animations[r.index].id, _animations[r.index].name.c_str());
	case Region::kToolbar: {
		static const char *const kButtons[] = { "the main menu", "Scrappy", "the snack box", "Suspects and Clues", "slot 0", "slot 1", "slot 2",
		                                        "slot 3", "the Diary", "the Mystery Machine" };
		return Common::String::format("the toolbar's %s (ID %d)", r.index >= 0 && r.index < (int)ARRAYSIZE(kButtons) ? kButtons[r.index] : "button", r.index);
	}
	default:
		return Common::String::format("the exit to scene %d", _exits[r.index].scene);
	}
}

void MmfwRoom::compose(Graphics::ManagedSurface &frame) const {
	struct Item {
		int layer;
		uint order;
		Common::Point at;
		const Graphics::ManagedSurface *surface;
		bool blend;
		Common::Rect clip;
	};
	frame.create(640, 480, Graphics::PixelFormat::createFormatRGBA32());
	frame.clear(frame.format.RGBToColor(0, 0, 0));
	// The film, or the animation, in place of the room and the toolbar, over
	// black (Inferred: what Jinx has behind a see-through pixel).
	if (_film) {
		drawLayer(frame, _film->getReader().getScreen(), Common::Point(0, 0), _film->getReader().isSeeThrough());
		return;
	}
	Common::Array<Item> items;
	uint order = 0;
	const Common::Rect all(0x7FFF, 0x7FFF);
	const auto add = [&](int layer, const Common::Point &at, const Graphics::ManagedSurface *s, bool blend) {
		if (s)
			items.push_back(Item{ layer, order++, at, s, blend, all });
	};
	const auto addPlayer = [&](const MmfwAnimPlayer &p, const Common::Point &origin, int base, const Avatar *a) {
		for (uint k = 0; k < p.getSpriteCount(); k++) {
			const MmfwAnimPlayer::Sprite &sp = p.getSprite(k);
			if (!sp.visible)
				continue;
			const Graphics::ManagedSurface *s = sp.surface.get();
			bool blend = sp.blend;
			// The talking avatar's mouth sprite shows its mouth (0x425000).
			if (a && a->talking && (int)k == a->mouthSprite && a->mouth >= 0 && (uint)a->mouth < a->mouths.size()) {
				s = a->mouths[a->mouth].get();
				blend = a->mouthBlend[a->mouth];
			}
			add(base + sp.layer, Common::Point(origin.x + sp.at.x, origin.y + sp.at.y), s, blend);
		}
	};
	const auto draw = [&]() {
		Common::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
			return a.layer != b.layer ? a.layer < b.layer : a.order < b.order;
		});
		for (const Item &i : items)
			drawLayer(frame, *i.surface, i.at, i.blend, i.clip);
	};
	if (_fullScreen) {
		addPlayer(*_fullScreenPlayer, Common::Point(0, 0), 0, nullptr);
		draw();
		return;
	}
	// The background at layer 0 (0x435650, 0x431890); its 100 is the cursor's
	// (WP-172). A still picture can sit between it and the rest: the Pyramid
	// Interior's lit hall, at layer 1.
	add(0, Common::Point(0, 0), _background.get(), _backgroundBlend);
	for (const Still &s : _stills) {
		if (s.shown)
			add(s.layer, s.at, s.surface.get(), s.blend);
	}
	for (const Placed &p : _animations) {
		if (p.shown)
			addPlayer(*p.player, Common::Point(0, 0), 0, nullptr);
	}
	for (const Placed &p : _clickables)
		addPlayer(*p.player, Common::Point(0, 0), 0, nullptr);
	for (const Common::SharedPtr<Avatar> &a : _avatars)
		addPlayer(*a->player, a->origin, 0, a.get());
	// The toolbar (WP-159): its viewport over the room (Inferred: its layer,
	// 0x4B2, above the room's), each piece by its own layer, clipped there.
	if (_toolbar.built) {
		const uint first = items.size();
		const Common::Point o = barOrigin();
		const auto addBar = [&](const BarPicture &b) {
			if (b.shown && b.surface)
				add(0x8000 + b.layer, o + b.at, b.surface.get(), b.blend);
		};
		addBar(_toolbar.mainMenu);
		addBar(_toolbar.suspects);
		addBar(_toolbar.diary);
		for (const Slot &s : _toolbar.slots) {
			addBar(s.print);
			addBar(s.picture);
		}
		addPlayer(*_toolbar.van, o + _toolbar.vanAt, 0x8000, nullptr);
		addPlayer(*_toolbar.snackBox, o + _toolbar.snackAt, 0x8000, nullptr);
		addBar(_toolbar.tens);
		addBar(_toolbar.units);
		if (_toolbar.scrappy)
			addPlayer(*_toolbar.scrappy->player, o + _toolbar.scrappy->origin, 0x8000, _toolbar.scrappy.get());
		for (uint k = first; k < items.size(); k++)
			items[k].clip = barClip();
	}
	draw();
}

// WP-158: the states, the clicks and the idle timer.

bool MmfwRoom::hasTag(uint16 tag) const {
	for (const MmfwTagged &t : _records) {
		if (t.tag == tag)
			return true;
	}
	return false;
}

void MmfwRoom::seedRandom(int32 seed) {
	_random.reset(new MmfwGenerator(seed));
}

int32 MmfwRoom::draw(int32 lo, int32 hi) {
	// The room's generator (+0x140), seeded by seedRandom(); 1 if it wasn't.
	if (_forcedDraw >= 0) {
		const int32 v = _forcedDraw;
		_forcedDraw = -1;
		return v;
	}
	if (!_random)
		_random.reset(new MmfwGenerator(1));
	return _random->draw(lo, hi);
}

Common::String MmfwRoom::describeSound(int32 value) const {
	MmfwScripts::Resource r;
	r.value = (uint32)value;
	const MmfwArchive *a = MmfwScripts::findResource(_engine.getResourceArchives(), r, false);
	if (!a)
		return Common::String::format("0x%08x", r.value);
	return Common::String::format("%s %u", a->getFileName().c_str(), r.getMember());
}

int32 MmfwRoom::queryPool(const int32 context[6], Common::String &statement) const {
	// 0x437510: the logic pool's (tag 19) first statement that holds.
	const byte mark = _scene >= 0 && _scene < (int)MmfwGameState::kMarks ? _state.marks[_scene] : 1;
	for (const MmfwTagged &t : _records) {
		const int pool = t.tag == 19 ? _scripts->resolveObject(t.value) : -1;
		for (uint k = 0; pool >= 0 && k < _scripts->getObject(pool).records; k++) {
			const int st = _scripts->resolveObject(s32At(_scripts->getRecord(pool, k), 0));
			Common::Array<MmfwTagged> conditions;
			if (st < 0 || !readTagged(*_scripts, st, conditions))
				continue;
			const int32 id = evaluateStatement(conditions, context, _state, mark);
			if (id >= 0) {
				statement = _scripts->getObject(st).name;
				return id;
			}
		}
	}
	return -1;
}

bool MmfwRoom::startSequence(int32 id, uint32 now, bool exit, int scene) {
	const int object = findSequence(id);
	if (object < 0 || !_sequence.start(*_scripts, object, false)) {
		warning("MMFW: %s's sequence sets have no sequence %d; it isn't played", _name.c_str(), id);
		if (exit) {
			leaveNormal();
			_mode = kModeLeave;
			_leaveScene = scene;
		}
		return false;
	}
	leaveNormal();
	_mode = kModeSequence;
	_exitSequence = exit;
	_exitScene = scene;
	_started.push_back(Common::String::format("%d %s", id, _scripts->getObject(object).name.c_str()));
	_sequence.run(*this, now);
	return true;
}

void MmfwRoom::enterNormal(uint32 now) {
	// The normal state's slot 1 (0x43E370): the idle timer starts (0x42FE50).
	_mode = kModeNormal;
	_idleRunning = true;
	_fidgetCount = 0;
	_idleAt = now + kIdleInterval;
}

void MmfwRoom::leaveNormal() {
	// Its slot 2 (0x43E3C0): the idle timer stops (0x42FEA0).
	_idleRunning = false;
}

void MmfwRoom::resetIdle(uint32 now) {
	// 0x42FEC0, only while the timer runs.
	if (!_idleRunning)
		return;
	_fidgetCount = 0;
	_idleAt = now + kIdleInterval;
}

bool MmfwRoom::isBusy(const Avatar &a) const {
	// The avatar's vtable +0xC (0x42EF60): its animation isn't held (0x406550:
	// its rest label's hold frame, or key 2's hold). Scooby's class tests its
	// busy byte instead (0x42FB30, +0x50), cleared by its rest label's key 1.
	if (a.talking)
		return true;
	if (a.keyedClass)
		return a.keyedBusy; // 0x42FB30
	return !a.player->isHeld() && !a.keyHeld;
}

void MmfwRoom::goLabel(Avatar &a, int16 label, bool stop) {
	a.keyHeld = false;
	// Scooby's class sets its busy byte as it plays a label (Inferred: it is
	// cleared only by its rest label's key 1, 0x42F810).
	if (label != a.restLabel)
		a.keyedBusy = true;
	if (stop)
		a.player->playLabel(label, true);
	else
		a.player->gotoLabel(label);
}

bool MmfwRoom::isQuiet() const {
	if (_mode == kModeSequence || _mode == kModeInvalidWait || _mode == kModeSound || isHidden() || anyTalking())
		return false;
	for (const Common::SharedPtr<Avatar> &a : _avatars) {
		if (isBusy(*a))
			return false;
	}
	for (const Placed &c : _clickables) {
		if (!c.player->isHeld())
			return false;
	}
	return true;
}

bool MmfwRoom::anyTalking() const {
	// The room's talk count (+0x138), Scrappy's lines too (0x43FFA0).
	for (const Avatar *a : allAvatars()) {
		if (a->talking)
			return true;
	}
	return false;
}

Common::String MmfwRoom::fidget(Avatar &a, uint32 now) {
	// 0x42F190: the label it holds, after the rest label (the vtable's +8);
	// then the next, if it is under 6 and the animation has it, else 3.
	const int16 label = a.fidget;
	playFromRest(a, label, now);
	const Common::Array<int16> &labels = a.player->getAnimation().getLabels();
	const int16 next = label + 1;
	a.fidget = next < 6 && Common::find(labels.begin(), labels.end(), next) != labels.end() ? next : 3;
	return Common::String::format("%s fidgets, label %d", a.name.c_str(), label);
}

Common::String MmfwRoom::sayLine(Avatar &a, int32 sound, uint32 now) {
	MmfwScripts::Resource r;
	r.value = (uint32)sound;
	if (!say(a.id, r, now))
		return Common::String::format("%s can't say %s", a.name.c_str(), describeSound(sound).c_str());
	return Common::String::format("%s says %s", a.name.c_str(), describeSound(sound).c_str());
}

Common::String MmfwRoom::click(const Common::Point &p, uint32 now) {
	Common::String did;
	if (_mode == kModeSequence) {
		// The sequence state's click slots are RET 4 (0x4043F0).
		did = "nothing, a sequence is playing";
	} else if (_mode == kModeLeave) {
		did = Common::String::format("nothing, the room is leaving for scene %d", _leaveScene);
	} else if (_mode == kModeSound) {
		did = "nothing, the main menu's sound is playing";
	} else if (_mode == kModeInvalidWait) {
		did = "nothing, a wrong item's line is waiting";
	} else if (_mode == kModeInventory) {
		did = useItem(hitTest(p), now);
	} else if (_mode == kModeSnack) {
		did = clickSnack(hitTest(p), now);
	} else if (_mode == kModeHelp) {
		did = clickHelp(hitTest(p), now);
	} else {
		const int k = hitTest(p);
		if (k < 0) {
			did = "the background: nothing";
		} else {
			const Region r = _regions[k];
			switch (r.kind) {
			case Region::kToolbar:
				did = clickToolbar(r.index, now);
				break;
			case Region::kExit:
				did = clickExit(_exits[r.index], now);
				break;
			case Region::kAvatar:
				did = clickAvatar(*_avatars[r.index], now);
				break;
			case Region::kClickable:
				did = clickClickable(r.index, now);
				break;
			case Region::kPicture:
				did = Common::String::format("picture %d: ", _stills[r.index].id) + clickObject(_stills[r.index].id, now);
				break;
			case Region::kAnimation:
				did = Common::String::format("animation %d %s: ", _animations[r.index].id, _animations[r.index].name.c_str()) +
				      clickObject(_animations[r.index].id, now);
				break;
			}
		}
	}
	debugC(1, kDebugScript, "room %s: a click at (%d, %d): %s", _name.c_str(), p.x, p.y, did.c_str());
	return did;
}

int32 MmfwRoom::chooseExit(int scene, Common::String &chose) {
	// 0x437AC0: the exit set (tag 5) by the scene, chosen as the entrances
	// are: the first-time exit set (tag 22, 0x437AF0), then 0x437BB0, its
	// draws from the room's generator.
	Common::Array<int32> ids;
	for (const MmfwTagged &t : _records) {
		const int set = t.tag == 5 ? _scripts->resolveObject(t.value) : -1;
		if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8)
			continue;
		for (uint r = 0; r < _scripts->getObject(set).records; r++) {
			const byte *p = _scripts->getRecord(set, r);
			if (s32At(p, 0) == scene)
				ids.push_back(s32At(p, 4));
		}
	}
	if (ids.empty()) {
		chose = Common::String::format("no exit sequence to scene %d", scene);
		return -1;
	}
	int mode = 2;
	int32 flag = -1;
	for (const MmfwTagged &t : _records) {
		const int set = t.tag == 22 ? _scripts->resolveObject(t.value) : -1;
		if (set < 0 || _scripts->getTypeSize(_scripts->getObject(set).type) != 8 || flag >= 0)
			continue;
		for (uint r = 0; r < _scripts->getObject(set).records && flag < 0; r++) {
			const byte *p = _scripts->getRecord(set, r);
			if (s32At(p, 0) == scene && s32At(p, 4) >= 0 && s32At(p, 4) < (int32)MmfwGameState::kFlags)
				flag = s32At(p, 4);
		}
	}
	if (flag >= 0) {
		mode = _state.flags[flag] ? 1 : 0;
		_state.flags[flag] = 1;
	}
	int32 pick;
	if (mode == 0) {
		pick = 0;
	} else if (mode == 1) {
		if (ids.size() < 2) {
			chose = Common::String::format("to scene %d, flag %d set, and its one exit sequence is the first time's: none", scene, flag);
			return -1;
		}
		pick = draw(1, (int32)ids.size() - 1);
	} else {
		pick = draw(0, (int32)ids.size() - 1);
	}
	chose = Common::String::format("exit to scene %d, %s, %d of %u: sequence %d", scene,
	                               mode == 0 ? Common::String::format("the first time (flag %d)", flag).c_str() :
	                               mode == 1 ? Common::String::format("again (flag %d set), one at random after the first", flag).c_str() :
	                                           "not in the first-time set, any at random",
	                               pick, ids.size(), ids[pick]);
	return ids[pick];
}

Common::String MmfwRoom::clickExit(const Exit &x, uint32 now) {
	// The Game Center's (0x44DCB0): to any scene but 21 while flag 5 is 0, a
	// Scooby Snack line by slot 25 (0x43E280), and the room stays.
	if (_scene == kGameCenterScene && x.scene != 21 && _state.flags[5] == 0) {
		const uint32 slot = _state.slots[25];
		const int32 id = slot == 0 ? 75 : slot == 1 ? 76 : 77;
		startSequence(id, now, false, -1);
		return Common::String::format("the exit to scene %d (0x44DCB0): flag 5 is 0, so a Scooby Snack line, slot 25 is %u: sequence %d; the room stays", x.scene, slot, id);
	}
	// 0x43E3F0: the timer reset, then the pool, its context (0, 0, -, -, -,
	// the scene); a statement that holds plays and the room stays.
	resetIdle(now);
	const int32 context[6] = { 0, 0, 0, 0, 0, x.scene };
	Common::String statement;
	const int32 id = queryPool(context, statement);
	if (id >= 0) {
		startSequence(id, now, false, -1);
		return Common::String::format("the exit to scene %d (0x43E3F0): pool (0, 0, -, -, -, %d): logic statement %s: sequence %d; the room stays", x.scene, x.scene, statement.c_str(), id);
	}
	Common::String chose;
	const int32 seq = chooseExit(x.scene, chose);
	if (seq < 0) {
		// No sequence: the leave state at once.
		leaveNormal();
		_mode = kModeLeave;
		_leaveScene = x.scene;
		return Common::String::format("the exit to scene %d (0x43E3F0): pool (0, 0, -, -, -, %d): none; %s; the room leaves at once", x.scene, x.scene, chose.c_str());
	}
	startSequence(seq, now, true, x.scene);
	return Common::String::format("the exit to scene %d (0x43E3F0): pool (0, 0, -, -, -, %d): none; %s, then the room leaves", x.scene, x.scene, chose.c_str());
}

Common::String MmfwRoom::clickAvatar(Avatar &a, uint32 now) {
	// 0x43E5B0: the timer reset, then the pool, its context (0, 2, -, the
	// avatar's ID, -, -).
	resetIdle(now);
	const int32 context[6] = { 0, 2, 0, a.id, 0, 0 };
	Common::String statement;
	const int32 id = queryPool(context, statement);
	if (id >= 0) {
		startSequence(id, now, false, -1);
		return Common::String::format("avatar %d %s (0x43E5B0): pool (0, 2, -, %d, -, -): logic statement %s: sequence %d", a.id, a.name.c_str(), a.id, statement.c_str(), id);
	}
	// Its answer (0x42FBF0).
	const Common::String who = Common::String::format("avatar %d %s (0x43E5B0): pool (0, 2, -, %d, -, -): none; 0x42FBF0: ", a.id, a.name.c_str(), a.id);
	if (isBusy(a))
		return who + "busy, nothing";
	const bool lines = !a.dialog.empty();
	if (!a.fidgets && lines) {
		if (anyTalking())
			return who + "someone is talking, nothing";
	} else if (a.fidgets && !lines) {
		return who + fidget(a, now);
	}
	if (!(!a.fidgets && lines)) {
		// Both, or neither: a fidget while someone talks; else a raw draw's
		// parity, even a line and odd a fidget (0x42B8D0).
		if (anyTalking())
			return who + "someone is talking; " + fidget(a, now);
		const int32 raw = draw(0, 0x7FFFFFFF);
		if (raw % 2 != 0)
			return who + Common::String::format("draw %d, odd; ", raw) + fidget(a, now);
		if (!lines)
			return who + Common::String::format("draw %d, even; no lines, nothing", raw);
		const uint line = a.nextLine;
		const int32 sound = a.dialog[line];
		a.nextLine = (a.nextLine + 1) % a.dialog.size();
		return who + Common::String::format("draw %d, even; line %u: ", raw, line) + sayLine(a, sound, now);
	}
	const uint line = a.nextLine;
	const int32 sound = a.dialog[line];
	a.nextLine = (a.nextLine + 1) % a.dialog.size();
	return who + Common::String::format("line %u: ", line) + sayLine(a, sound, now);
}

Common::String MmfwRoom::clickClickable(uint index, uint32 now) {
	// 0x43E6B0: a draw of 0 to 100, always; tag 7's sequence by the stage's
	// chance (0x43CFE0), else the clickable's next click label (0x431CF0).
	Placed &c = _clickables[index];
	const Common::String who = Common::String::format("clickable %d %s (0x43E6B0): ", c.id, c.name.c_str());
	const int32 r = draw(0, 100);
	// The room's +0xC8, tag 7, is -1 when it has none. Under the chance its
	// sequence plays through the sequence state (0x43E180), the clickable at
	// rest or not (WP-168).
	if (hasTag(7) && findTagged(7) != -1) {
		const int32 chance = getChance();
		if (r < chance) {
			const int32 seq = findTagged(7);
			if (startSequence(seq, now, false, -1))
				return who + Common::String::format("draw %d, under the chance %d for level %u; tag 7: sequence %d", r, chance, _state.slots[3], seq);
			// The game would play nothing it could find; here the click
			// goes on as if the draw were above the chance.
		}
		if (chance < 0)
			warning("MMFW: %s has tag 7, sequence %d, but theCommonApplicationData's chances weren't read; the clickable plays", _name.c_str(),
			        findTagged(7));
	}
	resetIdle(now);
	if (!c.player->isHeld())
		return who + Common::String::format("draw %d; not at rest, nothing", r);
	if (c.clicks == 0)
		return who + Common::String::format("draw %d; no click labels, nothing", r);
	const int16 label = (int16)(c.nextClick + 2);
	c.player->gotoLabel(label);
	c.nextClick = (c.nextClick + 1) % c.clicks;
	return who + Common::String::format("draw %d; label %d", r, label);
}

Common::String MmfwRoom::clickObject(int32 id, uint32 now) {
	// 0x43ECB0: the pool, its context (0, 1, -, -, the ID, -); else one of
	// tag 18's sequences for the ID (0x437C40). The timer isn't reset.
	const int32 context[6] = { 0, 1, 0, 0, id, 0 };
	Common::String statement;
	const int32 seq = queryPool(context, statement);
	if (seq >= 0) {
		startSequence(seq, now, false, -1);
		return Common::String::format("(0x43ECB0) pool (0, 1, -, -, %d, -): logic statement %s: sequence %d", id, statement.c_str(), seq);
	}
	if (hasTag(18)) {
		warning("MMFW: %s has tag 18, which no room on hand has; it isn't read", _name.c_str());
		return Common::String::format("(0x43ECB0) pool (0, 1, -, -, %d, -): none; tag 18 isn't read, nothing", id);
	}
	return Common::String::format("(0x43ECB0) pool (0, 1, -, -, %d, -): none; no tag 18, nothing", id);
}

Common::String MmfwRoom::giveItem(int32 item) {
	// 0x401EC0: nothing if it is held (0x430EF0).
	Common::Array<uint32> &items = _state.set;
	if (isHeld(item))
		return "held already, nothing";
	// Items 1, 2 and 5 join 0, 5 and 2 when those are held: the other is
	// taken (vtable +0x3C), and 2 or 5 becomes 6 (WP-159).
	Common::String joined;
	const int32 partner = item == 1 ? 0 : item == 2 ? 5 : item == 5 ? 2 : -1;
	if (partner >= 0 && isHeld(partner)) {
		takeItem(partner);
		const int32 was = item;
		if (item != 1)
			item = 6;
		joined = Common::String::format("item %d joins item %d, which is taken%s; ", was, partner,
		                                item != was ? Common::String::format(", and becomes item %d", item).c_str() : "");
	}
	if (items.size() >= MmfwGameState::kMaxSet) {
		warning("MMFW: %s: op 7's item %d doesn't fit; the items are full (%u)", _name.c_str(), item, MmfwGameState::kMaxSet);
		return joined + "the items are full, nothing";
	}
	items.push_back((uint32)item);
	Common::String now;
	for (uint32 i : items)
		now += Common::String::format("%s%u", now.empty() ? "" : ", ", i);
	// Then the toolbar: open, the refresh at the end; or the refresh.
	Common::String bar = "; no toolbar";
	if (_toolbar.built) {
		if (!isToolbarOpen())
			bar = openToolbar(1) ? "; the toolbar opens, the refresh at its end" : "; the toolbar is moving, so nothing";
		else {
			refreshToolbar();
			bar = "; the refresh";
		}
	}
	return joined + "into the items (" + now + ")" + bar;
}

Common::String MmfwRoom::giveSnacks(uint count) {
	// Not the game's: the Food Fight (0x44D450) and the Redemption Game
	// (0x457CC0) add to slot 0, up to 99, and neither is built.
	const uint32 kMost = 99;
	uint32 &snacks = _state.slots[0];
	snacks = MAX(snacks, MIN(kMost, snacks + MIN<uint32>(count, kMost)));
	Common::String bar = "no toolbar";
	if (_toolbar.built) {
		if (!isToolbarOpen())
			bar = openToolbar(1) ? "the toolbar opens, the refresh at its end" : "the toolbar is moving, so nothing";
		else {
			refreshToolbar();
			bar = "the refresh";
		}
	}
	return Common::String::format("slot 0 now %u; %s", snacks, bar.c_str());
}

bool MmfwRoom::hasItemData(int32 item) const {
	return !_toolbar.built || Common::find(_toolbar.numbers.begin(), _toolbar.numbers.end(), item) != _toolbar.numbers.end();
}

Common::String MmfwRoom::takeItem(int32 item) {
	// 0x4020C0: out of the items if held (0x430EC0), then the refresh.
	Common::Array<uint32> &items = _state.set;
	if (!isHeld(item))
		return "not held, nothing";
	items.remove_at(Common::find(items.begin(), items.end(), (uint32)item) - items.begin());
	refreshToolbar();
	return Common::String::format("out of the items (%u left); the refresh", items.size());
}

Common::String MmfwRoom::showSnackBox() {
	// 0x402270: open, its digits hidden (0x442910); shut, open with that at the end.
	if (!_toolbar.built)
		return "no toolbar, nothing";
	if (isToolbarOpen()) {
		hideDigits();
		return "open; the snack box's count hidden, label 232";
	}
	return openToolbar(2) ? "the toolbar opens, the snack box's count hidden at its end" : "the toolbar is moving, so nothing";
}

Common::String MmfwRoom::showDiary() {
	// 0x402140: only while flag 4 is 0: flag 4 set; open, the refresh; shut,
	// open with the refresh at the end.
	if (_state.flags[4] != 0)
		return "flag 4 is set already, nothing";
	_state.flags[4] = 1;
	if (!_toolbar.built)
		return "flag 4 set; no toolbar";
	if (isToolbarOpen()) {
		refreshToolbar();
		return "flag 4 set; open, the refresh";
	}
	return openToolbar(1) ? "flag 4 set; the toolbar opens, the refresh at its end" : "flag 4 set; the toolbar is moving, so nothing";
}

bool MmfwRoom::showObject(int32 id, bool show) {
	// 0x437F30: the still pictures (+0xE0), then the animations (+0xEC);
	// 0x4117D0 sets it if it differs.
	for (Still &s : _stills) {
		if (s.id == id) {
			s.shown = show;
			buildRegions();
			return true;
		}
	}
	for (Placed &p : _animations) {
		if (p.id == id) {
			// 0x406170 (WP-172): hidden, its runner and its sounds stop, and
			// update() leaves it; shown again, it starts at label 1.
			if (p.shown && !show)
				p.player->stopSounds();
			else if (!p.shown && show)
				p.player->gotoLabel(1);
			p.shown = show;
			buildRegions();
			return true;
		}
	}
	return false;
}

bool MmfwRoom::playObjectLabel(int32 id, int32 label) {
	// 0x437D20: the animations (+0xEC), pairs of ID and player; 0x4064C0 sends
	// the player to the label, as a clickable's click label (0x431CF0).
	for (Placed &p : _animations) {
		if (p.id == id) {
			p.player->gotoLabel((int16)label);
			return true;
		}
	}
	return false;
}

int16 MmfwRoom::getAnimationLabel(int32 id) const {
	for (const Placed &p : _animations) {
		if (p.id == id)
			return p.player->getLabel();
	}
	return -1;
}

int32 MmfwRoom::getChance() const {
	// 0x43CFE0: slot 3 (0x430E50), the level.
	const uint32 level = _state.slots[3];
	return _chances[level == 0 ? 0 : level == 1 ? 1 : 2];
}

bool MmfwRoom::isObjectShown(int32 id) const {
	for (const Still &s : _stills) {
		if (s.id == id)
			return s.shown;
	}
	for (const Placed &p : _animations) {
		if (p.id == id)
			return p.shown;
	}
	return false;
}

int16 MmfwRoom::getNextClickLabel(uint index) const {
	return index < _clickables.size() ? (int16)(_clickables[index].nextClick + 2) : -1;
}

void MmfwRoom::idleTick(uint32 now) {
	// 0x42FF30: with avatars placed, four fidgets, then a timeout.
	_idleTick++;
	Common::String what;
	Common::String busy;
	if (_avatars.empty()) {
		what = "no avatars";
	} else if (_fidgetCount < 4) {
		Avatar &a = *_avatars[draw(0, (int32)_avatars.size() - 1)];
		if (!a.fidgets) {
			what = a.name + " has no fidgets";
		} else {
			what = "fidget " + a.name;
			if (isBusy(a))
				busy = a.name + " is busy, nothing";
			else
				fidget(a, now);
		}
		_fidgetCount++;
	} else {
		// Tags 16 and 14's lines and 17 and 15's sequences, each in order.
		Common::Array<int32> lineAvatars, lineSounds, sequences;
		const auto addLines = [&](uint16 tag) {
			for (const MmfwTagged &t : _records) {
				const int s = t.tag == tag ? _scripts->resolveObject(t.value) : -1;
				if (s < 0 || _scripts->getTypeSize(_scripts->getObject(s).type) != 8)
					continue;
				for (uint r = 0; r < _scripts->getObject(s).records; r++) {
					lineAvatars.push_back(s32At(_scripts->getRecord(s, r), 0));
					lineSounds.push_back(s32At(_scripts->getRecord(s, r), 4));
				}
			}
		};
		const auto addSequences = [&](uint16 tag) {
			for (const MmfwTagged &t : _records) {
				const int s = t.tag == tag ? _scripts->resolveObject(t.value) : -1;
				if (s < 0 || _scripts->getTypeSize(_scripts->getObject(s).type) != 4)
					continue;
				for (uint r = 0; r < _scripts->getObject(s).records; r++)
					sequences.push_back(s32At(_scripts->getRecord(s, r), 0));
			}
		};
		addLines(16);
		const uint n16 = lineAvatars.size();
		addLines(14);
		// Tag 17's as ops 17 to 19 left them (+0x124, WP-167), then 15's.
		sequences = _idleList;
		addSequences(15);
		int line = -1;
		if (_timeouts == 0 && n16 > 0) {
			line = 0;
		} else if (draw(0, 1) == 0) {
			if (lineAvatars.empty())
				what = "no lines";
			else
				line = draw(0, (int32)lineAvatars.size() - 1);
		} else if (sequences.empty()) {
			what = "no sequences";
		} else {
			const int32 id = sequences[draw(0, (int32)sequences.size() - 1)];
			what = Common::String::format("sequence %d", id);
			startSequence(id, now, false, -1);
		}
		if (line >= 0) {
			const int k = findAvatar(lineAvatars[line]);
			what = Common::String::format("%s says %s", k >= 0 ? _avatars[k]->name.c_str() : Common::String::format("avatar %d", lineAvatars[line]).c_str(),
			                              describeSound(lineSounds[line]).c_str());
			if (k < 0)
				busy = "the avatar isn't placed, nothing";
			else if (isBusy(*_avatars[k]))
				busy = _avatars[k]->name + " is busy, nothing";
			else
				sayLine(*_avatars[k], lineSounds[line], now);
		}
		_fidgetCount = 0;
		_timeouts++;
	}
	_idleAt = now + kIdleInterval;
	const Common::String tick = Common::String::format("idle tick %u: %s", _idleTick, what.c_str());
	_idleTicks.push_back(tick);
	debugC(1, kDebugScript, "room %s: %s at %u ms%s%s", _name.c_str(), tick.c_str(), now, busy.empty() ? "" : "; ", busy.c_str());
}

bool MmfwRoom::removeIdleSequence(int32 id) {
	// 0x438420: the first equal one out, the rest moved down.
	for (uint k = 0; k < _idleList.size(); k++) {
		if (_idleList[k] == id) {
			_idleList.remove_at(k);
			return true;
		}
	}
	return false;
}

Common::Array<Common::String> MmfwRoom::takeIdleTicks() {
	Common::Array<Common::String> out;
	out.swap(_idleTicks);
	return out;
}

Common::Array<Common::String> MmfwRoom::takeStarted() {
	Common::Array<Common::String> out;
	out.swap(_started);
	return out;
}

// WP-159: the toolbar, its buttons, and the inventory, snack and help states.

Common::Array<MmfwRoom::Avatar *> MmfwRoom::allAvatars() const {
	Common::Array<Avatar *> out;
	for (const Common::SharedPtr<Avatar> &a : _avatars)
		out.push_back(a.get());
	if (_toolbar.scrappy)
		out.push_back(_toolbar.scrappy.get());
	return out;
}

Common::SharedPtr<MmfwRoom::Avatar> MmfwRoom::loadAvatar(const byte *p, Common::String &wrong) {
	const MmfwScripts &sc = *_scripts;
	const auto objectOfType = [&sc](int32 v, const char *type) {
		const int i = sc.resolveObject(v);
		return i >= 0 && sc.getTypeName(sc.getObject(i).type) == type ? i : -1;
	};
	Common::SharedPtr<Avatar> a(new Avatar());
	a->object = objectOfType(s32At(p, 0), "Avatar");
	a->origin = Common::Point(s16At(p, 4), s16At(p, 6));
	a->layer = (int16)u16At(p, 8);
	Common::Array<MmfwTagged> tags;
	if (a->object < 0 || !readTagged(sc, a->object, tags)) {
		wrong = "it isn't an Avatar";
		return Common::SharedPtr<Avatar>();
	}
	a->name = sc.getObject(a->object).name;
	int anim = -1;
	for (const MmfwTagged &at : tags) {
		switch (at.tag) {
		case 0: a->id = at.value; break;
		case 1: anim = objectOfType(at.value, "Animation"); break;
		case 2: a->restLabel = (int16)at.value; break;
		case 3: a->mouthSprite = at.value; break;
		case 4: a->tick = at.value > 0 ? (uint32)at.value : 80; break;
		case 6: {
			const int lp = objectOfType(at.value, "LipsPicture");
			if (lp < 0 || sc.getTypeSize(sc.getObject(lp).type) != 6 || sc.getObject(lp).records < 1) {
				wrong = "a mouth isn't a LipsPicture";
				break;
			}
			const byte *q = sc.getRecord(lp, 0);
			Common::SharedPtr<Graphics::ManagedSurface> s;
			bool blend = false;
			const Common::String bad = decodeScenePicture(_engine, MmfwScripts::Resource{ READ_LE_UINT32(q) }, s, blend);
			if (!bad.empty()) {
				wrong = "a mouth, " + bad;
				break;
			}
			a->thresholds.push_back(q[4]);
			a->mouths.push_back(s);
			a->mouthBlend.push_back(blend);
			break;
		}
		case 7:
			// Scrappy's hint for it, a sound (0x43FF90, WP-159).
			a->hint = at.value;
			break;
		default:
			// 5, its extra channels: the animation's own play its sounds here.
			break;
		}
	}
	a->player.reset(new MmfwAnimPlayer());
	if (wrong.empty() && (anim < 0 || !a->player->load(sc, anim, _engine, a->layer)))
		wrong = "its animation can't run";
	if (wrong.empty() && a->mouths.empty())
		wrong = "it has no mouths";
	if (!wrong.empty()) {
		wrong = a->name + ": " + wrong;
		return Common::SharedPtr<Avatar>();
	}
	a->player->setSilent(_silent);
	a->player->playLabel(a->restLabel, true); // 0x44155F
	// Its keys (WP-158); Scooby's class by its rest label's key 1.
	a->player->registerKey(0);
	a->player->registerKey(1);
	a->player->registerKey(2);
	const MmfwAnimation &steps = a->player->getAnimation();
	for (uint s = steps.findLabel(a->restLabel); s < steps.getStepCount(); s++) {
		const MmfwScripts::AnimationStep &st = steps.getStep(s);
		if (st.op == MmfwAnimation::kOpFrame && st.v[0] != 0 && st.v[0] != a->restLabel)
			break;
		if (st.op == MmfwAnimation::kOpKey && st.v[0] == 1)
			a->keyedClass = true;
	}
	// Its fidgets: labels 3, 4 or 5 (0x42EF70); the first is 3 if it has it,
	// else 0 (0x42E980).
	const Common::Array<int16> &labels = a->player->getAnimation().getLabels();
	const auto has = [&labels](int16 l) { return Common::find(labels.begin(), labels.end(), l) != labels.end(); };
	a->fidgets = has(3) || has(4) || has(5);
	a->fidget = has(3) ? 3 : 0;
	// Its Dialog: each record's second value, unless -1 (0x42E980).
	const int dialog = objectOfType(s32At(p, 10), "Dialog");
	for (uint d = 0; dialog >= 0 && d < sc.getObject(dialog).records; d++) {
		const int32 v = s32At(sc.getRecord(dialog, d), 4);
		if (v != -1)
			a->dialog.push_back(v);
	}
	return a;
}

bool MmfwRoom::loadBarPicture(uint32 picture, const Common::Point &at, int layer, BarPicture &out, Common::String &wrong) {
	out.at = at;
	out.layer = layer;
	out.shown = true;
	const Common::String bad = decodeScenePicture(_engine, MmfwScripts::Resource{ picture }, out.surface, out.blend);
	if (!bad.empty()) {
		wrong = bad;
		return false;
	}
	return true;
}

bool MmfwRoom::loadToolbar(int32 value, Common::String &wrong) {
	const MmfwScripts &sc = *_scripts;
	const auto objectOfType = [&sc](int32 v, const char *type, uint16 size) {
		const int i = sc.resolveObject(v);
		return i >= 0 && sc.getTypeName(sc.getObject(i).type) == type && sc.getTypeSize(sc.getObject(i).type) == size && sc.getObject(i).records > 0 ? i : -1;
	};
	const int scene = objectOfType(value, "ToolbarScene", 10);
	Common::Array<MmfwTagged> tags;
	if (scene < 0 || !readTagged(sc, scene, tags)) {
		wrong = "it isn't a ToolbarScene";
		return false;
	}
	Toolbar &tb = _toolbar;
	tb = Toolbar();
	tb.name = sc.getObject(scene).name;
	bool data = false;
	Common::String bad;
	for (const MmfwTagged &t : tags) {
		const Common::String what = Common::String::format("tag %u: ", t.tag);
		switch (t.tag) {
		case 0: {
			// ToolbarData (0x444EF0): the viewport, shut at +8, the slide's tick and step.
			const int d = objectOfType(t.value, "ToolbarData", 20);
			if (d < 0) {
				wrong = what + "not a ToolbarData";
				return false;
			}
			const byte *p = sc.getRecord(d, 0);
			tb.rect = Common::Rect(s16At(p, 0), s16At(p, 2), s16At(p, 4), s16At(p, 6));
			tb.rest = s32At(p, 8);
			tb.interval = s32At(p, 12) > 0 ? (uint32)s32At(p, 12) : 30;
			tb.step = s32At(p, 16) > 0 ? s32At(p, 16) : 15;
			data = true;
			break;
		}
		case 1:
		case 2:
		case 9: {
			// The main menu's and Suspects and Clues' Pictures (0x442F00), the
			// Diary's PictureWithoutLayer (0x443F60; Inferred: at layer 201).
			const bool diary = t.tag == 9;
			const int o = diary ? objectOfType(t.value, "PictureWithoutLayer", 8) : objectOfType(t.value, "Picture", 10);
			if (o < 0) {
				wrong = what + (diary ? "not a PictureWithoutLayer" : "not a Picture");
				return false;
			}
			const byte *p = sc.getRecord(o, 0);
			BarPicture &b = t.tag == 1 ? tb.mainMenu : t.tag == 2 ? tb.suspects : tb.diary;
			if (!loadBarPicture(READ_LE_UINT32(p), Common::Point(s16At(p, 4), s16At(p, 6)), diary ? 201 : u16At(p, 8), b, bad)) {
				wrong = what + bad;
				return false;
			}
			break;
		}
		case 3: {
			// InventorySlots (0x443100): the two fingerprints, four places, two layers.
			const int o = objectOfType(t.value, "InventorySlots", 28);
			if (o < 0) {
				wrong = what + "not an InventorySlots";
				return false;
			}
			const byte *p = sc.getRecord(o, 0);
			bad = decodeScenePicture(_engine, MmfwScripts::Resource{ READ_LE_UINT32(p) }, tb.dim, tb.dimBlend);
			if (bad.empty())
				bad = decodeScenePicture(_engine, MmfwScripts::Resource{ READ_LE_UINT32(p + 4) }, tb.thumb, tb.thumbBlend);
			if (!bad.empty()) {
				wrong = what + bad;
				return false;
			}
			for (uint k = 0; k < 4; k++) {
				Slot &s = tb.slots[k];
				const Common::Point at(s16At(p, 8 + 4 * k), s16At(p, 10 + 4 * k));
				s.print.at = s.picture.at = at;
				s.print.layer = u16At(p, 24);
				s.picture.layer = u16At(p, 26);
				s.print.surface = tb.dim;
				s.print.blend = tb.dimBlend;
				s.picture.shown = false;
				s.item = kNoItem;
			}
			break;
		}
		case 4:
		case 5: {
			// The Mystery Machine (0x442AD0) and the snack box (0x442490).
			const int o = objectOfType(t.value, "AnimationInstance", 10);
			const int anim = o >= 0 ? sc.resolveObject(s32At(sc.getRecord(o, 0), 0)) : -1;
			Common::SharedPtr<MmfwAnimPlayer> player(new MmfwAnimPlayer());
			if (anim < 0 || !player->load(sc, anim, _engine, (int16)u16At(sc.getRecord(o, 0), 8))) {
				wrong = what + "its AnimationInstance can't run";
				return false;
			}
			player->setSilent(_silent);
			const Common::Point at(s16At(sc.getRecord(o, 0), 4), s16At(sc.getRecord(o, 0), 6));
			if (t.tag == 4) {
				tb.van = player;
				tb.vanAt = at;
				// At rest at label 226 (0x442C3C). 0x442D10 plays it too,
				// under key 0, which no step of TOOLBAR_MM fires.
				tb.van->playLabel(226, true);
			} else {
				tb.snackBox = player;
				tb.snackAt = at;
				tb.snackLayer = u16At(sc.getRecord(o, 0), 8);
				// 0x442490 registers 0x4428E0 under key 0: the end of
				// label 232's shake brings the box back (WP-159).
				tb.snackBox->registerKey(0);
			}
			break;
		}
		case 6: {
			// The digits 0 to 9 (+0x94), a RawPictureList: each picture at 2.
			const int o = objectOfType(t.value, "RawPictureList", 10);
			if (o < 0) {
				wrong = what + "not a RawPictureList";
				return false;
			}
			for (uint r = 0; r < sc.getObject(o).records; r++) {
				BarPicture b;
				if (!loadBarPicture(READ_LE_UINT32(sc.getRecord(o, r) + 2), Common::Point(), 0, b, bad)) {
					wrong = what + bad;
					return false;
				}
				tb.digits.push_back(b);
			}
			break;
		}
		case 7:
			// The digits' place from the snack box's (+0x98, +0x9C).
			tb.digitsAt = Common::Point((int16)(t.value & 0xFFFF), (int16)((uint32)t.value >> 16));
			break;
		case 8: {
			// Scrappy (0x442D20): an AvatarInstance; its dialog and effects volumes are slots 6 and 5.
			const int o = objectOfType(t.value, "AvatarInstance", 14);
			if (o < 0) {
				wrong = what + "not an AvatarInstance";
				return false;
			}
			tb.scrappy = loadAvatar(sc.getRecord(o, 0), bad);
			if (!tb.scrappy)
				warning("MMFW: %s, the toolbar's Scrappy: %s; left out", _name.c_str(), bad.c_str());
			break;
		}
		case 10: {
			// An item's number and its picture in a slot (InventoryData, +0x4C).
			const int o = objectOfType(t.value, "InventoryData", 8);
			if (o < 0) {
				wrong = what + "not an InventoryData";
				return false;
			}
			tb.numbers.push_back(s32At(sc.getRecord(o, 0), 0));
			BarPicture b;
			if (!loadBarPicture(READ_LE_UINT32(sc.getRecord(o, 0) + 4), Common::Point(), 0, b, bad)) {
				warning("MMFW: %s, the toolbar's item %s: %s; left out", _name.c_str(), sc.getObject(o).name.c_str(), bad.c_str());
				break;
			}
			tb.items[s32At(sc.getRecord(o, 0), 0)] = b;
			break;
		}
		default:
			warning("MMFW: %s, the toolbar's tag %u, which the reader (0x444AAC) doesn't have; skipped", _name.c_str(), t.tag);
			break;
		}
	}
	if (!data || !tb.van || !tb.snackBox) {
		wrong = !data ? "it has no ToolbarData (tag 0)" : "it lacks the Mystery Machine or the snack box (tags 4, 5)";
		return false;
	}
	tb.x = tb.rest;
	tb.built = true;
	return true;
}

void MmfwRoom::readApplicationData() {
	// theCommonApplicationData, read by the stage (0x43C650): +0 the no-snack
	// lines (+0x4DC), +4 to +0xC the clickables' chances by level (+0x4F0 to
	// +0x4F8, WP-168), +0x10 the main menu's sound (+0x500).
	_noSnackSounds.clear();
	_menuSound = -1;
	_chances[0] = _chances[1] = _chances[2] = -1;
	for (uint i = 0; i < _scripts->getCount(); i++) {
		if (_scripts->getTypeName(_scripts->getObject(i).type) != "CommonApplicationData" || _scripts->getTypeSize(_scripts->getObject(i).type) < 20 ||
		    _scripts->getObject(i).records < 1)
			continue;
		const byte *p = _scripts->getRecord(i, 0);
		Common::Array<MmfwScripts::Resource> sounds;
		const int pool = _scripts->resolveObject(s32At(p, 0));
		if (pool >= 0 && _scripts->getSounds(pool, sounds)) {
			for (const MmfwScripts::Resource &s : sounds)
				_noSnackSounds.push_back((int32)s.value);
		}
		for (uint k = 0; k < 3; k++) {
			_chances[k] = s32At(p, 4 + 4 * k);
			if (_chances[k] < 0 || _chances[k] > 100)
				warning("MMFW: %s's chance at level %u is %d, not 0 to 100", _scripts->getObject(i).name.c_str(), k, _chances[k]);
		}
		const int32 menu = s32At(p, 16);
		// The field is a member of Mummy.MMA, the application's own sounds.
		for (const MmfwArchive *a : _engine.getMmfwArchives()) {
			if (a->getTag() == "Sounds" && a->getFileName().hasSuffixIgnoreCase("Mummy.MMA"))
				_menuSound = (int32)(((uint32)a->getArchiveId() << 16) | (uint32)(menu & 0xFFFF));
		}
		break;
	}
}

Common::Rect MmfwRoom::barClip() const {
	const Common::Point o = barOrigin();
	return Common::Rect(o.x, o.y, o.x + _toolbar.rect.width(), o.y + _toolbar.rect.height()).findIntersectingRect(Common::Rect(640, 480));
}

bool MmfwRoom::isHeld(int32 item) const {
	return Common::find(_state.set.begin(), _state.set.end(), (uint32)item) != _state.set.end();
}

void MmfwRoom::setSlot(uint k, int32 item) {
	// 0x443E50: the thumb's fingerprint under the item's picture; the dim one alone.
	Slot &s = _toolbar.slots[k];
	if (s.item == item)
		return;
	if (item != kNoItem) {
		s.print.surface = _toolbar.thumb;
		s.print.blend = _toolbar.thumbBlend;
		if (_toolbar.items.contains(item)) {
			const BarPicture &b = _toolbar.items[item];
			s.picture.surface = b.surface;
			s.picture.blend = b.blend;
			s.picture.shown = true;
		} else {
			warning("MMFW: %s: item %d has no picture in the toolbar; its slot shows none", _name.c_str(), item);
			s.picture.shown = false;
		}
	} else {
		s.print.surface = _toolbar.dim;
		s.print.blend = _toolbar.dimBlend;
		s.picture.shown = false;
	}
	s.item = item;
}

void MmfwRoom::showDigits() {
	// 0x442940: the count's tens and units from the digits, side by side and
	// centred on the snack box's place plus tag 7; label 231, with the stop
	// (0x442A9E), which ends a shake's sound.
	Toolbar &tb = _toolbar;
	tb.count = _state.slots[0];
	tb.snackBox->playLabel(231, true);
	tb.digitsShown = tb.digitsSet = false;
	tb.tens.shown = tb.units.shown = false;
	if (tb.digits.size() < 10)
		return;
	const uint32 tens = tb.count / 10, units = tb.count % 10;
	if (tens >= tb.digits.size()) {
		warning("MMFW: %s: the snack count %u has no digit for its tens; not shown", _name.c_str(), tb.count);
		return;
	}
	tb.tens = tb.digits[tens];
	tb.units = tb.digits[units];
	const int w1 = tb.tens.surface->w, w2 = tb.units.surface->w;
	const Common::Point centre = tb.snackAt + tb.digitsAt;
	tb.tens.at = Common::Point(centre.x - (w1 + w2) / 2, centre.y);
	tb.units.at = Common::Point(tb.tens.at.x + w1, centre.y);
	// Ten layers above the snack box's own (0x442490: 0x406270 + 10), so over
	// its picture, which its steps put two above.
	tb.tens.layer = tb.units.layer = tb.snackLayer + 10;
	tb.tens.shown = tb.units.shown = true;
	tb.digitsShown = tb.digitsSet = true;
}

bool MmfwRoom::isSnackBoxShown() const {
	if (!_toolbar.built || _toolbar.snackBox->getSpriteCount() < 2)
		return false;
	const MmfwAnimPlayer::Sprite &s = _toolbar.snackBox->getSprite(1);
	return s.visible && s.surface;
}

void MmfwRoom::hideDigits() {
	// 0x442910: the digits hidden, label 232, with the stop (0x442934).
	_toolbar.tens.shown = _toolbar.units.shown = false;
	_toolbar.digitsShown = false;
	_toolbar.snackBox->playLabel(232, true);
}

void MmfwRoom::refreshToolbar() {
	// 0x401D20: the slots emptied, then the items into them in order; the
	// snack count from slot 0; the Diary while flag 4 is set.
	if (!_toolbar.built)
		return;
	for (uint k = 0; k < 4; k++)
		setSlot(k, kNoItem);
	uint k = 0;
	for (uint32 item : _state.set) {
		if (k < 4)
			setSlot(k, (int32)item);
		else
			warning("MMFW: %s: item %u is a fifth; the toolbar has four slots", _name.c_str(), item);
		k++;
	}
	showDigits();
	_toolbar.diary.shown = _toolbar.diary.surface && _state.flags[4] != 0;
	buildRegions();
}

bool MmfwRoom::openToolbar(int callback) {
	// 0x445270: only if it isn't moving; label 227, then the slide.
	if (!_toolbar.built || _toolbar.sliding)
		return false;
	_toolbar.callback = callback;
	_toolbar.van->gotoLabel(227);
	_toolbar.sliding = true;
	_toolbar.fromOpen = isToolbarOpen();
	_toolbar.wrapped = false;
	_toolbar.nextAt = 0; // its first tick an interval after the next update
	return true;
}

bool MmfwRoom::shutToolbar() {
	// 0x4452F0: as 0x445270 with nothing at the end.
	return openToolbar(0);
}

void MmfwRoom::slideTick() {
	// 0x444BF0, every +0x24 ms. From shut: +0x28 px a tick to 0, label 229
	// when its left passes the screen's width less the distance (-120), 226
	// at 0. From open: on to the right, off the screen; back at -640, label
	// 229; on to its rest, 226 there. Only 226 is played with the stop
	// (0x444D5E, 0x444DF3); 227 and 229 go by 0x4064C0.
	Toolbar &tb = _toolbar;
	const int32 width = 640;
	int32 x = tb.x + tb.step;
	bool done = false;
	if (!tb.fromOpen) {
		if (x >= 0) {
			x = 0;
			done = true;
		} else if ((0 - tb.rest) - width <= x && !tb.wrapped) {
			tb.van->gotoLabel(229);
			tb.wrapped = true;
		}
	} else if (tb.x < tb.rest) {
		if (x >= tb.rest) {
			x = tb.rest;
			done = true;
		}
	} else if (x >= width) {
		if (!tb.wrapped) {
			tb.van->gotoLabel(229);
			tb.wrapped = true;
		}
		x = -width;
	}
	tb.x = x;
	if (!done)
		return;
	tb.sliding = false;
	tb.van->playLabel(226, true);
	tb.wrapped = false;
	const int callback = tb.fromOpen ? 0 : tb.callback;
	tb.callback = 0;
	debugC(1, kDebugScript, "room %s: the toolbar is %s", _name.c_str(), tb.fromOpen ? "shut" : "open");
	if (callback == 1)
		refreshToolbar();
	else if (callback == 2)
		hideDigits();
	buildRegions();
}

bool MmfwRoom::toolbarBounds(int32 id, Common::Rect &out) const {
	if (!_toolbar.built)
		return false;
	const Toolbar &tb = _toolbar;
	const Common::Point o = barOrigin();
	const auto picture = [&](const BarPicture &b) {
		if (!b.shown || !b.surface)
			return false;
		out = Common::Rect(o.x + b.at.x, o.y + b.at.y, o.x + b.at.x + b.surface->w, o.y + b.at.y + b.surface->h);
		return true;
	};
	bool any = false;
	switch (id) {
	case kIdMainMenu: any = picture(tb.mainMenu); break;
	case kIdSuspects: any = picture(tb.suspects); break;
	case kIdDiary: any = picture(tb.diary); break;
	case kIdMysteryMachine: any = spritesBounds(*tb.van, o + tb.vanAt, out); break;
	case kIdSnackBox: any = spritesBounds(*tb.snackBox, o + tb.snackAt, out); break;
	case kIdScrappy: any = tb.scrappy && spritesBounds(*tb.scrappy->player, o + tb.scrappy->origin, out); break;
	default:
		// A slot: its item's picture, if it has one (Inferred: an empty slot isn't clicked).
		if (id >= kIdSlot0 && id < kIdSlot0 + 4 && tb.slots[id - kIdSlot0].item != kNoItem)
			any = picture(tb.slots[id - kIdSlot0].picture);
		break;
	}
	if (!any)
		return false;
	out = out.findIntersectingRect(barClip());
	return !out.isEmpty();
}

bool MmfwRoom::toolbarHit(int32 id, const Common::Point &p) const {
	// A button's pixels within the viewport, by the game's test (mmfwPixelHits()).
	const Toolbar &tb = _toolbar;
	if (!barClip().contains(p))
		return false;
	const Common::Point o = barOrigin();
	switch (id) {
	case kIdMainMenu: return hitsAt(*tb.mainMenu.surface, tb.mainMenu.blend, o + tb.mainMenu.at, p);
	case kIdSuspects: return hitsAt(*tb.suspects.surface, tb.suspects.blend, o + tb.suspects.at, p);
	case kIdDiary: return tb.diary.shown && hitsAt(*tb.diary.surface, tb.diary.blend, o + tb.diary.at, p);
	case kIdMysteryMachine: return spriteHit(*tb.van, o + tb.vanAt, p);
	case kIdSnackBox: return spriteHit(*tb.snackBox, o + tb.snackAt, p);
	case kIdScrappy: return tb.scrappy && spriteHit(*tb.scrappy->player, o + tb.scrappy->origin, p);
	default: {
		const Slot &s = tb.slots[id - kIdSlot0];
		return s.picture.shown && s.picture.surface && hitsAt(*s.picture.surface, s.picture.blend, o + s.picture.at, p);
	}
	}
}

int32 MmfwRoom::getRegionHint(const Region &r) const {
	switch (r.kind) {
	case Region::kExit: return _exits[r.index].hint;
	case Region::kAvatar: return _avatars[r.index]->hint;
	case Region::kPicture: return _stills[r.index].hint;
	default: return -1;
	}
}

Common::String MmfwRoom::describeRegion(int k) const {
	// What region @p k is, as describeClick() gives it at a point of its own.
	Common::Point q;
	return k >= 0 && findPoint((uint)k, q) ? describeClick(q) : Common::String("the background");
}

Common::String MmfwRoom::scrappySays(int32 sound, uint32 now, const Common::String &what) {
	// 0x43FFA0 -> 0x440000: his talking label (vtable +4, label 6), the room counted busy.
	if (!_toolbar.scrappy)
		return "Scrappy isn't placed, nothing";
	Avatar &a = *_toolbar.scrappy;
	MmfwScripts::Resource r;
	r.value = (uint32)sound;
	if (!sayAs(a, r, now, false, what))
		return Common::String::format("%s can't say %s", a.name.c_str(), describeSound(sound).c_str());
	return Common::String::format("%s says %s", a.name.c_str(), describeSound(sound).c_str());
}

void MmfwRoom::backToNormal(uint32 now) {
	refreshToolbar();
	enterNormal(now);
}

Common::String MmfwRoom::clickToolbar(int32 id, uint32 now) {
	// The normal state's slot 13 (0x404020): 3 and 8 straight to the
	// application (+0x6C, scenes 10 and 11); the rest through 0x43E820, the
	// idle timer reset first, by the jump table at 0x43EC04.
	if (id == kIdSuspects) {
		_mode = kModeLeave;
		_leaveScene = kSceneSuspects;
		return Common::String::format("Suspects and Clues (ID %d): the application's +0x6C(%d): the room leaves for it", id, kSceneSuspects);
	}
	if (id == kIdDiary) {
		// WP-163: the Diary is built.
		_mode = kModeLeave;
		_leaveScene = kSceneDiary;
		return Common::String::format("the Diary (ID %d): the application's +0x6C(%d): the room leaves for it", id, kSceneDiary);
	}
	resetIdle(now);
	switch (id) {
	case kIdMainMenu: {
		// Case 0 (0x43E9E6): the stage's sound (0x435140), then the leave state for scene 8.
		leaveNormal();
		const MmfwArchive *archive = nullptr;
		const MmfwSounds *sounds = nullptr;
		MmfwScripts::Resource r;
		r.value = (uint32)_menuSound;
		if (_menuSound != -1) {
			archive = MmfwScripts::findResource(_engine.getResourceArchives(), r, false);
			sounds = archive ? _engine.getSounds(archive) : nullptr;
		}
		if (!sounds || r.getMember() >= sounds->getCount()) {
			_mode = kModeLeave;
			_leaveScene = kSceneMainMenu;
			return "the main menu (ID 0, 0x43E9E6): no sound; the leave state for scene 8";
		}
		const uint32 length = sounds->getLengthMs(r.getMember());
		if (!_silent)
			_engine.playSound(*sounds, r.getMember(), _effect);
		_mode = kModeSound;
		_soundUntil = now + length;
		return Common::String::format("the main menu (ID 0, 0x43E9E6): the stage's sound %s, %u ms%s, then the leave state for scene 8",
		                              describeSound(_menuSound).c_str(), length, _silent ? ", silently" : "");
	}
	case kIdScrappy:
		// Case 1 (0x43EAD9): the help state (+0x1CC), its cursor mode 2.
		leaveNormal();
		_mode = kModeHelp;
		return "Scrappy (ID 1, 0x43EAD9): the help state";
	case kIdSnackBox: {
		// Case 2 (0x43E856): a snack if slot 0 has one; else Scrappy's next no-snack line.
		const uint32 snacks = _state.slots[0];
		if (snacks > 0) {
			leaveNormal();
			_mode = kModeSnack;
			hideDigits();
			return Common::String::format("the snack box (ID 2, 0x43E856): slot 0 is %u: the snack state, the count hidden, label 232", snacks);
		}
		const Common::String who = "the snack box (ID 2, 0x43E856): slot 0 is 0: ";
		if (_noSnackSounds.empty())
			return who + "no lines, nothing";
		const uint line = _noSnackNext >= _noSnackSounds.size() ? 0 : _noSnackNext;
		const int32 sound = _noSnackSounds[line];
		_noSnackNext = line + 1;
		if (sound == -1)
			return who + Common::String::format("line %u is -1, nothing", line);
		if (anyTalking())
			return who + Common::String::format("line %u, but someone is talking, nothing", line);
		return who + Common::String::format("line %u: ", line) + scrappySays(sound, now, Common::String::format("the no-snack line %u", line));
	}
	case kIdMysteryMachine:
		// Case 9 (0x43EB82): open if shut, else shut.
		if (isToolbarOpen())
			return shutToolbar() ? "the Mystery Machine (ID 9): open, so it shuts" : "the Mystery Machine (ID 9): moving, nothing";
		return openToolbar(0) ? "the Mystery Machine (ID 9): shut, so it opens" : "the Mystery Machine (ID 9): moving, nothing";
	default:
		if (id >= kIdSlot0 && id < kIdSlot0 + 4)
			return pickUp(id - kIdSlot0, now);
		return Common::String::format("the toolbar's ID %d: nothing", id);
	}
}

Common::String MmfwRoom::pickUp(uint k, uint32 now) {
	// Cases 4 to 7 (0x43EE20): the slot's item as the cursor, the slot emptied, the inventory state.
	const int32 item = _toolbar.slots[k].item;
	if (item == kNoItem)
		return Common::String::format("slot %u (ID %d): empty, nothing", k, k + kIdSlot0);
	setSlot(k, kNoItem);
	leaveNormal();
	_mode = kModeInventory;
	_held = item;
	buildRegions();
	return Common::String::format("slot %u (ID %d, 0x43EE20): item %d picked up, the slot emptied, the cursor %u", k, k + kIdSlot0, item,
	                              kItemCursorBase + (uint32)item);
}

Common::String MmfwRoom::useItem(int k, uint32 now) {
	// The inventory state (vtable 0x4793A0): an exit, avatar, picture or
	// animation through the logic pool, context (1, kind, the item, ...);
	// anything else, or no statement, slot 17.
	const Common::String item = Common::String::format("item %d on ", _held);
	if (k < 0)
		return item + "the background: slot 17 (0x43F8C0): " + wrongItem(now);
	const Region r = _regions[k];
	int32 context[6] = { 1, 0, _held, 0, 0, 0 };
	Common::String what;
	switch (r.kind) {
	case Region::kExit:
		context[5] = _exits[r.index].scene;
		what = Common::String::format("the exit to scene %d (0x43F600): pool (1, 0, %d, -, -, %d)", _exits[r.index].scene, _held, context[5]);
		break;
	case Region::kAvatar:
		context[1] = 2;
		context[3] = _avatars[r.index]->id;
		what = Common::String::format("avatar %d %s (0x44DD40, 0x43F700): pool (1, 2, %d, %d, -, -)", context[3], _avatars[r.index]->name.c_str(), _held,
		                              context[3]);
		break;
	case Region::kPicture:
	case Region::kAnimation:
		context[1] = 1;
		context[4] = getRegionTarget(r);
		what = Common::String::format("%s %d (0x43F7E0): pool (1, 1, %d, -, %d, -)", r.kind == Region::kPicture ? "picture" : "animation", context[4], _held,
		                              context[4]);
		break;
	default:
	{
		// Named before slot 17 runs: its refresh rebuilds the regions.
		const Common::String on = describeRegion(k);
		return item + on + ": slot 17 (0x43F8C0): " + wrongItem(now);
	}
	}
	Common::String statement;
	const int32 id = queryPool(context, statement);
	if (id < 0)
		return item + what + ": none; slot 17 (0x43F8C0): " + wrongItem(now);
	// The state's leave (slot 2): the refresh, the item back if still held.
	refreshToolbar();
	startSequence(id, now, false, -1);
	return item + what + Common::String::format(": logic statement %s: sequence %d; the refresh", statement.c_str(), id);
}

Common::String MmfwRoom::wrongItem(uint32 now) {
	// 0x43F8C0: no one talking, tag 12's next line (0x437FD0) and the normal
	// state; else the line waits for the talking to end (+0x1F0). Then the
	// refresh, which puts the item back.
	refreshToolbar();
	if (anyTalking()) {
		_mode = kModeInvalidWait;
		return "someone is talking, so the line waits (+0x1F0); the refresh";
	}
	const Common::String said = sayWrongLine(now);
	enterNormal(now);
	return said + "; the normal state, the refresh";
}

Common::String MmfwRoom::sayWrongLine(uint32 now) {
	// 0x437FD0: tag 12's line at +0x130, said by the avatar with its ID; +0x130 on, in turn.
	if (anyTalking() || _wrongSounds.empty())
		return _wrongSounds.empty() ? "no wrong item lines (tag 12), nothing" : "someone is talking, nothing";
	const uint line = _wrongNext;
	_wrongNext = (_wrongNext + 1) % _wrongSounds.size();
	const int k = findAvatar(_wrongAvatars[line]);
	if (k < 0) {
		warning("MMFW: %s: tag 12's line %u is avatar %d's, who isn't in the room; it isn't said", _name.c_str(), line, _wrongAvatars[line]);
		return Common::String::format("tag 12's line %u: avatar %d isn't in the room, nothing", line, _wrongAvatars[line]);
	}
	return Common::String::format("tag 12's line %u: ", line) + sayLine(*_avatars[k], _wrongSounds[line], now);
}

Common::String MmfwRoom::clickSnack(int k, uint32 now) {
	// The snack state (vtable 0x4787E8): Scooby (1) or Shaggy (4) eats it
	// (0x43FA70); anything else is slot 17's wrong line.
	if (k < 0)
		return "a snack on the background: slot 17 (0x43F8C0): " + wrongItem(now);
	const Region r = _regions[k];
	if (r.kind != Region::kAvatar || (_avatars[r.index]->id != 1 && _avatars[r.index]->id != 4)) {
		const Common::String on = r.kind == Region::kAvatar ? Common::String::format("avatar %d %s", _avatars[r.index]->id, _avatars[r.index]->name.c_str()) :
		                          describeRegion(k);
		return "a snack on " + on + ": slot 17 (0x43F8C0): " + wrongItem(now);
	}
	Avatar &a = *_avatars[r.index];
	const Common::String who = Common::String::format("a snack on avatar %d %s (0x43FA70): ", a.id, a.name.c_str());
	if (isBusy(a)) {
		backToNormal(now);
		return who + "busy, so nothing; the normal state, the refresh";
	}
	// 0x438120: label 199 by the vtable's +8 (0x438219), as op 2's.
	playFromRest(a, kSnackLabel, now);
	// The room's +0x48: the Game Center's (0x44DEC0) sets flag 5, then
	// 0x438260; a GenericScene's is 0x438260 alone (WP-167). 0x438260: slot
	// 0 less one, the toolbar shut.
	const bool flag5 = _scene == kGameCenterScene;
	if (flag5)
		_state.flags[5] = 1;
	// The Pyramid Entrance's (0x4558C0, WP-171): slot 18, the snacks its
	// doorway still wants, less one unless it is 0; slot 0 less one; and the
	// toolbar shut only if slot 18 is 0 by now, so it stays open until then.
	uint32 &wanted = _state.slots[kSlotPyramidSnacks];
	const bool counts = _scene == kPyramidEntranceScene;
	if (counts && wanted != 0)
		wanted -= 1;
	_state.slots[0] -= 1;
	const bool stays = counts && wanted != 0;
	const char *const bar = stays ? "stays open" : shutToolbar() ? "shuts" : "is moving";
	// The pool, context (4, 3, ...): the rest of it isn't set (Inferred: 0).
	const int32 context[6] = { 4, 3, 0, 0, 0, 0 };
	Common::String statement, pool = "none";
	const int32 id = queryPool(context, statement);
	if (id >= 0) {
		MmfwSequencePlayer silent;
		const int object = findSequence(id);
		pool = Common::String::format("logic statement %s: sequence %d, silently", statement.c_str(), id);
		if (object >= 0 && silent.start(*_scripts, object, true))
			silent.run(*this, now);
	}
	backToNormal(now);
	return who + Common::String::format("label %d; %s, slot 0 now %u, %s; pool (4, 3, -, -, -, -): %s; the normal state, the refresh",
	                                    kSnackLabel, flag5 ? "flag 5 set" : "flag 5 as it was", _state.slots[0],
	                                    counts ? Common::String::format("slot %u now %u, the toolbar %s", kSlotPyramidSnacks, wanted, bar).c_str() :
	                                             Common::String::format("the toolbar %s", bar).c_str(),
	                                    pool.c_str());
}

Common::String MmfwRoom::clickHelp(int k, uint32 now) {
	// The help state (vtable 0x478740): an exit's, avatar's or still
	// picture's hint said by Scrappy; then the normal state (+0x44).
	Common::String did;
	if (k < 0) {
		did = "help on the background: nothing";
	} else {
		const Region r = _regions[k];
		switch (r.kind) {
		case Region::kExit: {
			// 0x43F120: if no one talks, the hint, unchecked.
			const int32 hint = _exits[r.index].hint;
			did = Common::String::format("help on the exit to scene %d (0x43F120): ", _exits[r.index].scene);
			did += anyTalking() ? Common::String("someone is talking, nothing") : scrappySays(hint, now, Common::String::format("the exit to scene %d's hint", _exits[r.index].scene));
			break;
		}
		case Region::kAvatar: {
			// 0x43F2A0: its tag 7, unless -1.
			const Avatar &a = *_avatars[r.index];
			did = Common::String::format("help on avatar %d %s (0x43F2A0): ", a.id, a.name.c_str());
			did += a.hint == -1 ? Common::String("no hint, nothing") : scrappySays(a.hint, now, a.name + "'s hint (tag 7)");
			break;
		}
		case Region::kPicture: {
			// 0x43F440: a still picture's hint (0x437CD0), unless -1.
			const int32 hint = _stills[r.index].hint;
			did = Common::String::format("help on picture %d (0x43F440): ", _stills[r.index].id);
			did += hint == -1 ? Common::String("no hint, nothing") : scrappySays(hint, now, Common::String::format("picture %d's hint", _stills[r.index].id));
			break;
		}
		default:
			did = "help on " + describeRegion(k) + ": nothing";
			break;
		}
	}
	enterNormal(now);
	return did + "; the normal state";
}

} // End of namespace Terraglyph
