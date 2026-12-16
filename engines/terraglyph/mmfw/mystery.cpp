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
#include "common/endian.h"
#include "common/textconsole.h"

#include "terraglyph/formats/mmfw_archive.h"
#include "terraglyph/mmfw/mystery.h"
#include "terraglyph/mmfw/script.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

int32 MmfwGenerator::step(int32 y) {
	// 0x42B800's step: 16807 y - (y / 127773)(2^31 - 1) in 32 bits, which is
	// Schrage's 16807 (y mod 127773) - 2836 (y / 127773).
	y = 16807 * (y % 127773) - 2836 * (y / 127773);
	return y < 0 ? y + 0x7FFFFFFF : y;
}

MmfwGenerator::MmfwGenerator(int32 seed) {
	if (seed < 0)
		seed += 0x7FFFFFFF;
	if (seed == 0)
		seed = 1;
	_y = seed;
	for (uint k = 0; k < 8; k++)
		_y = step(_y);
	// 33 steps stored from +0x84 down to +4; then +0x84 takes +4's.
	_y = step(_y);
	for (int k = 31; k >= 0; k--) {
		_y = step(_y);
		_table[k] = _y;
	}
	_out = _table[0];
}

int32 MmfwGenerator::draw(int32 lo, int32 hi) {
	const int j = _out >> 26;
	_out = _table[j];
	_y = step(_y);
	_table[j] = _y;
	if (hi - lo == 0x7FFFFFFF)
		return _out + lo;
	return _out % (hi - lo + 1) + lo;
}

int32 MmfwSeeds::next() {
	const int32 s = (int32)_source.getRandomNumberRng(1, 0x7FFFFFFE);
	_used.push_back(s);
	return s;
}

int32 MmfwDeck::draw() {
	if (_size == 0)
		return -1;
	if (_started && ++_next < _size) {
		_last = _cards[_next];
		return _last;
	}
	if (!_started) {
		_cards.resize(_size);
		for (uint k = 0; k < _size; k++)
			_cards[k] = k;
	}
	MmfwGenerator g(_seeds.next());
	for (uint k = 0; k < _size; k++)
		SWAP(_cards[k], _cards[g.draw(0, _size - 1)]);
	if (_started && _cards[0] == _last)
		SWAP(_cards[0], _cards[_size - 1]);
	_next = 0;
	_started = true;
	_last = _cards[0];
	return _last;
}

const char *const MmfwMystery::kLevelNames[kLevels] = { "Spooky", "Spookier", "Spooktacular" };
const char *const MmfwMystery::kSuspectNames[kSuspects] = { "Helmut", "Starry", "Ishmael", "Joseph", "Turnbuckles" };
const char *const MmfwMystery::kCulpritKeys[kSuspects] = { "SUSPECT_HELMUT", "SUSPECT_STARRY", "SUSPECT_ISHMAEL", "SUSPECT_JOSEPH",
                                                            "SUSPECT_TURNBUCKLES" };

bool MmfwMystery::isAllowed(int32 rule, int level) {
	return rule == 0 || (rule == 1 ? level == 0 : level != 0);
}

Common::Array<MmfwClue> MmfwMystery::loadClues(const MmfwScripts &sc, Common::String &summary) {
	Common::Array<MmfwClue> clues;
	const Common::String &fn = sc.getArchive().getFileName();
	const int root = sc.getRoot();
	int list = -1;
	if (root >= 0 && sc.getTypeName(sc.getObject(root).type) == "MummyApplication")
		list = sc.resolveObject((int32)READ_LE_UINT32(sc.getRecord(root, 0) + MmfwScripts::kApplicationClues));
	Common::Array<int> objects;
	if (list < 0 || !sc.getObjectList(list, "ClueList", objects)) {
		warning("MMFW %s: the application has no ClueList, so the mystery has no clues", fn.c_str());
		summary = "no clues";
		return clues;
	}
	for (uint r = 0; r < objects.size(); r++) {
		MmfwScripts::ClueInformation c;
		if (objects[r] < 0 || !sc.getClueInformation(objects[r], c)) {
			const Common::String what = objects[r] < 0 ? Common::String("none")
			                                           : Common::String::format("object %d %s, a %s", objects[r], sc.getObject(objects[r]).name.c_str(),
			                                                                    sc.getTypeName(sc.getObject(objects[r]).type).c_str());
			warning("MMFW %s: %s's clue %u, %s, isn't a ClueInformation; it is left out", fn.c_str(), sc.getObject(list).name.c_str(), r, what.c_str());
			continue;
		}
		MmfwClue clue;
		clue.object = objects[r];
		clue.id = c.id;
		clue.suspect = c.suspect;
		clue.rule = c.rule;
		clues.push_back(clue);
	}
	summary = Common::String::format("%u of %u clues from %s", clues.size(), objects.size(), sc.getObject(list).name.c_str());
	return clues;
}

MmfwMystery::Result MmfwMystery::draw(const Common::Array<MmfwClue> &clues, int level, const Common::String &culpritKey, MmfwSeeds &seeds,
                                      uint32 *slots) {
	Result r;
	r.level = level;

	// 1. The suspects left out of the level, in slots 16 and 17 (5 is none).
	int32 a = 5, b = 5;
	if (level == 0) {
		a = 3;
		b = 4;
	} else if (level == 1) {
		a = 4;
	}
	slots[16] = a;
	slots[17] = b;

	// 2. Slot 15: a deck of four, drawn again if it is one left out, and once more.
	MmfwDeck d15(4, seeds);
	int32 s15 = d15.draw();
	if (s15 == a || s15 == b) {
		s15 = d15.draw();
		if (s15 == a || s15 == b)
			s15 = d15.draw();
	}
	slots[15] = s15;

	// 3. The culprit: the setting if it names one of the five (0x445760
	// compares with case), else a draw of 0-4. The generator is seeded
	// either way.
	MmfwGenerator g(seeds.next());
	for (int k = 0; k < kSuspects && r.culprit < 0; k++) {
		if (culpritKey == kCulpritKeys[k]) {
			r.culprit = k;
			r.culpritSet = true;
		}
	}
	if (r.culprit < 0)
		r.culprit = g.draw(0, 4);
	slots[kSlotCulprit] = r.culprit;
	slots[8] = 5;

	// 4. The clues allowed at the level: the culprit's, and the others'; the
	// final clue whatever its rule.
	Common::Array<int32> mine, others;
	for (const MmfwClue &c : clues) {
		if (c.suspect == r.culprit) {
			if (isAllowed(c.rule, level))
				mine.push_back(c.id);
		} else if (c.suspect != kFinalSuspect) {
			if (isAllowed(c.rule, level))
				others.push_back(c.id);
		} else {
			r.finalClue = c.id;
		}
	}
	MmfwDeck dMine(mine.size(), seeds), dOthers(others.size(), seeds), dHerrings(5, seeds);

	// 5. The red herrings' places: one at Spooky, two at the others.
	if (level == 0) {
		r.herrings[0] = dHerrings.draw();
	} else if (level == 1 || level == 2) {
		r.herrings[0] = dHerrings.draw();
		r.herrings[1] = dHerrings.draw();
	}
	if (mine.empty() || (r.herrings[0] >= 0 && others.empty())) {
		r.fault = Common::String::format("%s clues allowed at %s, so a deck of none would be drawn from", mine.empty() ? "none of the culprit's" : "no other suspect's",
		                                 level >= 0 && level < kLevels ? kLevelNames[level] : "this level");
		r.seeds = seeds.getUsed();
		return r;
	}

	// 6. The five clues, each from its deck; then the final clue, which no slot holds.
	for (int k = 0; k < kClues; k++) {
		const bool herring = k == r.herrings[0] || k == r.herrings[1];
		slots[kSlotFirstClue + k] = herring ? others[dOthers.draw()] : mine[dMine.draw()];
	}

	// 7. The rest.
	slots[14] = 8;
	const uint32 t = level == 0 ? 2 : level == 1 ? 3 : 4;
	slots[18] = t;
	slots[20] = t;
	r.seeds = seeds.getUsed();
	return r;
}

Common::String MmfwMystery::describe(const Result &r, const uint32 *slots) {
	int h[2] = { r.herrings[0], r.herrings[1] };
	if (h[0] > h[1] && h[1] >= 0)
		SWAP(h[0], h[1]);
	Common::String herrings;
	for (int k = 0; k < 2; k++) {
		if (h[k] >= 0)
			herrings += Common::String::format("%s%d", herrings.empty() ? "" : " ", h[k]);
	}
	Common::String clues, rest, seeds;
	for (int k = 0; k < kClues; k++)
		clues += Common::String::format("%s%d", k ? " " : "", (int32)slots[kSlotFirstClue + k]);
	for (int k = 7; k <= 18; k++)
		rest += Common::String::format("%s%d", k > 7 ? " " : "", (int32)slots[k]);
	for (uint k = 0; k < r.seeds.size(); k++)
		seeds += Common::String::format("%s%d", k ? " " : "", r.seeds[k]);
	const bool known = r.level >= 0 && r.level < kLevels && r.culprit >= 0 && r.culprit < kSuspects;
	Common::String s = Common::String::format("mystery: level %d %s, culprit %d %s (%s), herrings at %s, clues %s, final %d; slots 7-18 %s, 20 %d; seeds %s",
	                                          r.level, known ? kLevelNames[r.level] : "?", r.culprit, known ? kSuspectNames[r.culprit] : "?",
	                                          r.culpritSet ? "set" : "drawn", herrings.c_str(), clues.c_str(), r.finalClue, rest.c_str(),
	                                          (int32)slots[20], seeds.c_str());
	if (!r.fault.empty())
		s += "; FAIL: " + r.fault;
	return s;
}

int MmfwMystery::giveNextClue(MmfwGameState &state) {
	int given = -1;
	for (int k = 0; k < kCluesFound && given < 0; k++) {
		if (!state.flags[kFlagFirstClue + k])
			given = kFlagFirstClue + k;
	}
	if (given >= 0)
		state.flags[given] = 1;
	state.flags[kFlagNewClue] = 1;
	return given;
}

} // End of namespace Terraglyph
