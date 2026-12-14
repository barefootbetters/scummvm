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
#include "terraglyph/mmfw_archive.h"
#include "terraglyph/mmfw_input.h"
#include "terraglyph/mmfw_mystery.h"
#include "terraglyph/mmfw_picture.h"
#include "terraglyph/mmfw_room.h"
#include "terraglyph/mmfw_sound.h"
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
void drawLayer(Graphics::ManagedSurface &dst, const Graphics::ManagedSurface &src, const Common::Point &at, bool blend) {
	if (!blend) {
		dst.blitFrom(src, at);
		return;
	}
	const Common::Rect area = Common::Rect(at.x, at.y, at.x + src.w, at.y + src.h).findIntersectingRect(Common::Rect(dst.w, dst.h));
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
	static const char *const kKinds[] = { "num", "obj:Animation", "num", "num", "num", "num", "obj:LipsPicture", "pict" };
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
	/** Throws by returning false with @p fault set */
	bool named(int32 v, const char *kind, Common::String &out, Common::String &fault) const;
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
		if (!named(s32At(p, 4), "pict", a, fault) || !named(s32At(p, 14), "pict", b, fault))
			return false;
		out = Common::String::format("id %d %s layer %u at (%d, %d) %s cursor %d", s32At(p, 0), a.c_str(), u16At(p, 8), s16At(p, 10), s16At(p, 12),
		                             b.c_str(), s32At(p, 18));
	} else if (type == "Clickable") {
		if (!named(s32At(p, 8), "obj:Animation", a, fault))
			return false;
		out = Common::String::format("id %d layer %u %u %s", s32At(p, 0), u16At(p, 4), u16At(p, 6), a.c_str());
	} else if (type == "ExitMolecule") {
		if (!named(s32At(p, 14), "pict", a, fault))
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

} // End of anonymous namespace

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
				const byte *p = sc.getRecord(list, k);
				Common::SharedPtr<Avatar> a(new Avatar());
				a->object = objectOfType(s32At(p, 0), "Avatar");
				a->origin = Common::Point(s16At(p, 4), s16At(p, 6));
				a->layer = (int16)u16At(p, 8);
				Common::Array<MmfwTagged> tags;
				if (a->object < 0 || !readTagged(sc, a->object, tags)) {
					warning("MMFW: %s, avatar %u of %s isn't an Avatar; left out", _name.c_str(), k, sc.getObject(list).name.c_str());
					continue;
				}
				a->name = sc.getObject(a->object).name;
				int anim = -1;
				Common::String wrong;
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
					default:
						// 5, its extra channels: the animation's own play its sounds
						// here. 7: Unknown.
						break;
					}
				}
				a->player.reset(new MmfwAnimPlayer());
				if (wrong.empty() && (anim < 0 || !a->player->load(sc, anim, _engine, a->layer)))
					wrong = "its animation can't run";
				if (wrong.empty() && a->mouths.empty())
					wrong = "it has no mouths";
				if (!wrong.empty()) {
					warning("MMFW: %s, avatar %s: %s; left out", _name.c_str(), a->name.c_str(), wrong.c_str());
					continue;
				}
				a->player->setSilent(_silent);
				a->player->gotoLabel(a->restLabel);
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
				// Its fidgets: labels 3, 4 or 5 (0x42EF70); the first is 3 if it
				// has it, else 0 (0x42E980).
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
				_avatars.push_back(a);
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
				if (t.tag == 8)
					pl.clicks = u16At(p, 6); // its click labels, from 2 (0x431CF0)
				else
					pl.cursor = (uint32)s32At(p, 10);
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
		case 5: case 7: case 14: case 15: case 16: case 17: case 18: case 22:
			// The clicks' and the idle timer's (WP-158): read when they run.
			break;
		default:
			// The toolbar's and the inventory's (9, 12): logged.
			outOfScope += Common::String::format("%s%u", outOfScope.empty() ? "" : ", ", t.tag);
			break;
		}
	}
	if (!_background) {
		warning("MMFW: %s has no background it can draw; scene %d can't be built", _name.c_str(), scene);
		return false;
	}
	buildRegions();
	summary = Common::String::format("%s (object %d) as scene %d: background %s, music %s, %u avatars, %u pictures, %u animations, %u clickables, "
	                                 "%u exits; tags %s read for later packets",
	                                 _name.c_str(), room, scene, _engine.describeResource(findTagged(0), true).c_str(),
	                                 _engine.describeResource(_music.value, false).c_str(), _avatars.size(), _stills.size(), _animations.size(),
	                                 _clickables.size(), _exits.size(), outOfScope.empty() ? "none" : outOfScope.c_str());
	return true;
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
	if (_sequence.isRunning() || _fullScreen) {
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
	Avatar &a = *_avatars[k];
	const MmfwArchive *archive = MmfwScripts::findResource(_engine.getResourceArchives(), sound, false);
	const MmfwSounds *sounds = archive ? _engine.getSounds(archive) : nullptr;
	if (!sounds || sound.getMember() >= sounds->getCount()) {
		warning("MMFW: %s, sequence %s: %s's line 0x%08x is in no open sounds archive", _name.c_str(), _sequence.getName().c_str(), a.name.c_str(),
		        sound.value);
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
	// 0x4416C0: the talking label, then the lips every tick (tag 4).
	goLabel(a, kTalkLabel);
	a.talking = true;
	a.fromSequence = _sequence.isRunning();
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
	// done; the avatar's talking label loops until it's sent elsewhere).
	goLabel(a, a.restLabel);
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
	// 0x441A10: back to the rest label, then to this one.
	Avatar &a = *_avatars[k];
	goLabel(a, a.restLabel);
	goLabel(a, (int16)label);
}

void MmfwRoom::playFilm(MmfwScripts::Resource film) {
	// D1: the films' format isn't mapped yet, so each is named and skipped.
	Common::String name = Common::String::format("0x%08x", film.value);
	for (const MmfwArchive *a : _engine.getMmfwArchives()) {
		if (a->getTag() == "Films" && a->getArchiveId() == film.getArchiveId() && film.getMember() < a->getMemberCount())
			name = Common::String::format("%s %u %s", a->getFileName().c_str(), film.getMember(), a->getMemberAt(film.getMember()).name.c_str());
	}
	warning("%s: film %s isn't played: the films aren't mapped yet (WP-157 D1)", _engine.getGameId().c_str(), name.c_str());
	_filmsSkipped.push_back(name);
}

bool MmfwRoom::playAnimation(int object, uint32 now) {
	// 0x439E30: the animation on the room's stage, from label 1, drawn over
	// the room here (Inferred); the room's input is off meanwhile.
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
	for (const Common::SharedPtr<Avatar> &ap : _avatars) {
		Avatar &a = *ap;
		if (a.keyHeld)
			continue;
		changed |= a.player->update(now);
		// Its keys (WP-158).
		for (int32 key = a.player->takeFiredKey(); key >= 0; key = a.player->takeFiredKey()) {
			if (key == 0) {
				goLabel(a, a.restLabel); // 0x4418A0: 0x4064C0 with its rest label
			} else if (key == 2) {
				a.keyHeld = true; // 0x441820: 0x406530, its time the hold
				break;
			} else if (key == 1 && a.keyedClass) {
				a.keyedBusy = false; // 0x42F810, with no label queued (+0x40)
			}
		}
	}
	for (const Placed &p : _animations)
		changed |= p.player->update(now);
	for (const Placed &p : _clickables)
		changed |= p.player->update(now);
	if (_fullScreen) {
		changed |= _fullScreenPlayer->update(now);
		if (_fullScreenPlayer->hasEnded() || (_fullScreenPlayer->isHeld() && _fullScreenPlayer->getLabel() == MmfwAnimation::kEndLabel)) {
			debugC(1, kDebugScript, "room %s: animation %s ended", _name.c_str(), _fullScreenPlayer->getAnimation().getName().c_str());
			_fullScreenPlayer->stopSounds();
			_fullScreenPlayer.reset();
			_fullScreen = false;
			changed = true;
		}
	}
	Audio::Mixer *mixer = g_system->getMixer();
	for (const Common::SharedPtr<Avatar> &ap : _avatars) {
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
	// The sequence state's end (0x43F060) sets the state it holds: the
	// normal state, or for an exit's the leave state (WP-158).
	if (_mode == kModeSequence && !_sequence.isRunning() && !_fullScreen) {
		if (_exitSequence) {
			_mode = kModeLeave;
			_leaveScene = _exitScene;
			debugC(1, kDebugScript, "room %s: the exit's sequence ended; the room leaves for scene %d", _name.c_str(), _leaveScene);
		} else {
			enterNormal(now);
		}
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
	for (const Common::SharedPtr<Avatar> &a : _avatars) {
		g_system->getMixer()->stopHandle(a->voice);
		a->player->stopSounds();
	}
	for (const Placed &p : _animations)
		p.player->stopSounds();
	for (const Placed &p : _clickables)
		p.player->stopSounds();
	if (_fullScreenPlayer)
		_fullScreenPlayer->stopSounds();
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
	// Topmost first.
	Common::sort(_regions.begin(), _regions.end(), [](const Region &a, const Region &b) {
		return a.layer > b.layer;
	});
}

int MmfwRoom::hitTest(const Common::Point &p) const {
	if (_fullScreen)
		return -1;
	for (uint k = 0; k < _regions.size(); k++) {
		if (_regions[k].rect.contains(p) && regionHit(_regions[k], p))
			return (int)k;
	}
	return -1;
}

namespace {

/** Whether @p p is on an opaque pixel of @p surface, drawn at @p at */
bool opaqueAt(const Graphics::ManagedSurface &surface, bool blend, const Common::Point &at, const Common::Point &p) {
	if (!Common::Rect(at.x, at.y, at.x + surface.w, at.y + surface.h).contains(p))
		return false;
	if (!blend)
		return true;
	uint8 a, r, g, b;
	surface.format.colorToARGB(surface.getPixel(p.x - at.x, p.y - at.y), a, r, g, b);
	return a != 0;
}

} // End of anonymous namespace

bool MmfwRoom::spriteHit(const MmfwAnimPlayer &player, const Common::Point &origin, const Common::Point &p) const {
	for (uint s = 0; s < player.getSpriteCount(); s++) {
		const MmfwAnimPlayer::Sprite &sp = player.getSprite(s);
		if (sp.visible && sp.surface && opaqueAt(*sp.surface, sp.blend, origin + sp.at, p))
			return true;
	}
	return false;
}

bool MmfwRoom::regionHit(const Region &r, const Common::Point &p) const {
	// A click lands on a shown sprite's opaque pixels, not its box's empty
	// corners (Inferred, WP-158: else a gang member's box hides the
	// clickables before it); an exit is its rectangle.
	switch (r.kind) {
	case Region::kAvatar:
		return spriteHit(*_avatars[r.index]->player, _avatars[r.index]->origin, p);
	case Region::kClickable:
		return spriteHit(*_clickables[r.index].player, Common::Point(0, 0), p);
	case Region::kAnimation:
		return spriteHit(*_animations[r.index].player, Common::Point(0, 0), p);
	case Region::kPicture:
		return opaqueAt(*_stills[r.index].surface, _stills[r.index].blend, _stills[r.index].at, p);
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
	if (_fullScreen)
		add("a film");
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
	const int k = hitTest(p);
	return k >= 0 ? _regions[k].cursor : kBackgroundCursor;
}

Common::String MmfwRoom::describeClick(const Common::Point &p) const {
	const int k = hitTest(p);
	if (k < 0)
		return _fullScreen || _sequence.isRunning() ? "nothing, a sequence is playing" : "nothing, the background";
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
	};
	Common::Array<Item> items;
	uint order = 0;
	const auto add = [&](int layer, const Common::Point &at, const Graphics::ManagedSurface *s, bool blend) {
		if (s)
			items.push_back(Item{ layer, order++, at, s, blend });
	};
	// The background at layer 100 (0x431890).
	add(100, Common::Point(0, 0), _background.get(), _backgroundBlend);
	for (const Still &s : _stills) {
		if (s.shown)
			add(s.layer, s.at, s.surface.get(), s.blend);
	}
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
	for (const Placed &p : _animations) {
		if (p.shown)
			addPlayer(*p.player, Common::Point(0, 0), 0, nullptr);
	}
	for (const Placed &p : _clickables)
		addPlayer(*p.player, Common::Point(0, 0), 0, nullptr);
	for (const Common::SharedPtr<Avatar> &a : _avatars)
		addPlayer(*a->player, a->origin, 0, a.get());
	if (_fullScreen)
		addPlayer(*_fullScreenPlayer, Common::Point(0, 0), 0x10000, nullptr);
	Common::sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
		return a.layer != b.layer ? a.layer < b.layer : a.order < b.order;
	});
	frame.create(640, 480, Graphics::PixelFormat::createFormatRGBA32());
	frame.clear(frame.format.RGBToColor(0, 0, 0));
	for (const Item &i : items)
		drawLayer(frame, *i.surface, i.at, i.blend);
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

void MmfwRoom::goLabel(Avatar &a, int16 label) {
	a.keyHeld = false;
	// Scooby's class sets its busy byte as it plays a label (Inferred: it is
	// cleared only by its rest label's key 1, 0x42F810).
	if (label != a.restLabel)
		a.keyedBusy = true;
	a.player->gotoLabel(label);
}

bool MmfwRoom::isQuiet() const {
	if (_mode == kModeSequence || _fullScreen || anyTalking())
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
	// The room's talk count (+0x138).
	for (const Common::SharedPtr<Avatar> &a : _avatars) {
		if (a->talking)
			return true;
	}
	return false;
}

Common::String MmfwRoom::fidget(Avatar &a, uint32 now) {
	// 0x42F190: the label it holds, after the rest label (the vtable's +8);
	// then the next, if it is under 6 and the animation has it, else 3.
	const int16 label = a.fidget;
	goLabel(a, a.restLabel);
	goLabel(a, label);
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
	} else {
		const int k = hitTest(p);
		if (k < 0) {
			did = "the background: nothing";
		} else {
			const Region r = _regions[k];
			switch (r.kind) {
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
	if (hasTag(7))
		warning("MMFW: %s has tag 7, sequence %d, but the stage's chance (0x43CFE0) isn't read; the clickable plays", _name.c_str(), findTagged(7));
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
	const auto held = [&items](int32 i) { return Common::find(items.begin(), items.end(), (uint32)i) != items.end(); };
	if (held(item))
		return "held already, nothing";
	// Items 1, 2 and 5 pair with 0, 5 and 2 when those are held (vtable
	// +0x3C): the inventory packet's.
	const int32 partner = item == 1 ? 0 : item == 2 ? 5 : item == 5 ? 2 : -1;
	if (partner >= 0 && held(partner))
		warning("MMFW: %s: op 7's item %d pairs with item %d, which is held; the pairing is the inventory packet's, so %d is added as it is",
		        _name.c_str(), item, partner, item);
	if (items.size() >= MmfwGameState::kMaxSet) {
		warning("MMFW: %s: op 7's item %d doesn't fit; the items are full (%u)", _name.c_str(), item, MmfwGameState::kMaxSet);
		return "the items are full, nothing";
	}
	items.push_back((uint32)item);
	Common::String now;
	for (uint32 i : items)
		now += Common::String::format("%s%u", now.empty() ? "" : ", ", i);
	return "into the items (" + now + "); the toolbar's animation is the toolbar packet's, skipped";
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
			p.shown = show;
			buildRegions();
			return true;
		}
	}
	return false;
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
		addSequences(17);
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

} // End of namespace Terraglyph
