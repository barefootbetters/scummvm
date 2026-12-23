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

// The check of Hotspot Magnet's input adapter (WP-162): each rule, as a
// script of starts, ends, ticks and resets at given times, with what each
// step must give.

#include "common/debug.h"

#include "terraglyph/detection.h"
#include "terraglyph/hotspot_magnet/input.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

using namespace HotspotMagnet;

// A step: s(tart) or e(nd) of an action, t(ick), r(eset), a (release all),
// c or m (set cursor or Magnet mode); then what it must give: - nothing,
// A activate, C enter cursor, M enter Magnet, or a direction U D L R for a
// press (lower case for a repeat).
struct Step {
	char op;
	Action action;
	uint32 time;
	char want;
};

struct Case {
	const char *name;
	uint32 debounce, ring, repeatDelay, repeatInterval;
	const Step *steps;
	uint count;
	Mode endMode;
};

const uint32 kDb = InputAdapter::kDebounceMillis;

const Step kShort[] = { { 's', kActOk, 0, '-' }, { 't', kActOk, 100, '-' }, { 'e', kActOk, 120, 'A' } };
const Step kUnder[] = { { 's', kActOk, 1000, '-' }, { 't', kActOk, 1599, '-' }, { 'e', kActOk, 1599, 'A' } };
const Step kOver[] = { { 's', kActOk, 1000, '-' }, { 't', kActOk, 1599, '-' }, { 't', kActOk, 1601, 'C' }, { 't', kActOk, 1700, '-' },
                       { 'e', kActOk, 1800, '-' }, { 's', kActOk, 2000, '-' }, { 't', kActOk, 2600, 'M' }, { 'e', kActOk, 2650, '-' } };
// The threshold passed with no tick to see it: still a long press.
const Step kNoTick[] = { { 's', kActOk, 0, '-' }, { 'e', kActOk, 700, 'C' }, { 's', kActOk, 800, '-' }, { 'e', kActOk, 850, 'A' } };
// Android's repeats: starts while held, 400 ms in and every 50 ms.
const Step kRepeatsShort[] = { { 's', kActOk, 0, '-' }, { 's', kActOk, 40, '-' }, { 'e', kActOk, 200, 'A' }, { 'e', kActOk, 210, '-' } };
const Step kRepeatsLong[] = { { 's', kActOk, 0, '-' }, { 's', kActOk, 400, '-' }, { 's', kActOk, 450, '-' }, { 's', kActOk, 500, '-' },
                              { 's', kActOk, 550, '-' }, { 't', kActOk, 600, 'C' }, { 's', kActOk, 650, '-' }, { 'e', kActOk, 700, '-' } };
const Step kRepeatsDir[] = { { 's', kActUp, 0, 'U' }, { 's', kActUp, 400, '-' }, { 's', kActUp, 450, '-' }, { 't', kActUp, 2000, '-' },
                             { 'e', kActUp, 2100, '-' } };
const Step kEndOnly[] = { { 'e', kActOk, 0, '-' }, { 'e', kActLeft, 10, '-' }, { 's', kActLeft, 20, 'L' }, { 'e', kActLeft, 30, '-' },
                          { 'e', kActLeft, 40, '-' }, { 's', kActOk, 50, '-' }, { 'e', kActOk, 60, 'A' }, { 'e', kActOk, 70, '-' } };
const Step kDebounce[] = { { 's', kActRight, 0, 'R' }, { 'e', kActRight, 100, '-' }, { 's', kActRight, 100 + kDb - 1, '-' },
                           { 'e', kActRight, 200, '-' }, { 's', kActRight, 300, 'R' }, { 'e', kActRight, 400, '-' },
                           { 's', kActRight, 400 + kDb + 1, 'R' }, { 'e', kActRight, 600, '-' },
                           // Each direction's own: another one right after is a press.
                           { 's', kActDown, 610, 'D' }, { 'e', kActDown, 620, '-' } };
const Step kReset[] = { { 's', kActOk, 0, '-' }, { 't', kActOk, 300, '-' }, { 'r', kActOk, 310, '-' }, { 't', kActOk, 700, '-' },
                        { 's', kActOk, 750, '-' }, { 'e', kActOk, 800, '-' }, { 's', kActOk, 900, '-' }, { 'e', kActOk, 950, 'A' },
                        // With nothing held a reset changes nothing.
                        { 'r', kActOk, 960, '-' }, { 's', kActOk, 970, '-' }, { 'e', kActOk, 980, 'A' } };
const Step kModeHeld[] = { { 's', kActOk, 0, '-' }, { 'c', kActOk, 300, '-' }, { 't', kActOk, 599, '-' }, { 't', kActOk, 650, 'M' },
                           { 'e', kActOk, 700, '-' } };
const Step kModeShort[] = { { 's', kActOk, 0, '-' }, { 'c', kActOk, 100, '-' }, { 'e', kActOk, 200, 'A' } };
const Step kReleaseAll[] = { { 's', kActOk, 0, '-' }, { 's', kActUp, 10, 'U' }, { 'a', kActOk, 20, '-' }, { 's', kActOk, 30, '-' },
                             { 'e', kActOk, 40, 'A' }, { 's', kActUp, 50, 'U' }, { 'e', kActUp, 60, '-' } };
// A ring window of 100 ms: an OK that soon after a direction does nothing,
// press, repeats and end.
const Step kRing[] = { { 's', kActLeft, 0, 'L' }, { 's', kActOk, 50, '-' }, { 'e', kActLeft, 60, '-' }, { 't', kActOk, 700, '-' },
                       { 'e', kActOk, 800, '-' }, { 's', kActOk, 900, '-' }, { 'e', kActOk, 950, 'A' } };
const Step kRingOff[] = { { 's', kActLeft, 0, 'L' }, { 's', kActOk, 1, '-' }, { 'e', kActOk, 2, 'A' } };
// The adapter's own repeats, which Phase 1 leaves off (delay 0).
const Step kOwnRepeats[] = { { 's', kActDown, 0, 'D' }, { 't', kActDown, 499, '-' }, { 't', kActDown, 500, 'd' }, { 't', kActDown, 600, '-' },
                             { 't', kActDown, 750, 'd' }, { 't', kActDown, 760, '-' }, { 'e', kActDown, 800, '-' }, { 't', kActDown, 1000, '-' } };
const Step kNoOwnRepeats[] = { { 's', kActDown, 0, 'D' }, { 't', kActDown, 500, '-' }, { 't', kActDown, 5000, '-' }, { 'e', kActDown, 5100, '-' } };

#define CASE(name, db, ring, rd, ri, steps, mode) { name, db, ring, rd, ri, steps, ARRAYSIZE(steps), mode }
const Case kCases[] = {
	CASE("short press", kDb, 0, 0, 0, kShort, kModeMagnet),
	CASE("hold just under 600 ms", kDb, 0, 0, 0, kUnder, kModeMagnet),
	CASE("hold just over 600 ms, both ways", kDb, 0, 0, 0, kOver, kModeMagnet),
	CASE("hold ended with no tick past 600 ms", kDb, 0, 0, 0, kNoTick, kModeCursor),
	CASE("starts while held, short", kDb, 0, 0, 0, kRepeatsShort, kModeMagnet),
	CASE("starts while held, long", kDb, 0, 0, 0, kRepeatsLong, kModeCursor),
	CASE("a direction's starts while held", kDb, 0, 0, 0, kRepeatsDir, kModeMagnet),
	CASE("ends with no start", kDb, 0, 0, 0, kEndOnly, kModeMagnet),
	CASE("debounce 79 and 81 ms", kDb, 0, 0, 0, kDebounce, kModeMagnet),
	CASE("reset mid-hold", kDb, 0, 0, 0, kReset, kModeMagnet),
	CASE("mode set while OK held", kDb, 0, 0, 0, kModeHeld, kModeMagnet),
	CASE("mode set during a short press", kDb, 0, 0, 0, kModeShort, kModeCursor),
	CASE("release all", kDb, 0, 0, 0, kReleaseAll, kModeMagnet),
	CASE("ring window 100 ms", kDb, 100, 0, 0, kRing, kModeMagnet),
	CASE("ring window off", kDb, 0, 0, 0, kRingOff, kModeMagnet),
	CASE("own repeats at 500 and 250 ms", kDb, 0, 500, 250, kOwnRepeats, kModeMagnet),
	CASE("no own repeats (delay 0)", kDb, 0, 0, 0, kNoOwnRepeats, kModeMagnet)
};
#undef CASE

char describe(const Result &r) {
	static const char kDirs[] = "UDLR";
	switch (r.kind) {
	case Result::kActivate:
		return 'A';
	case Result::kEnterCursor:
		return 'C';
	case Result::kEnterMagnet:
		return 'M';
	case Result::kNavigate:
		return r.repeat ? (char)(kDirs[r.dir] + 'a' - 'A') : kDirs[r.dir];
	default:
		return '-';
	}
}

} // End of anonymous namespace

void TerraglyphEngine::checkMagnetAdapter() {
	uint cases = 0, steps = 0, failed = 0;
	for (uint c = 0; c < ARRAYSIZE(kCases); c++) {
		const Case &k = kCases[c];
		InputAdapter adapter(InputAdapter::kHoldMillis, k.repeatDelay, k.repeatInterval, k.debounce, k.ring);
		Common::String got, want;
		for (uint i = 0; i < k.count; i++) {
			const Step &s = k.steps[i];
			Result r;
			switch (s.op) {
			case 's':
				r = adapter.actionStart(s.action, s.time);
				break;
			case 'e':
				r = adapter.actionEnd(s.action, s.time);
				break;
			case 't':
				r = adapter.tick(s.time);
				break;
			case 'r':
				adapter.reset();
				break;
			case 'a':
				adapter.releaseAll();
				break;
			case 'c':
				adapter.setMode(kModeCursor);
				break;
			case 'm':
				adapter.setMode(kModeMagnet);
				break;
			default:
				break;
			}
			got += describe(r);
			want += s.want;
			steps++;
		}
		const bool ok = got == want && adapter.getMode() == k.endMode && !adapter.isOkHeld();
		cases++;
		if (!ok)
			failed++;
		debugC(3, kDebugScript, "magnet adapter %s: %s %s%s", k.name, got.c_str(), ok ? "ok" : "FAILED, expected ",
		       ok ? "" : Common::String::format("%s ending in %s mode", want.c_str(), k.endMode == kModeMagnet ? "Magnet" : "cursor").c_str());
	}
	debugC(3, kDebugScript, "magnet adapter check: %u cases, %u steps, %u failed (hold %u ms, debounce %u ms, ring %u ms)", cases, steps,
	       failed, InputAdapter::kHoldMillis, InputAdapter::kDebounceMillis, InputAdapter::kRingOkMillis);
}

} // End of namespace Terraglyph
