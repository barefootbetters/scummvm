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

// The check of Hotspot Magnet's navigation core (WP-106): every case of the
// plan's navigation examples, each also with the list reversed and as a
// repeat, then a property test of the reachability guarantee on random
// layouts from a fixed seed, and the time a press takes.

#include "common/debug.h"
#include "common/random.h"
#include "common/system.h"

#include "terraglyph/detection.h"
#include "terraglyph/hotspot_magnet/navigation.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

using HotspotMagnet::Direction;
using HotspotMagnet::kDirDown;
using HotspotMagnet::kDirLeft;
using HotspotMagnet::kDirRight;
using HotspotMagnet::kDirUp;

typedef Common::Array<Graphics::HotspotInfo> Targets;

struct Pt {
	int16 x, y;
};

// A navigation example: its points, a ... g in list order, and for each
// point the target selected by a press right, down, left and up, in that
// order, as the four letters of a row ("stay" is the row's own letter).
struct Layout {
	const char *name;
	const Pt *points;
	uint count;
	const char *rows;
};

// No selection: from the cursor, the targets selected by right, down, left
// and up.
struct CursorCase {
	const char *layout;
	Pt cursor;
	const char *row;
};

const Direction kOrder[4] = {kDirRight, kDirDown, kDirLeft, kDirUp};
const char *const kDirNames[4] = {"right", "down", "left", "up"};

const Pt kC1[] = {{100, 100}, {200, 200}, {300, 300}};
const Pt kC2[] = {{100, 240}, {250, 240}, {400, 240}, {550, 240}};
const Pt kC3[] = {{320, 80}, {320, 200}, {320, 320}, {320, 440}};
const Pt kC4[] = {{160, 160}, {320, 160}, {480, 160}, {160, 320}, {320, 320}, {480, 320}};
const Pt kC5[] = {{100, 100}, {140, 120}, {100, 160}, {600, 450}};
const Pt kC6[] = {{300, 200}, {310, 205}, {320, 200}, {305, 215}, {315, 215}};
const Pt kC7[] = {{40, 240}, {600, 240}};
const Pt kC8[] = {{0, 0}, {639, 0}, {0, 479}, {639, 479}, {320, 240}};
const Pt kC9[] = {{616, 444}, {549, 10}, {424, 129}, {306, 20}, {166, 366}};
const Pt kC10[] = {{320, 240}, {420, 190}, {420, 290}, {420, 340}, {330, 300}};
const Pt kC11[] = {{100, 240}, {110, 280}, {300, 240}};
const Pt kC12[] = {{320, 140}, {320, 220}, {320, 300}, {320, 380}, {560, 440}};
const Pt kC13[] = {{200, 200}, {450, 250}, {60, 440}, {140, 440}, {220, 440}, {300, 440}, {560, 440}};
const Pt kC14[] = {{320, 240}};

const Layout kLayouts[] = {
	{"C1", kC1, ARRAYSIZE(kC1), "bbaa" "ccaa" "ccbb"},
	{"C2", kC2, ARRAYSIZE(kC2), "baaa" "cbab" "dcbc" "ddcd"},
	{"C3", kC3, ARRAYSIZE(kC3), "abaa" "bcba" "cdcb" "dddc"},
	{"C4", kC4, ARRAYSIZE(kC4), "bdaa" "ceab" "cfbc" "edda" "fedb" "ffec"},
	{"C5", kC5, ARRAYSIZE(kC5), "bcaa" "dcaa" "bdca" "ddcb"},
	{"C6", kC6, ARRAYSIZE(kC6), "bdaa" "cdaa" "cebc" "edab" "cedb"},
	{"C7", kC7, ARRAYSIZE(kC7), "baaa" "bbab"},
	{"C8", kC8, ARRAYSIZE(kC8), "ecaa" "bdeb" "ecca" "ddeb" "ddcb"},
	{"C9", kC9, ARRAYSIZE(kC9), "daeb" "cadb" "eabd" "beab" "aacd"},
	{"C10", kC10, ARRAYSIZE(kC10), "beab" "bcab" "cdeb" "ddec" "cdaa"},
	{"C11", kC11, ARRAYSIZE(kC11), "cbaa" "cbaa" "cbac"},
	{"C12", kC12, ARRAYSIZE(kC12), "ebaa" "ecba" "edcb" "eedc" "eeda"},
	{"C13", kC13, ARRAYSIZE(kC13), "beda" "ggaa" "dcca" "edca" "feda" "gfea" "ggfb"},
	{"C14", kC14, ARRAYSIZE(kC14), "aaaa"},
};

// C9 by direction alone, before the fallback: right and left from each point.
const char *const kC9Geometric = "ae" "ad" "bd" "be" "ae";

const CursorCase kCursorCases[] = {
	{"C9", {400, 300}, "aaec"},
	{"C9", {0, 0}, "dedd"},
	{"C14", {10, 10}, "aaaa"},
	{"C15", {0, 0}, "aaaa"},
	{"C15", {639, 479}, "ffff"},
	{"C15", {320, 240}, "ceab"},
	{"C15", {320, 100}, "cbab"},
};

Targets makeTargets(const Pt *points, uint count) {
	Targets targets;
	for (uint i = 0; i < count; i++)
		targets.push_back(Graphics::HotspotInfo(Common::Point(points[i].x, points[i].y), Common::U32String()));
	return targets;
}

Targets reversed(const Targets &targets) {
	Targets out;
	for (uint i = targets.size(); i > 0; i--)
		out.push_back(targets[i - 1]);
	return out;
}

const Layout *findLayout(const char *name) {
	// C15 is C4's grid with no selection.
	if (!strcmp(name, "C15"))
		name = "C4";
	for (uint i = 0; i < ARRAYSIZE(kLayouts); i++) {
		if (!strcmp(kLayouts[i].name, name))
			return &kLayouts[i];
	}
	return nullptr;
}

char letter(int index) {
	return index < 0 ? '-' : (char)('a' + index);
}

struct Tally {
	uint checks;
	uint failures;
	Tally() : checks(0), failures(0) {}

	void expect(int got, int want, const char *layout, const char *from, const char *dir, const char *variant) {
		checks++;
		if (got == want)
			return;
		failures++;
		debugC(3, kDebugScript, "magnet core check FAIL: %s from %s %s%s: want %c, got %c", layout, from, dir, variant, letter(want),
		       letter(got));
	}
};

// Every table cell: as given, with the list reversed (the index n - 1 - i),
// and as a repeat.
void checkExamples(Tally &tally) {
	for (uint l = 0; l < ARRAYSIZE(kLayouts); l++) {
		const Layout &layout = kLayouts[l];
		const Targets targets = makeTargets(layout.points, layout.count);
		const Targets back = reversed(targets);
		const int n = layout.count;
		for (int i = 0; i < n; i++) {
			const char from[2] = {letter(i), 0};
			for (int d = 0; d < 4; d++) {
				const int want = layout.rows[i * 4 + d] - 'a';
				const Common::Point unused(0, 0);
				tally.expect(HotspotMagnet::navigate(targets, i, unused, kOrder[d], false), want, layout.name, from, kDirNames[d], "");
				tally.expect(n - 1 - HotspotMagnet::navigate(back, n - 1 - i, unused, kOrder[d], false), want, layout.name, from,
				             kDirNames[d], " (reversed)");
				tally.expect(HotspotMagnet::navigate(targets, i, unused, kOrder[d], true), want, layout.name, from, kDirNames[d],
				             " (repeat)");
			}
		}
	}

	for (uint c = 0; c < ARRAYSIZE(kCursorCases); c++) {
		const CursorCase &cursor = kCursorCases[c];
		const Layout *layout = findLayout(cursor.layout);
		if (!layout) {
			tally.expect(-1, 0, cursor.layout, "a cursor", "-", " (no such layout)");
			continue;
		}
		const Targets targets = makeTargets(layout->points, layout->count);
		const Targets back = reversed(targets);
		const int n = layout->count;
		const Common::Point at(cursor.cursor.x, cursor.cursor.y);
		const Common::String from = Common::String::format("cursor (%d, %d)", at.x, at.y);
		for (int d = 0; d < 4; d++) {
			const int want = cursor.row[d] - 'a';
			tally.expect(HotspotMagnet::navigate(targets, -1, at, kOrder[d], false), want, cursor.layout, from.c_str(), kDirNames[d], "");
			tally.expect(n - 1 - HotspotMagnet::navigate(back, -1, at, kOrder[d], false), want, cursor.layout, from.c_str(),
			             kDirNames[d], " (reversed)");
			tally.expect(HotspotMagnet::navigate(targets, -1, at, kOrder[d], true), want, cursor.layout, from.c_str(), kDirNames[d],
			             " (repeat)");
		}
	}

	// C9 by direction alone: right and left.
	const Layout *c9 = findLayout("C9");
	const Targets targets = makeTargets(c9->points, c9->count);
	for (uint i = 0; i < c9->count; i++) {
		const char from[2] = {letter(i), 0};
		for (int d = 0; d < 2; d++) {
			const Direction dir = d == 0 ? kDirRight : kDirLeft;
			const int choice = HotspotMagnet::geometricChoice(targets, targets[i].position, dir);
			tally.expect(choice >= 0 ? choice : (int)i, kC9Geometric[i * 2 + d] - 'a', "C9", from, kDirNames[d == 0 ? 0 : 2],
			             " (5.1 alone)");
		}
	}
}

void expectFlag(Tally &tally, bool got, bool want, const char *what) {
	tally.checks++;
	if (got == want)
		return;
	tally.failures++;
	debugC(3, kDebugScript, "magnet core check FAIL: %s: want %s, got %s", what, want ? "true" : "false", got ? "true" : "false");
}

// Only C9 needs the fallback; and C9 with its stranded target first, where
// every target is reached from the first and only the backward search finds
// the trap.
void checkConnectivity(Tally &tally) {
	for (uint l = 0; l < ARRAYSIZE(kLayouts); l++) {
		const Targets targets = makeTargets(kLayouts[l].points, kLayouts[l].count);
		const bool want = strcmp(kLayouts[l].name, "C9") != 0;
		const Common::String what = Common::String::format("%s isGeometricConnected", kLayouts[l].name);
		expectFlag(tally, HotspotMagnet::isGeometricConnected(targets), want, what.c_str());
	}
	const Pt c9[] = {kC9[2], kC9[0], kC9[1], kC9[3], kC9[4]};
	expectFlag(tally, HotspotMagnet::isGeometricConnected(makeTargets(c9, ARRAYSIZE(c9))), false,
	           "C9 with c first isGeometricConnected");
}

void expectOrder(Tally &tally, const Pt *points, uint count, const char *want, const char *what) {
	Common::Array<int> order;
	HotspotMagnet::readingOrder(makeTargets(points, count), order);
	Common::String got;
	for (uint i = 0; i < order.size(); i++)
		got += letter(order[i]);
	tally.checks++;
	if (got == want)
		return;
	tally.failures++;
	debugC(3, kDebugScript, "magnet core check FAIL: %s reading order: want %s, got %s", what, want, got.c_str());
}

// Cases for the rules the examples leave untested: the tie on major, and the
// reading order's rows.
void checkTargeted(Tally &tally) {
	// Right from a: b and c both score 100; c's major (6) is the smaller.
	const Pt tie[] = {{100, 100}, {110, 100}, {106, 104}};
	tally.expect(HotspotMagnet::navigate(makeTargets(tie, ARRAYSIZE(tie)), 0, Common::Point(0, 0), kDirRight, false), 2,
	             "the major tie", "a", "right", "");
	// A row ends at its first target's y + 32, exclusive.
	const Pt band[] = {{100, 0}, {50, 31}, {10, 32}};
	expectOrder(tally, band, ARRAYSIZE(band), "bac", "the band's edge");
	// The band is measured from the row's first target, not the previous one.
	const Pt chain[] = {{100, 0}, {50, 20}, {10, 40}};
	expectOrder(tally, chain, ARRAYSIZE(chain), "bac", "a chain");
	// Equal x in a row: the smaller y first.
	const Pt column[] = {{100, 10}, {100, 0}};
	expectOrder(tally, column, ARRAYSIZE(column), "ba", "equal x");
}

// A random layout of distinct points on a 640 x 480 screen. The two draws are
// separate statements, so every compiler takes them in the same order.
Targets randomLayout(Common::RandomSource &rng, uint count) {
	Targets targets;
	while (targets.size() < count) {
		const int16 x = rng.getRandomNumber(639);
		const int16 y = rng.getRandomNumber(479);
		const Common::Point p(x, y);
		bool taken = false;
		for (uint i = 0; i < targets.size() && !taken; i++)
			taken = targets[i].position == p;
		if (!taken)
			targets.push_back(Graphics::HotspotInfo(p, Common::U32String()));
	}
	return targets;
}

// Whether every target reaches every other through the press graph
// edges[i * 4 + d].
bool stronglyConnected(const Common::Array<int> &edges, uint n) {
	for (uint start = 0; start < n; start++) {
		Common::Array<bool> seen(n, false);
		Common::Array<int> stack;
		seen[start] = true;
		stack.push_back(start);
		uint count = 1;
		while (!stack.empty()) {
			const int u = stack.back();
			stack.pop_back();
			for (int d = 0; d < 4; d++) {
				const int v = edges[u * 4 + d];
				if (v >= 0 && (uint)v < n && !seen[v]) {
					seen[v] = true;
					stack.push_back(v);
					count++;
				}
			}
		}
		if (count != n)
			return false;
	}
	return true;
}

// The full checks of one layout. Returns false at the first problem, logged.
bool checkLayout(const Targets &targets, const char *what) {
	const uint n = targets.size();
	const bool connected = HotspotMagnet::isGeometricConnected(targets);
	const Targets back = reversed(targets);
	Common::Array<int> edges(n * 4, -1);
	const Common::Point unused(0, 0);
	for (uint i = 0; i < n; i++) {
		for (int d = 0; d < 4; d++) {
			const int got = HotspotMagnet::navigate(targets, i, unused, kOrder[d], false);
			edges[i * 4 + d] = got;
			const int mirrored = HotspotMagnet::navigate(back, n - 1 - i, unused, kOrder[d], false);
			if (got < 0 || (uint)got >= n || mirrored != (int)(n - 1 - got)) {
				debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): %c %s gives %c, reversed %d", what, n, letter(i),
				       kDirNames[d], letter(got), mirrored);
				return false;
			}
			// Up and down always by direction alone; left and right too
			// unless the fallback is in force.
			const bool fallback = !connected && (kOrder[d] == kDirLeft || kOrder[d] == kDirRight);
			if (!fallback) {
				const int choice = HotspotMagnet::geometricChoice(targets, targets[i].position, kOrder[d]);
				if (got != (choice >= 0 ? choice : (int)i)) {
					debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): %c %s gives %c, direction alone %c", what, n,
					       letter(i), kDirNames[d], letter(got), letter(choice));
					return false;
				}
			}
		}
	}
	if (!stronglyConnected(edges, n)) {
		debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): not every target reaches every other", what, n);
		return false;
	}
	if (!connected) {
		// The fallback: right is one cycle through every target, and left
		// steps it back.
		Common::Array<bool> seen(n, false);
		uint at = 0;
		for (uint step = 0; step < n; step++) {
			seen[at] = true;
			const int next = edges[at * 4 + 0];
			if (edges[next * 4 + 2] != (int)at) {
				debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): left from %u isn't the way back", what, n, (uint)next);
				return false;
			}
			at = next;
		}
		for (uint i = 0; i < n; i++) {
			if (!seen[i] || at != 0) {
				debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): right isn't one cycle through every target", what, n);
				return false;
			}
		}
	}
	// No selection: from every cursor position on a 40 px grid and the
	// screen's right and bottom edges, every press selects a target.
	for (int y = 0; y <= 480; y += 40) {
		for (int x = 0; x <= 640; x += 40) {
			const Common::Point cursor(MIN(x, 639), MIN(y, 479));
			for (int d = 0; d < 4; d++) {
				const int got = HotspotMagnet::navigate(targets, -1, cursor, kOrder[d], false);
				if (got < 0 || (uint)got >= n) {
					debugC(3, kDebugScript, "magnet core check FAIL: %s (%u targets): no selection at (%d, %d) %s gives %d", what, n,
					       cursor.x, cursor.y, kDirNames[d], got);
					return false;
				}
			}
		}
	}
	return true;
}

} // End of anonymous namespace

void TerraglyphEngine::checkMagnetCore() {
	Tally examples;
	checkExamples(examples);
	debugC(3, kDebugScript, "magnet core check examples: %u checks, %u failed", examples.checks, examples.failures);
	Tally connectivity;
	checkConnectivity(connectivity);
	debugC(3, kDebugScript, "magnet core check connectivity: %u checks, %u failed", connectivity.checks, connectivity.failures);
	Tally targeted;
	checkTargeted(targeted);
	debugC(3, kDebugScript, "magnet core check targeted: %u checks, %u failed", targeted.checks, targeted.failures);

	// The property test. Screen many large layouts by direction alone to find
	// the rare ones that need the fallback, then check those and a spread of
	// others in full.
	Common::RandomSource rng("terraglyph-magnet-check");
	const uint32 seed = 9106;
	rng.setSeed(seed);
	const uint32 start = g_system->getMillis();
	const uint screened = 20000;
	Common::Array<Targets> fallbacks;
	uint disagreements = 0;
	for (uint i = 0; i < screened; i++) {
		Targets targets = randomLayout(rng, 40 + rng.getRandomNumber(24));
		const bool connected = HotspotMagnet::isGeometricConnected(targets);
		// An independent answer: the direction-alone graph, searched from
		// every target.
		const uint n = targets.size();
		Common::Array<int> edges(n * 4);
		for (uint t = 0; t < n; t++) {
			for (int d = 0; d < 4; d++) {
				const int choice = HotspotMagnet::geometricChoice(targets, targets[t].position, kOrder[d]);
				edges[t * 4 + d] = choice >= 0 ? choice : (int)t;
			}
		}
		if (connected != stronglyConnected(edges, n)) {
			if (disagreements++ == 0)
				debugC(3, kDebugScript, "magnet core check FAIL: isGeometricConnected says %d for screened layout %u (%u targets)",
				       connected ? 1 : 0, i, n);
		}
		if (!connected)
			fallbacks.push_back(targets);
	}
	const uint others = 200;
	uint passed = 0;
	for (uint i = 0; i < fallbacks.size(); i++)
		passed += checkLayout(fallbacks[i], "a fallback layout") ? 1 : 0;
	for (uint i = 0; i < others; i++)
		passed += checkLayout(randomLayout(rng, 1 + rng.getRandomNumber(63)), "a random layout") ? 1 : 0;
	const Targets none;
	const bool empty = HotspotMagnet::navigate(none, -1, Common::Point(10, 10), kDirRight, false) == -1 &&
	                   HotspotMagnet::navigate(none, 0, Common::Point(10, 10), kDirLeft, false) == -1;
	if (!empty)
		debugC(3, kDebugScript, "magnet core check FAIL: an empty list doesn't give -1");
	debugC(3, kDebugScript,
	       "magnet core check property: seed %u; %u layouts of 40-64 screened, %u need the fallback, %u disagree with the "
	       "independent search; %u of %u layouts checked in full passed; empty list %s; %u ms",
	       seed, screened, fallbacks.size(), disagreements, passed, fallbacks.size() + others, empty ? "ok" : "FAIL",
	       g_system->getMillis() - start);

	// The time a press takes at 54 targets: every target and direction, with
	// a selection, repeated. The slowest single press is timed to the
	// millisecond, the clock's resolution.
	const Targets targets = randomLayout(rng, 54);
	const uint rounds = 10;
	const uint32 before = g_system->getMillis();
	uint32 slowest = 0;
	int sink = 0;
	for (uint r = 0; r < rounds; r++) {
		for (int i = 0; i < 54; i++) {
			for (int d = 0; d < 4; d++) {
				const uint32 at = g_system->getMillis();
				sink += HotspotMagnet::navigate(targets, i, Common::Point(0, 0), kOrder[d], false);
				slowest = MAX<uint32>(slowest, g_system->getMillis() - at);
			}
		}
	}
	const uint32 elapsed = g_system->getMillis() - before;
	const uint calls = rounds * 54 * 4;
	const uint micros = elapsed * 1000 / calls;
	debugC(3, kDebugScript, "magnet core check time: %u presses at 54 targets in %u ms, %u us a press, the slowest %u ms%s (sum %d)",
	       calls, elapsed, micros, slowest, slowest > 1 ? ", OVER 1 ms" : "", sink);
}

} // End of namespace Terraglyph
