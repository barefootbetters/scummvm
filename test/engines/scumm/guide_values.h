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

#include <cxxtest/TestSuite.h>

#include "engines/scumm/guide_values.h"

class ScummGuideValuesTestSuite : public CxxTest::TestSuite {
	int32 _vars[3];
	byte _bits[2];
	byte _owners[3];
	byte _states[3];
	uint32 _classes[3];

	Scumm::GuideValues makeValues() {
		_vars[0] = 7;
		_vars[1] = -5;
		_vars[2] = 100000;
		_bits[0] = 0x81;
		_bits[1] = 0x02;
		_owners[0] = 0;
		_owners[1] = 1;
		_owners[2] = 15;
		_states[0] = 0;
		_states[1] = 2;
		_states[2] = 255;
		_classes[0] = 0;
		_classes[1] = 0x20;
		_classes[2] = 0x80000001;

		Scumm::GuideValues values;
		values.vars = _vars;
		values.numVars = 3;
		values.bits = _bits;
		values.numBits = 16;
		values.owners = _owners;
		values.states = _states;
		values.classes = _classes;
		values.numObjects = 3;
		values.player = 1;
		return values;
	}

	static int get(const Scumm::GuideValues &values, const char *name) {
		int value = -999;
		TS_ASSERT(values.read(name, value));
		return value;
	}

public:
	void test_each_kind() {
		const Scumm::GuideValues values = makeValues();
		TS_ASSERT_EQUALS(get(values, "var:0"), 7);
		TS_ASSERT_EQUALS(get(values, "var:1"), -5);
		TS_ASSERT_EQUALS(get(values, "var:2"), 100000);
		TS_ASSERT_EQUALS(get(values, "bit:0"), 1);
		TS_ASSERT_EQUALS(get(values, "bit:1"), 0);
		TS_ASSERT_EQUALS(get(values, "bit:7"), 1);
		TS_ASSERT_EQUALS(get(values, "bit:9"), 1);
		TS_ASSERT_EQUALS(get(values, "bit:15"), 0);
		TS_ASSERT_EQUALS(get(values, "held:0"), 0);
		TS_ASSERT_EQUALS(get(values, "held:1"), 1);
		TS_ASSERT_EQUALS(get(values, "held:2"), 0);
		TS_ASSERT_EQUALS(get(values, "state:1"), 2);
		TS_ASSERT_EQUALS(get(values, "state:2"), 255);
		TS_ASSERT_EQUALS(get(values, "class6:0"), 0);
		TS_ASSERT_EQUALS(get(values, "class6:1"), 1);
		TS_ASSERT_EQUALS(get(values, "class5:1"), 0);
		TS_ASSERT_EQUALS(get(values, "class1:2"), 1);
		TS_ASSERT_EQUALS(get(values, "class32:2"), 1);
	}

	void test_reading_changes_nothing() {
		const Scumm::GuideValues values = makeValues();
		get(values, "var:1");
		get(values, "bit:1");
		TS_ASSERT_EQUALS(_vars[1], -5);
		TS_ASSERT_EQUALS(_bits[0], 0x81);
	}

	void test_bad_names_are_refused() {
		const Scumm::GuideValues values = makeValues();
		static const char *const kBad[] = {
			"", ":", "var", "var:", ":1", "var:3", "var:-1", "var:99999", "var:4294967296", "var:1x", "var: 1", "var:0x1",
			"bit:16", "bit:2147483648", "held:3", "state:3", "Var:1", "local:1", "var:1:1",
			"class6:3", "class:1", "class0:1", "class33:1", "class006:1", "class-1:1", "class6x:1"
		};
		for (uint i = 0; i < ARRAYSIZE(kBad); i++) {
			int value = 42;
			TSM_ASSERT(kBad[i], !values.read(kBad[i], value));
			TS_ASSERT_EQUALS(value, 42);
		}
	}

	void test_before_the_game_is_there() {
		const Scumm::GuideValues values;
		int value = 42;
		TS_ASSERT(!values.read("var:0", value));
		TS_ASSERT(!values.read("bit:0", value));
		TS_ASSERT(!values.read("held:0", value));
		TS_ASSERT(!values.read("state:0", value));
		TS_ASSERT(!values.read("class6:0", value));
		TS_ASSERT_EQUALS(value, 42);
	}
};
