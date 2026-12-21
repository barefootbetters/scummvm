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
#include "common/textconsole.h"

#include "terraglyph/detection.h"
#include "terraglyph/mmfw/mystery.h"
#include "terraglyph/mmfw/sequence.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

bool readTagged(const MmfwScripts &sc, int index, Common::Array<MmfwTagged> &records) {
	records.clear();
	if (index < 0 || (uint)index >= sc.getCount())
		return false;
	const MmfwScripts::Object &o = sc.getObject(index);
	if (sc.getTypeSize(o.type) != 10)
		return false;
	for (uint r = 0; r < o.records; r++) {
		const byte *p = sc.getRecord(index, r);
		MmfwTagged t;
		t.tag = READ_LE_UINT16(p);
		t.value = (int32)READ_LE_UINT32(p + 2);
		records.push_back(t);
	}
	return !records.empty();
}

namespace {

/** An operand of a comparison (tags 9-13) */
int32 operand(const MmfwTagged &t, const MmfwGameState &state, byte mark) {
	switch (t.tag) {
	case 9: // a slot (0x430E50)
		return t.value >= 0 && (uint)t.value < MmfwGameState::kSlots ? (int32)state.slots[t.value] : 0;
	case 10: // a flag (0x430E40)
		return t.value >= 0 && (uint)t.value < MmfwGameState::kFlags ? state.flags[t.value] : 0;
	case 13: // the room's mark
		return mark;
	default: // 11, 12: the value itself (0x419CE0)
		return t.value;
	}
}

bool compare(int32 op, int32 a, int32 b) {
	// The table at 0x437A08.
	switch (op) {
	case 0: return a == b;
	case 1: return a != b;
	case 2: return a < b;
	case 3: return a <= b;
	case 4: return a > b;
	case 5: return a >= b;
	default: return false;
	}
}

} // End of anonymous namespace

int32 evaluateStatement(const Common::Array<MmfwTagged> &st, const int32 c[6], const MmfwGameState &state, byte mark) {
	int32 sequence = -1;
	for (uint r = 0; r < st.size(); r++) {
		const int32 v = st[r].value;
		bool holds = true;
		switch (st[r].tag) {
		case 0: holds = v == c[0]; break;
		case 1: holds = c[0] == 1 && v == c[2]; break;
		case 2: holds = c[1] == 2 && v == c[3]; break;
		case 3: holds = c[1] == 1 && v == c[4]; break;
		case 4: holds = c[1] == 0 && v == c[5]; break;
		case 5: holds = v == c[5]; break;
		case 6:
		case 7: {
			// The game state's list at +0x10 (0x430EF0), which 0x4311F0 writes after the slots: the save's `set`.
			const bool in = Common::find(state.set.begin(), state.set.end(), (uint32)v) != state.set.end();
			holds = st[r].tag == 6 ? in : !in;
			break;
		}
		case 8:
			if (r + 2 >= st.size())
				return -1;
			holds = compare(v, operand(st[r + 1], state, mark), operand(st[r + 2], state, mark));
			r += 2;
			break;
		case 14:
			sequence = v;
			break;
		default:
			break;
		}
		if (!holds)
			return -1;
	}
	return sequence;
}

const char *MmfwSequencePlayer::getOpName(uint16 op) {
	static const char *const kNames[] = {
		"say", "the sound", "label", "the label", "film", "animation", "animation object", "give an item", "take an item", "scene change",
		"the toolbar", "the next clue", "the Diary", "show", "hide", "music on", "music off", "idle sequence added", "idle sequence taken out",
		"idle sequences emptied",
		"op 20", "0x404410", "op 22", "0x404410", "a list", "0x404410", "a list", "0x404410", "pictures", "slot", "the slot's value", "flag",
		"the flag's value", "wait for the talking", "wait"
	};
	return op < ARRAYSIZE(kNames) ? kNames[op] : "unknown";
}

bool MmfwSequencePlayer::start(const MmfwScripts &sc, int index, bool silent) {
	*this = MmfwSequencePlayer();
	if (index < 0 || (uint)index >= sc.getCount() || sc.getTypeName(sc.getObject(index).type) != "Sequence" || !readTagged(sc, index, _steps)) {
		warning("MMFW: object %d isn't a Sequence with steps; it isn't played", index);
		return false;
	}
	_scripts = &sc;
	_object = index;
	_name = sc.getObject(index).name;
	_silent = silent;
	return true;
}

Common::String MmfwSequencePlayer::getWait() const {
	if (_delaying)
		return "delay";
	if (_waitFilm)
		return "film";
	if (_waitAnim)
		return "animation";
	if (_waitTalk)
		return "talking";
	return "";
}

Common::Array<Common::String> MmfwSequencePlayer::takeLog() {
	Common::Array<Common::String> out;
	out.swap(_log);
	return out;
}

void MmfwSequencePlayer::log(const Common::String &line) {
	const Common::String text = Common::String::format("sequence %s step %u: %s", _name.c_str(), _step, line.c_str());
	debugC(1, kDebugScript, "%s", text.c_str());
	_log.push_back(text);
}

int32 MmfwSequencePlayer::valueAfter(uint step, uint16 op) const {
	// 0x401BA0 reads the next step by its tag.
	if (step + 1 < _steps.size() && _steps[step + 1].tag == op)
		return _steps[step + 1].value;
	warning("MMFW: sequence %s, step %u: op %u isn't followed by op %u", _name.c_str(), step, _steps[step].tag, op);
	return -1;
}

void MmfwSequencePlayer::lineEnded() {
	if (_talking > 0)
		_talking--;
}

void MmfwSequencePlayer::skip(MmfwSequenceHost &host, uint32 now) {
	if (!isRunning())
		return;
	const Common::String wait = getWait();
	log(Common::String::format("Escape during the %s: the rest runs silently", wait.empty() ? "steps" : wait.c_str()));
	// In the game's order. A line is cut off only while the sequence waits
	// for the talking: one that runs on under a delay or a film isn't.
	if (_waitTalk)
		host.cutLines(now);
	if (_waitFilm)
		host.stopFilm();
	if (_waitAnim)
		host.stopAnimation();
	_waitTalk = _delaying = _waitFilm = _waitAnim = false;
	_talking = 0;
	_silent = true; // +0x4A
	run(host, now);
}

void MmfwSequencePlayer::run(MmfwSequenceHost &host, uint32 now) {
	if (_object < 0 || _done)
		return;
	if (_delaying) {
		if (now < _delayUntil)
			return;
		_delaying = false;
	}
	if (_waitFilm) {
		if (host.isFilmPlaying())
			return;
		_waitFilm = false; // 0x440370
	}
	if (_waitAnim) {
		if (host.isAnimationPlaying())
			return;
		_waitAnim = false;
	}
	if (_waitTalk) {
		if (_talking > 0)
			return;
		_waitTalk = false;
	}
	MmfwGameState &state = host.getGameState();
	while (_step < _steps.size()) {
		const uint16 op = _steps[_step].tag;
		const int32 v = _steps[_step].value;
		const bool skipped = _silent && (op == 0 || op == 2 || op == 4 || op == 5 || op == 33 || op == 34);
		if (skipped) {
			log(Common::String::format("op %u (%s) skipped, silent", op, getOpName(op)));
			_step++;
			continue;
		}
		switch (op) {
		case 0: {
			MmfwScripts::Resource sound;
			sound.value = (uint32)valueAfter(_step, 1);
			_talking++;
			log(Common::String::format("op 0, avatar %d says 0x%08x", v, sound.value));
			if (!host.say(v, sound, now))
				_talking--;
			_step += 2;
			break;
		}
		case 2: {
			const int32 label = valueAfter(_step, 3);
			log(Common::String::format("op 2, avatar %d plays label %d", v, label));
			host.playLabel(v, label, now);
			// The search (0x406C00) then runs past the last step, and the
			// animation ends, as in the game (WP-169).
			if (!host.hasAvatarLabel(v, label))
				warning("MMFW: sequence %s, step %u: op 2 sends avatar %d to label %d, which its animation hasn't; the animation ends", _name.c_str(), _step, v,
				        label);
			_step += 2;
			break;
		}
		case 4: {
			MmfwScripts::Resource film;
			film.value = (uint32)v;
			log(Common::String::format("op 4, film 0x%08x", film.value));
			_step++;
			if (host.playFilm(film, now)) {
				_waitFilm = true; // 0x440F30
				return;
			}
			break;
		}
		case 5: {
			const int object = _scripts->resolveObject(v);
			log(Common::String::format("op 5, animation %d %s", object, object >= 0 ? _scripts->getObject(object).name.c_str() : "none"));
			_step++;
			if (host.playAnimation(object, now)) {
				_waitAnim = true;
				return;
			}
			break;
		}
		case 6: {
			// 0x440740 (WP-168): the room's animation object by ID (0x437D20)
			// to the next step's label, op 3 (0x4064C0); the op 3 is passed,
			// and nothing waits. The game calls through the 0 an ID the room
			// hasn't returns (undefined); here it warns and does nothing.
			const int32 label = valueAfter(_step, 3);
			if (host.playObjectLabel(v, label)) {
				log(Common::String::format("op 6, animation object %d plays label %d", v, label));
			} else {
				log(Common::String::format("op 6, animation object %d plays label %d: the room has no animation object with it, nothing", v, label));
				warning("MMFW: sequence %s, step %u: op 6 names animation object %d, which the room hasn't; nothing played", _name.c_str(), _step, v);
			}
			_step += 2;
			break;
		}
		case 7:
		case 8:
			// An item the toolbar's data hasn't (WP-169): the game takes any
			// number, then reads its picture past the toolbar's list
			// (0x443E50, undefined). No sequence on hand does; here it warns
			// and does nothing.
			if (!host.hasItemData(v)) {
				log(Common::String::format("op %u, item %d: the toolbar's data hasn't it, nothing", op, v));
				warning("MMFW: sequence %s, step %u: op %u names item %d, which the toolbar's data hasn't; nothing %s", _name.c_str(), _step, op, v,
				        op == 7 ? "given" : "taken");
				_step++;
				break;
			}
			// 0x401EC0, the room's vtable +0x38 (WP-158); 0x4020C0, its +0x3C
			// (WP-159).
			if (op == 7)
				log(Common::String::format("op 7, item %d: %s", v, host.giveItem(v).c_str()));
			else
				log(Common::String::format("op 8, item %d: %s", v, host.takeItem(v).c_str()));
			_step++;
			break;
		case 9:
			// The application's +0x6C (WP-160): the steps after it run on
			// until one waits, and the room then leaves.
			log(Common::String::format("op 9, to scene %d", v));
			host.leaveFor(v);
			_step++;
			break;
		case 11: {
			// 0x438230: the game state's +0x10, 0x401A60 (WP-160).
			const int flag = MmfwMystery::giveNextClue(state);
			if (flag >= 0)
				log(Common::String::format("op 11, the next clue: flag %d, then flag %d", flag, MmfwMystery::kFlagNewClue));
			else
				log(Common::String::format("op 11, the next clue: all six are in, so flag %d only", MmfwMystery::kFlagNewClue));
			_step++;
			break;
		}
		case 10:
			// 0x402270, the room's vtable +0x44 (WP-159).
			log("op 10, the toolbar: " + host.showSnackBox());
			_step++;
			break;
		case 12:
			// 0x402140, the room's vtable +0x40 (WP-159).
			log("op 12, the Diary: " + host.showDiary());
			_step++;
			break;
		case 13:
		case 14: {
			// 0x437F30, silently too: the startup pool's sequences hide what
			// an earlier visit took.
			const bool found = host.showObject(v, op == 13);
			log(Common::String::format("op %u, %s ID %d%s", op, getOpName(op), v, found ? "" : ": the room has no picture or animation with it"));
			if (!found)
				warning("MMFW: sequence %s, step %u: op %u names ID %d, which the room has no still picture or animation of; nothing %s", _name.c_str(),
				        _step, op, v, op == 13 ? "shown" : "hidden");
			_step++;
			break;
		}
		case 15:
		case 16:
			log(Common::String::format("op %u, %s", op, getOpName(op)));
			host.setMusic(op == 15);
			_step++;
			break;
		case 17:
			// 0x438320: the ID added to the room's idle list (WP-167), checked
			// or not: an ID the room's sets haven't would play nothing.
			if (host.addIdleSequence(v)) {
				log(Common::String::format("op 17, idle sequence %d added", v));
			} else {
				log(Common::String::format("op 17, idle sequence %d added, though the room's sets haven't it", v));
				warning("MMFW: sequence %s, step %u: op 17 adds idle sequence %d, which the room's sets haven't", _name.c_str(), _step, v);
			}
			_step++;
			break;
		case 18:
			// 0x438420: the first equal ID taken out. With none the game copies
			// from index -1 (undefined); no sequence on hand has op 18, so here
			// it warns and does nothing.
			if (host.removeIdleSequence(v)) {
				log(Common::String::format("op 18, idle sequence %d taken out", v));
			} else {
				log(Common::String::format("op 18, idle sequence %d isn't in the list: nothing", v));
				warning("MMFW: sequence %s, step %u: op 18 takes out idle sequence %d, which the room's list hasn't; nothing done", _name.c_str(), _step, v);
			}
			_step++;
			break;
		case 19:
			// 0x438490: the count to 0.
			host.clearIdleSequences();
			log("op 19, the idle sequences emptied");
			_step++;
			break;
		case 29: {
			const int32 value = valueAfter(_step, 30);
			log(Common::String::format("op 29, slot %d = %d", v, value));
			if (v >= 0 && (uint)v < MmfwGameState::kSlots)
				state.slots[v] = (uint32)value;
			else
				warning("MMFW: sequence %s, step %u: slot %d is past the game state's %u", _name.c_str(), _step, v, MmfwGameState::kSlots);
			_step += 2;
			break;
		}
		case 31: {
			const int32 value = valueAfter(_step, 32);
			log(Common::String::format("op 31, flag %d = %d", v, value));
			if (v >= 0 && (uint)v < MmfwGameState::kFlags)
				state.flags[v] = (byte)value;
			else
				warning("MMFW: sequence %s, step %u: flag %d is past the game state's %u", _name.c_str(), _step, v, MmfwGameState::kFlags);
			_step += 2;
			break;
		}
		case 33:
			_step++;
			if (_talking > 0) {
				log(Common::String::format("op 33, waits for %d line%s", _talking, _talking == 1 ? "" : "s"));
				_waitTalk = true;
				return;
			}
			log("op 33, nothing to wait for");
			break;
		case 34:
			_step++;
			if (v != 0) {
				log(Common::String::format("op 34, waits %d ms", v));
				_delaying = true;
				_delayUntil = now + (uint32)v;
				return;
			}
			break;
		case 1:
		case 3:
		case 30:
		case 32:
		case 20:
		case 22:
			// The switch's default: the step is passed over.
			log(Common::String::format("op %u passed over", op));
			_step++;
			break;
		default:
			if (op > 34) {
				warning("MMFW: sequence %s, step %u: op %u isn't one the player has; skipped", _name.c_str(), _step, op);
			} else {
				warning("MMFW: sequence %s, step %u: op %u (%s) isn't built; skipped", _name.c_str(), _step, op, getOpName(op));
			}
			log(Common::String::format("op %u (%s) skipped", op, getOpName(op)));
			_step++;
			break;
		}
	}
	_done = true;
	log(Common::String::format("ended, %u steps", _steps.size()));
}

} // End of namespace Terraglyph
