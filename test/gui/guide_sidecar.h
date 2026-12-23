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

#include "gui/guide_sidecar.h"

// Nothing here is real game data
static const char *const kPlaceholderSidecar =
	"{ \"format\": 1, \"game\": \"PLACEHOLDER\","
	" \"match\": { \"engine\": \"PLACEHOLDER\", \"gameid\": \"PLACEHOLDER\", \"file\": \"PLACEHOLDER.ini\", \"size\": 0, \"md5\": \"PLACEHOLDER\" },"
	" \"theme\": \"default\","
	" \"rooms\": [ { \"id\": \"ROOM_A\", \"name\": \"PLACEHOLDER A\" }, { \"id\": \"ROOM_B\", \"name\": \"PLACEHOLDER \\u00e9\" } ],"
	" \"tips\": [ { \"id\": \"tip-1\", \"room\": \"ROOM_A\", \"showWhen\": [ { \"flag\": \"FLAG\", \"equals\": 0 } ], \"steps\": [ \"nudge\", \"clue\", \"answer\" ] } ],"
	" \"map\": { \"size\": [400, 300], \"areas\": [ { \"room\": \"ROOM_A\", \"shape\": [[0, 0], [400, 0], [400, 300]], \"unlockedWhen\": [ { \"flag\": \"FLAG\", \"equals\": 1 } ] } ] },"
	" \"findIt\": [ { \"id\": \"object-1\", \"room\": \"ROOM_B\", \"label\": \"PLACEHOLDER\", \"area\": [0, 0, 10, 10] } ],"
	" \"findItGameWide\": [ { \"id\": \"object-2\", \"label\": \"PLACEHOLDER\", \"foundWhen\": [ { \"flag\": \"FLAG\", \"equals\": 2 } ] },"
	" { \"id\": \"object-3\", \"label\": \"PLACEHOLDER\", \"room\": \"ROOM_B\", \"area\": [20, 20, 30, 30] } ],"
	" \"facts\": [ { \"id\": \"fact-1\", \"room\": \"ROOM_A\", \"text\": \"PLACEHOLDER\" } ],"
	" \"screen\": [320, 200], \"speedPlay\": { \"targetMinutes\": 45 },"
	" \"badges\": [ { \"id\": \"badge-2\", \"rule\": \"beat-time\", \"name\": \"PLACEHOLDER\" }, { \"id\": \"badge-1\", \"rule\": \"all-rooms\", \"name\": \"PLACEHOLDER\" } ] }";

class GuideSidecarTestSuite : public CxxTest::TestSuite {
	// Swaps one part of the good file for another and expects the reason
	void expectBad(const char *from, const char *to, const char *reason) {
		Common::String json(kPlaceholderSidecar);
		const size_t at = json.find(from);
		TS_ASSERT_DIFFERS(at, Common::String::npos);
		if (at == Common::String::npos)
			return;
		json.replace(at, strlen(from), to);

		GUI::GuideSidecar sidecar;
		Common::String error;
		TS_ASSERT(!sidecar.parse(json, error));
		TSM_ASSERT(error.c_str(), error.contains(reason));
		// None of a bad file may be used
		TS_ASSERT(sidecar.rooms.empty() && sidecar.tips.empty() && sidecar.engine.empty());
	}

public:
	void test_good_file() {
		GUI::GuideSidecar sidecar;
		Common::String error;
		TS_ASSERT(sidecar.parse(kPlaceholderSidecar, error));
		TS_ASSERT_EQUALS(error, "");
		TS_ASSERT_EQUALS(sidecar.engine, "PLACEHOLDER");
		TS_ASSERT_EQUALS(sidecar.rooms.size(), 2u);
		TS_ASSERT_EQUALS(sidecar.getRoomName("ROOM_B")[12], 0xe9u);
		TS_ASSERT(sidecar.getRoomName("ROOM_C").empty());
		TS_ASSERT_EQUALS(sidecar.tips[0].steps.size(), 3u);
		TS_ASSERT_EQUALS(sidecar.tips[0].showWhen[0].flag, "FLAG");
		TS_ASSERT_EQUALS(sidecar.mapAreas[0].shape.size(), 3u);
		TS_ASSERT_EQUALS(sidecar.mapAreas[0].unlockedWhen[0].equals, 1);
		TS_ASSERT_EQUALS(sidecar.findIt[0].area.right, 10);
		TS_ASSERT_EQUALS(sidecar.findItGameWide.size(), 2u);
		TS_ASSERT_EQUALS(sidecar.findItGameWide[0].foundWhen[0].equals, 2);
		TS_ASSERT_EQUALS(sidecar.getObjectCount(), 3u);
		TS_ASSERT_EQUALS(sidecar.getObject(2).id, "object-3");
		TS_ASSERT_EQUALS(sidecar.screen.y, 200);
		TS_ASSERT_EQUALS(sidecar.targetTime, 45u * 60000);
		TS_ASSERT(!sidecar.isEmpty());
		TS_ASSERT_EQUALS(sidecar.facts.size(), 1u);
		TS_ASSERT_EQUALS(sidecar.badges[1].rule, GUI::GuideBadge::kAllRooms);
	}

	void test_sections_may_be_left_out() {
		GUI::GuideSidecar sidecar;
		Common::String error;
		TS_ASSERT(sidecar.parse("{ \"format\": 1, \"game\": \"x\", \"match\": { \"engine\": \"x\", \"gameid\": \"x\", \"file\": \"x\", \"size\": 1, \"md5\": \"x\" } }", error));
		TS_ASSERT_EQUALS(sidecar.theme, "default");
		TS_ASSERT(sidecar.isEmpty());
		TS_ASSERT(!sidecar.speedPlay);
	}

	void test_bad_files() {
		expectBad("\"format\": 1", "\"format\": 2", "format");
		expectBad("\"format\": 1", "\"format\": \"1\"", "format");
		expectBad("\"engine\": \"PLACEHOLDER\", ", "", "match.engine");
		expectBad("\"size\": 0", "\"size\": -1", "match.size");
		expectBad("\"theme\": \"default\"", "\"theme\": \"../x\"", "theme");
		expectBad("\"id\": \"ROOM_B\"", "\"id\": \"ROOM_A\"", "rooms[1].id");
		expectBad("\"id\": \"object-2\"", "\"id\": \"object-1\"", "findItGameWide[0].id");
		expectBad("\"id\": \"tip-1\", \"room\": \"ROOM_A\"", "\"id\": \"tip-1\", \"room\": \"ROOM_C\"", "tips[0].room");
		expectBad("\"id\": \"fact-1\", \"room\": \"ROOM_A\"", "\"id\": \"fact-1\", \"room\": \"ROOM_C\"", "facts[0].room");
		expectBad("[ \"nudge\", \"clue\", \"answer\" ]", "[]", "tips[0].steps");
		expectBad("[ \"nudge\", \"clue\", \"answer\" ]", "[ 1 ]", "tips[0].steps");
		expectBad("\"equals\": 0", "\"equals\": \"0\"", "showWhen[0].equals");
		expectBad("[400, 0]", "[401, 0]", "map.areas[0].shape");
		expectBad("[[0, 0], [400, 0], [400, 300]]", "[[0, 0], [400, 0]]", "map.areas[0].shape");
		expectBad("[0, 0, 10, 10]", "[0, 0, 0, 10]", "findIt[0].area");
		expectBad("[0, 0, 10, 10]", "[0, 0, 10]", "findIt[0].area");
		expectBad(", \"foundWhen\": [ { \"flag\": \"FLAG\", \"equals\": 2 } ]", "", "findItGameWide[0].room");
		expectBad("\"foundWhen\": [", "\"room\": \"ROOM_A\", \"foundWhen\": [", "findItGameWide[0].foundWhen");
		expectBad("\"label\": \"PLACEHOLDER\", \"room\": \"ROOM_B\"", "\"label\": \"PLACEHOLDER\", \"room\": \"ROOM_C\"", "findItGameWide[1].room");
		expectBad("[320, 200]", "[320, 0]", "screen");
		expectBad("\"targetMinutes\": 45", "\"targetMinutes\": 0", "speedPlay.targetMinutes");
		expectBad("\"targetMinutes\": 45", "", "badges[0].rule");
		expectBad("\"all-rooms\"", "\"all-room\"", "badges[1].rule");
		expectBad("\"facts\": [", "\"facts\": {} , \"x\": [", "facts");
	}

	void test_not_json() {
		GUI::GuideSidecar sidecar;
		Common::String error;
		TS_ASSERT(!sidecar.parse("", error));
		TS_ASSERT(!sidecar.parse("hello", error));
		TS_ASSERT(!sidecar.parse("[]", error));
		TS_ASSERT(!sidecar.parse(Common::String("{\0}", 3), error));

		Common::String deep;
		for (int i = 0; i < 100000; i++)
			deep += '[';
		TS_ASSERT(!sidecar.parse(deep, error));
		TS_ASSERT(error.contains("deep"));

		Common::String big;
		for (uint i = 0; i <= GUI::GuideSidecar::kMaxSize; i++)
			big += ' ';
		TS_ASSERT(!sidecar.parse(big, error));
		TS_ASSERT(error.contains("big"));
	}

	void test_cut_short_anywhere() {
		const Common::String json(kPlaceholderSidecar);
		GUI::GuideSidecar sidecar;
		Common::String error;
		for (uint i = 0; i < json.size(); i++) {
			TS_ASSERT(!sidecar.parse(json.substr(0, i), error));
			TS_ASSERT(!error.empty());
		}
	}

	void test_one_character_changed_anywhere() {
		// Whether a file is still good doesn't matter here, only that no
		// file crashes the reader
		const Common::String json(kPlaceholderSidecar);
		const char *const changes = "{}[]\",:\\0 \xff";
		GUI::GuideSidecar sidecar;
		Common::String error;
		for (uint i = 0; i < json.size(); i++) {
			for (const char *c = changes; *c; c++) {
				Common::String changed(json);
				changed.setChar(*c, i);
				const bool good = sidecar.parse(changed, error);
				TS_ASSERT_EQUALS(good, error.empty());
			}
		}
	}

	void test_theme() {
		GUI::GuideTheme theme;
		Common::String error;
		TS_ASSERT(theme.parse("{ \"format\": 1, \"panel\": \"#102030\", \"header\": \"art.png\" }", error));
		TS_ASSERT_EQUALS(theme.panel.g, 0x20);
		TS_ASSERT_EQUALS(theme.header, "art.png");

		TS_ASSERT(!theme.parse("{ \"format\": 1, \"panel\": \"purple\" }", error));
		TS_ASSERT(!theme.parse("{ \"format\": 1, \"panel\": \"#808080\", \"text\": \"#909090\" }", error));
		TS_ASSERT(error.contains("read"));
		TS_ASSERT(!theme.parse("{ \"format\": 1, \"header\": \"../art.png\" }", error));
		// A bad theme leaves the one before it alone
		TS_ASSERT_EQUALS(theme.panel.g, 0x20);
	}

	void test_default_theme_is_readable() {
		// A file with no colors is checked with the defaults
		GUI::GuideTheme theme;
		Common::String error;
		TS_ASSERT(theme.parse("{ \"format\": 1 }", error));
		TS_ASSERT_EQUALS(error, "");
	}

	void test_names() {
		TS_ASSERT(GUI::isPlainGuideName("terraglyph-game_1"));
		TS_ASSERT(!GUI::isPlainGuideName(""));
		TS_ASSERT(!GUI::isPlainGuideName("a/b"));
		TS_ASSERT(!GUI::isPlainGuideName("a.b"));
	}
};
