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

// The script-level check of Phantom's Wizard's Rule Room (WP-083) against an
// independent reference written from the trace. Showdown has no such room.

#include "common/debug.h"
#include "common/events.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"
#include "terraglyph/rooms/phantomknight/wfr.h"

namespace Terraglyph {

static const char *wfrBuildName(Room::Claim::Build b) {
	switch (b) {
	case Room::Claim::kDefault: return "default";
	case Room::Claim::kSkip: return "skip";
	case Room::Claim::kRequires: return "requires";
	case Room::Claim::kClickable: return "clickable";
	case Room::Claim::kSprite: return "sprite";
	case Room::Claim::kInventory: return "inventory";
	case Room::Claim::kExit: return "exit";
	}
	return "?";
}

void TerraglyphEngine::checkWizardsRule() {
	const char *const kWFR = "ROOM_P30_WFR";

	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kWFR;
	if (!found) {
		debugC(3, kDebugScript, "wizard's rule room check: no wizard's rule room");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);

	// The dotted voice lines ship with a speaker suffix, so they match by prefix
	// (reading exactly would say "found 0" of a name that is right — the WP-074
	// trap). WFR.Potion_%i and Wizards_Rule.Correct%i carry a number, so they
	// are probed by their stem.
	auto pfx = [&](const char *name) { return _sound->hasClipPrefix(name) ? 1 : 0; };

	// The class the factory builds.
	{
		RoomClass *a = createRoomClass(*this, kWFR);
		debugC(3, kDebugScript, "wizard's rule room check class: WFR %s",
		       dynamic_cast<WizardsRuleRoom *>(a) ? "wfr" : a ? "other" : "-");
		delete a;
	}

	// The music and the Simon lines.
	debugC(3, kDebugScript, "wizard's rule room check clips: music %s %d; red %s %d; green %s %d; blue %s %d; pink %s %d; yellow %s %d; brown %s %d",
	       "Wizards_Rule.Music", pfx("Wizards_Rule.Music"),
	       "Wizards_Rule.Red", pfx("Wizards_Rule.Red"),
	       "Wizards_Rule.Green", pfx("Wizards_Rule.Green"),
	       "Wizards_Rule.Blue", pfx("Wizards_Rule.Blue"),
	       "Wizards_Rule.Pink", pfx("Wizards_Rule.Pink"),
	       "Wizards_Rule.Yellow", pfx("Wizards_Rule.Yellow"),
	       "Wizards_Rule.Brown", pfx("Wizards_Rule.Brown"));
	debugC(3, kDebugScript, "wizard's rule room check lines: potion %s %d; correct %s %d; incorrect %s %d; incorrect2 %s %d; incorrect3 %s %d; glass %s %d",
	       "WFR.Potion_", pfx("WFR.Potion_"),
	       "Wizards_Rule.Correct", pfx("Wizards_Rule.Correct"),
	       "Wizards_Rule.Incorrect_1_NARRATOR", pfx("Wizards_Rule.Incorrect_1_NARRATOR"),
	       "Wizards_Rule.Incorrect2_1_NARRATOR", pfx("Wizards_Rule.Incorrect2_1_NARRATOR"),
	       "Wizards_Rule.Incorrect3_1_NARRATOR", pfx("Wizards_Rule.Incorrect3_1_NARRATOR"),
	       "Knights.Glass_Breaks.1", pfx("Knights.Glass_Breaks.1"));

	// The six coloured bottles share one OBJ_WFR_BOTTLES placement each (told
	// apart by the colour in their ANIM): plain sprites the room reads a click
	// on (WP-094). The table at 0x46C5B0 gives each beat's bottle.
	static const char *const kNames[7] = { "RED", "GREEN", "BLUE", "PINK", "YELLOW", "BROWN", "-" };
	{
		RoomClass *rc = createRoomClass(*this, kWFR);
		Room::Claim bottles, skulls;
		rc->claimPlacement("OBJ_WFR_BOTTLES", bottles);
		rc->claimPlacement("OBJ_WFR_SKULLS", skulls);
		Common::String out = Common::String::format("OBJ_WFR_BOTTLES %s layer %d depth %d hit %d; OBJ_WFR_SKULLS %s layer %d depth %d hit %d",
		                                            wfrBuildName(bottles.build), bottles.layer, bottles.depth, bottles.hitType,
		                                            wfrBuildName(skulls.build), skulls.layer, skulls.depth, skulls.hitType);
		for (uint p = 0; p < 2; p++) {
			out += Common::String::format("; phrase %u:", p);
			for (uint32 b = 0; b < 16; b++)
				out += Common::String(" ") + kNames[WizardsRuleRoom::bottleForBeat(p * 16 + b)];
		}
		out += "; bottles a phrase:";
		for (uint p = 0; p < WizardsRuleRoom::kTableSize / 8; p++) {
			int n = 0;
			for (uint32 b = 0; b < 8; b++)
				n += WizardsRuleRoom::bottleForBeat(p * 16 + b) != WizardsRuleRoom::kGap ? 1 : 0;
			out += Common::String::format(" %d", n);
		}
		out += "; leads to ROOM_P24_Wizards_Bedroom";
		debugC(3, kDebugScript, "wizard's rule room check claim: %s", out.c_str());
		delete rc;
	}

	// The game played through the engine's tick (WP-094), the song's clock
	// set directly: on a beat at 0.2 of it, then late in it at 0.7; a click on
	// a bottle as the player would make it.
	{
		Common::String next;
		int movie;
		auto tick1 = [&]() {
			next.clear();
			movie = -1;
			return tickOnce(next, movie);
		};
		auto wfr = [&]() { return dynamic_cast<WizardsRuleRoom *>(getRoomClass(kWFR)); };
		auto begin = [&](int level) {
			newGameForCheck();
			setDifficulty(level);
			_inventory->setSnacks(0);
			_sound->stop();
			_mouseDown = false;
			WizardsRuleRoom *w = wfr();
			w->setRandomForCheck(1);
			w->setClockForCheck(0);
			showRoom(kWFR);
			_script->skip();
			w->clearSounds();
			return w;
		};
		auto at = [&](uint32 beat, double part) { return (int32)((beat + part) / 1.3795 * 1000.0); };
		auto lit = [&](WizardsRuleRoom *w) {
			Common::String s;
			for (int b = 0; b < WizardsRuleRoom::kBottles; b++) {
				if (w->getBottle(b) >= 0 && _currentRoom->getStep(w->getBottle(b)) == 1)
					s += (s.empty() ? "" : "+") + Common::String(kNames[b]);
			}
			return s.empty() ? Common::String("-") : s;
		};
		auto dark = [&](WizardsRuleRoom *w) {
			for (int b = 0; b < WizardsRuleRoom::kBottles; b++) {
				if (w->getBottle(b) >= 0 && _currentRoom->getStep(w->getBottle(b)) != 0)
					return false;
			}
			return true;
		};
		// The sounds the room played, each once, in the order first heard.
		auto heard = [&](WizardsRuleRoom *w) {
			Common::Array<Common::String> names;
			const Common::String &all = w->getSounds();
			uint32 from = 0;
			while (from < all.size()) {
				const size_t to = all.find(", ", from);
				Common::String item = to == Common::String::npos ? all.substr(from) : all.substr(from, to - from);
				from = to == Common::String::npos ? all.size() : (uint32)to + 2;
				const size_t cut = item.find(" found ");
				if (cut != Common::String::npos)
					item = item.substr(0, cut);
				bool seen = false;
				for (uint k = 0; k < names.size() && !seen; k++)
					seen = names[k] == item;
				if (!seen)
					names.push_back(item);
			}
			Common::String s;
			for (uint k = 0; k < names.size(); k++)
				s += (k ? " " : "") + names[k];
			return s;
		};
		// One beat: the click the player makes on it (-1 none), the tick on it,
		// the tick late in it. Returns the bottles lit on the beat.
		auto beatOf = [&](WizardsRuleRoom *w, uint32 beat, int clickBottle, bool &darkAfter) {
			w->setClockForCheck(at(beat, 0.2));
			if (clickBottle >= 0)
				w->click(w->getBottle(clickBottle));
			tick1();
			const Common::String l = lit(w);
			w->setClockForCheck(at(beat, 0.7));
			tick1();
			darkAfter = dark(w);
			return l;
		};

		// Entry, by level: the bottles stopped and dark, opening the cursor; the
		// lives; the counter's cels for the snacks; the dancers idle.
		{
			Common::String out = "lives";
			for (int l = 0; l < 3; l++)
				out += Common::String::format(" %u", begin(l)->getLives().size());
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			int bottlesFound = 0, dark0 = 0, open = 0, hit = 0;
			for (int b = 0; b < WizardsRuleRoom::kBottles; b++) {
				const int s = w->getBottle(b);
				if (s < 0)
					continue;
				bottlesFound++;
				dark0 += room.getStep(s) == 0 && room.getMode(s) == 0 ? 1 : 0;
				open += room.getRollover(s) == "ANIM_CURSOROPEN" ? 1 : 0;
				hit += room.getHitType(s) == 2 ? 1 : 0;
			}
			out += Common::String::format("; bottles %d, stopped dark %d, cursor open %d, polygon %d", bottlesFound, dark0, open, hit);
			out += Common::String::format("; counter cels %u %u", room.getStep(w->getTens()), room.getStep(w->getOnes()));
			_inventory->setSnacks(13);
			showRoom(kWFR);
			w = wfr();
			out += Common::String::format(", 13 snacks %u %u", room.getStep(w->getTens()), room.getStep(w->getOnes()));
			out += Common::String::format("; %s, %s; skulls %d %d", room.getAnim(w->getScooby().sprite).c_str(),
			                              room.getAnim(w->getWizard().sprite).c_str(), w->getSkullsWizard() >= 0 ? 1 : 0,
			                              w->getSkullsScooby() >= 0 ? 1 : 0);
			debugC(3, kDebugScript, "wizard's rule room check entry: %s", out.c_str());
		}

		// A phrase played clean: the wizard lights his bottles on beats 0-7; the
		// player clicks the same on 8-15; the first gap after is a snack.
		{
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			Common::String out = "lit";
			bool allDark = true;
			for (uint32 beat = 0; beat <= 16; beat++) {
				const int b = WizardsRuleRoom::bottleForBeat(beat);
				const bool players = ((beat >> 3) & 1) != 0;
				bool d = true;
				out += " " + beatOf(w, beat, players && b != WizardsRuleRoom::kGap ? b : -1, d);
				allDark = allDark && d;
				if (beat == 0 || beat == 8)
					out += Common::String::format(" (%s %s)", room.getAnim(w->getWizard().sprite).c_str(), room.getAnim(w->getScooby().sprite).c_str());
				if (beat == 11)
					out += Common::String::format(" (snacks %u)", _inventory->getSnacks());
			}
			out += Common::String::format("; late in each beat dark %d; snacks %u, cels %u %u, missed %d, phrases missed %d; heard %s", allDark ? 1 : 0,
			                              _inventory->getSnacks(), room.getStep(w->getTens()), room.getStep(w->getOnes()), w->isFailed() ? 1 : 0,
			                              w->getWrong(), heard(w).c_str());
			debugC(3, kDebugScript, "wizard's rule room check clean: %s", out.c_str());
		}

		// A beat missed (9): on the next, a glass breaks and a life goes; the
		// phrase earns nothing; the next phrase counts it.
		{
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			Common::String out;
			for (uint32 beat = 0; beat <= 16; beat++) {
				const int b = WizardsRuleRoom::bottleForBeat(beat);
				const bool click = ((beat >> 3) & 1) != 0 && b != WizardsRuleRoom::kGap && beat != 9;
				bool d = true;
				beatOf(w, beat, click ? b : -1, d);
				if (beat == 10) {
					int hidden = -1;
					for (uint i = 0; i < w->getLives().size(); i++) {
						if (room.isHidden(w->getLives()[i]))
							hidden = i;
					}
					out += Common::String::format("beat 10: missed %d, life %d of %u hidden, %s", w->isFailed() ? 1 : 0, hidden, w->getLives().size(),
					                              room.getAnim(w->getScooby().sprite).c_str());
				}
				if (beat == 11)
					out += Common::String::format("; beat 11: snacks %u", _inventory->getSnacks());
				if (beat == 16)
					out += Common::String::format("; beat 16: phrases missed %d, missed %d", w->getWrong(), w->isFailed() ? 1 : 0);
			}
			out += "; heard " + heard(w);
			debugC(3, kDebugScript, "wizard's rule room check missed: %s", out.c_str());
		}

		// Nothing clicked, Spookier (three lives): a life a phrase, and out of
		// them the bedroom, through movie 0xB while the wizard's clue isn't owned.
		{
			WizardsRuleRoom *w = begin(2);
			Room &room = *_currentRoom;
			Common::String out = Common::String::format("lives %u; hidden at beat", w->getLives().size());
			uint hiddenBefore = 0;
			int out3 = -1;
			for (uint32 beat = 0; beat < 80 && next.empty(); beat++) {
				bool d = true;
				beatOf(w, beat, -1, d);
				uint hidden = 0;
				for (uint i = 0; i < w->getLives().size(); i++)
					hidden += room.isHidden(w->getLives()[i]) ? 1 : 0;
				if (hidden != hiddenBefore) {
					out += Common::String::format(" %u", beat);
					hiddenBefore = hidden;
				}
				if (out3 < 0 && w->getWrong() >= 3)
					out3 = beat;
			}
			for (int t = 0; t < 2000 && next.empty(); t++)
				tick1();
			out += Common::String::format("; three missed at beat %d; to %s movie %d", out3, next.empty() ? "-" : next.c_str(), movie);
			debugC(3, kDebugScript, "wizard's rule room check lives: %s", out.c_str());
		}

		// The song over, the wizard's clue owned: the bedroom, no movie.
		{
			WizardsRuleRoom *w = begin(0);
			giveClue("WIZARD");
			w->setClockForCheck(-1);
			next.clear();
			movie = -1;
			for (int t = 0; t < 2000 && next.empty(); t++)
				tick1();
			debugC(3, kDebugScript, "wizard's rule room check song over: clue owned %d; to %s movie %d", isClueOwner("WIZARD") ? 1 : 0,
			       next.empty() ? "-" : next.c_str(), movie);
			w->setClockForCheck(-2);
		}

		// -------------------------------------------------------------------
		// The bottles played through the engine's event path (WP-133): the
		// mouse moved onto a bottle, the button down and up, as the run loop
		// takes them. The tick lights the beat's bottle when it's under the
		// mouse and the button went down (0x41C3A0: its +0x08, input +0x20
		// bit value 4). The clock is still set as above.
		auto ev = [&](Common::EventType type, const Common::Point &p) {
			Common::Event e;
			e.type = type;
			e.mouse = p;
			handleEvent(e);
		};
		auto drawn = [&]() { return _currentRoom->getCursorAnim().empty() ? Common::String("-") : _currentRoom->getCursorAnim(); };
		// A point on @p target: the 3-pixel grid first, then every pixel.
		auto pointOn = [&](int target) {
			for (int stepBy = 3; stepBy >= 1; stepBy -= 2)
				for (int y = 0; y < 480; y += stepBy)
					for (int x = 0; x < 640; x += stepBy)
						if (target >= 0 && _currentRoom->hitTest(x, y) == target)
							return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto press = [&](WizardsRuleRoom *w, int b) {
			const Common::Point p = pointOn(w->getBottle(b));
			ev(Common::EVENT_MOUSEMOVE, p);
			ev(Common::EVENT_LBUTTONDOWN, p);
			ev(Common::EVENT_LBUTTONUP, p);
		};
		// One beat: a press on @p bottle (-1 none), early in the beat (0.2) or
		// late (0.7), each followed by a tick. Returns the bottles lit early.
		auto played = [&](WizardsRuleRoom *w, uint32 beat, int bottle, bool late, bool &darkAfter) {
			w->setClockForCheck(at(beat, 0.2));
			if (bottle >= 0 && !late)
				press(w, bottle);
			tick1();
			const Common::String l = lit(w);
			w->setClockForCheck(at(beat, 0.7));
			if (bottle >= 0 && late)
				press(w, bottle);
			tick1();
			darkAfter = dark(w);
			return l;
		};
		auto lifeHidden = [&](WizardsRuleRoom *w) {
			int hidden = -1;
			for (uint i = 0; i < w->getLives().size(); i++) {
				if (_currentRoom->isHidden(w->getLives()[i]))
					hidden = i;
			}
			return hidden;
		};
		auto heardOrNone = [&](WizardsRuleRoom *w) {
			const Common::String s = heard(w);
			return s.empty() ? Common::String("-") : s;
		};
		// The beat's own bottle on the player's half (-1 on a gap or his half).
		auto players = [](uint32 beat) {
			const int b = WizardsRuleRoom::bottleForBeat(beat);
			return ((beat >> 3) & 1) != 0 && b != WizardsRuleRoom::kGap ? b : -1;
		};

		// The hover: a point on each bottle (their polygons) and the cursor
		// there; off them below row 240, the default cursor.
		{
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			Common::String out;
			int onBottle = 0, open = 0;
			for (int b = 0; b < WizardsRuleRoom::kBottles; b++) {
				const Common::Point p = pointOn(w->getBottle(b));
				if (p.x < 0) {
					out += Common::String::format(" %s none,", kNames[b]);
					continue;
				}
				onBottle++;
				ev(Common::EVENT_MOUSEMOVE, p);
				open += drawn() == "ANIM_CURSOROPEN" ? 1 : 0;
				out += Common::String::format(" %s at %d,%d %s,", kNames[b], p.x, p.y, drawn().c_str());
			}
			Common::Point off(-1, -1);
			for (int y = 470; y > 240 && off.x < 0; y -= 10) {
				for (int x = 620; x >= 20 && off.x < 0; x -= 10) {
					const int s = room.hitTest(x, y);
					bool bottle = false;
					for (int b = 0; b < WizardsRuleRoom::kBottles; b++)
						bottle = bottle || (s >= 0 && s == w->getBottle(b));
					if (!bottle)
						off = Common::Point(x, y);
				}
			}
			ev(Common::EVENT_MOUSEMOVE, off);
			const int under = room.hitTest(off.x, off.y);
			debugC(3, kDebugScript, "wizard's rule room check play hover:%s found %d, open hand %d; off them at %d,%d (%s) %s", out.c_str(), onBottle, open,
			       off.x, off.y, under >= 0 ? room.getLabel(under).c_str() : "-", drawn().c_str());
		}

		// A phrase played clean by the mouse: as the direct "clean" line.
		{
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			Common::String out = "lit";
			bool allDark = true;
			for (uint32 beat = 0; beat <= 16; beat++) {
				bool d = true;
				out += " " + played(w, beat, players(beat), false, d);
				allDark = allDark && d;
				if (beat == 0 || beat == 8)
					out += Common::String::format(" (%s %s)", room.getAnim(w->getWizard().sprite).c_str(), room.getAnim(w->getScooby().sprite).c_str());
				if (beat == 11)
					out += Common::String::format(" (snacks %u)", _inventory->getSnacks());
			}
			out += Common::String::format("; late in each beat dark %d; snacks %u, cels %u %u, missed %d, phrases missed %d; heard %s", allDark ? 1 : 0,
			                              _inventory->getSnacks(), room.getStep(w->getTens()), room.getStep(w->getOnes()), w->isFailed() ? 1 : 0,
			                              w->getWrong(), heardOrNone(w).c_str());
			debugC(3, kDebugScript, "wizard's rule room check play clean: %s", out.c_str());
		}

		// A phrase's first beat dances the dance it has just drawn (0x41C3A0
		// draws them at the top, then reads +0xC0), the room's own random.
		{
			WizardsRuleRoom *w = begin(0);
			w->setRandomForCheck(-1);
			Common::String out;
			for (uint32 beat = 0; beat <= 16; beat++) {
				bool d = true;
				played(w, beat, players(beat), false, d);
				if (beat == 0 || beat == 16)
					out += Common::String::format("%sbeat %u: the wizard to dance %d, the phrase's first %d, same %d", beat ? "; " : "", beat,
					                              w->getWizard().value, w->getDance(0), w->getWizard().value == w->getDance(0) ? 1 : 0);
			}
			debugC(3, kDebugScript, "wizard's rule room check play first dance: %s", out.c_str());
		}

		// The wrong bottle on beat 8 (GREEN; it wants RED), and a press late
		// in beat 8 (RED at 0.7): beat 8 not done with, so 9 is missed.
		for (int pass = 0; pass < 2; pass++) {
			WizardsRuleRoom *w = begin(0);
			Room &room = *_currentRoom;
			Common::String out;
			for (uint32 beat = 0; beat <= 11; beat++) {
				int b = players(beat);
				bool late = false;
				if (beat == 8) {
					b = pass == 0 ? 1 : 0;
					late = pass == 1;
					w->clearSounds();
				}
				bool d = true;
				const Common::String l = played(w, beat, b, late, d);
				if (beat >= 8 && beat <= 10)
					out += Common::String::format("beat %u lit %s; ", beat, l.c_str());
				if (beat == 9)
					out += Common::String::format("(missed %d, life %d of %u hidden, %s) ", w->isFailed() ? 1 : 0, lifeHidden(w), w->getLives().size(),
					                              room.getAnim(w->getScooby().sprite).c_str());
			}
			out += Common::String::format("beat 11 snacks %u; heard from beat 8 %s", _inventory->getSnacks(), heardOrNone(w).c_str());
			debugC(3, kDebugScript, "wizard's rule room check play %s: %s", pass == 0 ? "wrong bottle" : "late press", out.c_str());
		}

		// The wizard's beats pressed (RED, RED, BLUE on 0-2), then a gap
		// pressed (RED on 11, after 8-10 played right).
		{
			WizardsRuleRoom *w = begin(0);
			const int pressOn[3] = { 0, 0, 2 };
			Common::String out = "beats 0-2 lit";
			for (uint32 beat = 0; beat <= 2; beat++) {
				bool d = true;
				out += " " + played(w, beat, pressOn[beat], false, d);
			}
			out += "; heard " + heardOrNone(w);
			for (uint32 beat = 3; beat <= 11; beat++) {
				bool d = true;
				const Common::String l = played(w, beat, beat == 11 ? 0 : players(beat), false, d);
				if (beat == 11)
					out += Common::String::format("; gap 11 pressed lit %s, snacks %u, missed %d", l.c_str(), _inventory->getSnacks(), w->isFailed() ? 1 : 0);
			}
			debugC(3, kDebugScript, "wizard's rule room check play not the player's: %s", out.c_str());
			w->setClockForCheck(-2);
		}

		// -------------------------------------------------------------------
		// WP-143's departures from the original (Jeff's call, 2026-12-03).

		// The cue: on the dance beats of the player's half (8-13) the wizard
		// watches, as Scooby does on the wizard's (0-5). The original has him
		// dance on through the player's half.
		{
			WizardsRuleRoom *w = begin(0);
			int wizDance[2] = {}, wizWatch[2] = {}, scoDance[2] = {}, scoWatch[2] = {};
			for (uint32 beat = 0; beat <= 13; beat++) {
				bool d = true;
				played(w, beat, players(beat), false, d);
				if ((beat & 7) > 5)
					continue;
				const int half = (beat >> 3) & 1;
				const int wm = w->getWizard().mode, sm = w->getScooby().mode;
				wizDance[half] += wm == 1 || wm == 3 ? 1 : 0;
				wizWatch[half] += wm == 2 || wm == 4 ? 1 : 0;
				scoDance[half] += sm == 1 || sm == 3 ? 1 : 0;
				scoWatch[half] += sm == 2 || sm == 4 ? 1 : 0;
			}
			debugC(3, kDebugScript, "wizard's rule room check play cue: beats 0-5 the wizard dancing %d watching %d, Scooby dancing %d watching %d; "
			       "beats 8-13 the wizard dancing %d watching %d, Scooby dancing %d watching %d",
			       wizDance[0], wizWatch[0], scoDance[0], scoWatch[0], wizDance[1], wizWatch[1], scoDance[1], scoWatch[1]);
		}

		// The turn judged by order: the first phrase's turn wants RED, GREEN,
		// BLUE, each at any time in beats 8-15. Played off the beat (Jeff's own
		// live clicks, 2026-12-03); the wrong bottle first; not played out; the
		// first bottle late in beat 7, held for the turn (Jeff's live check 2);
		// the wrong one held; a press in beat 7's first part, lost. Two ticks a
		// beat as above, each press with a tick of its own; the phrase's end at
		// beat 16.
		{
			struct Press {
				double at;
				int bottle;
			};
			struct OrderCase {
				const char *name;
				Press presses[4];
				int count;
			};
			static const OrderCase kCases[6] = {
				{ "off the beat", { { 8.91, 0 }, { 10.67, 1 }, { 12.29, 2 } }, 3 },
				{ "wrong first", { { 8.30, 1 } }, 1 },
				{ "not played out", { { 8.50, 0 }, { 9.50, 1 } }, 2 },
				{ "held for the turn", { { 7.85, 0 }, { 9.20, 1 }, { 10.20, 2 } }, 3 },
				{ "the wrong one held", { { 7.85, 1 } }, 1 },
				{ "too early", { { 7.30, 0 }, { 8.20, 0 }, { 9.20, 1 }, { 10.20, 2 } }, 4 },
			};
			Common::String out;
			for (int c = 0; c < 6; c++) {
				const OrderCase &k = kCases[c];
				WizardsRuleRoom *w = begin(0);
				int pressed = 0;
				for (uint32 beat = 0; beat <= 16; beat++) {
					if (beat == 7)
						w->clearSounds();
					for (int half = 0; half < 2; half++) {
						const double t = beat + (half ? 0.7 : 0.2);
						while (pressed < k.count && k.presses[pressed].at < t) {
							w->setClockForCheck(at(0, k.presses[pressed].at));
							press(w, k.presses[pressed].bottle);
							tick1();
							pressed++;
						}
						w->setClockForCheck(at(0, t));
						tick1();
					}
				}
				out += Common::String::format("%s%s:", c ? " | " : "", k.name);
				for (int i = 0; i < k.count; i++)
					out += Common::String::format(" %.2f %s", k.presses[i].at, kNames[k.presses[i].bottle]);
				out += Common::String::format("; snacks %u, phrases missed %d, life %d hidden; heard %s", _inventory->getSnacks(), w->getWrong(), lifeHidden(w),
				                              heardOrNone(w).c_str());
			}
			debugC(3, kDebugScript, "wizard's rule room check play order: %s", out.c_str());
		}

		// A lost click: its bottle lit 4 ticks and a click, no colour called;
		// a lit bottle of the room's own stays lit. RED, then GREEN, pressed
		// on the wizard's beat 1 (his GREEN).
		{
			Common::String out;
			for (int pass = 0; pass < 2; pass++) {
				WizardsRuleRoom *w = begin(0);
				bool d = true;
				played(w, 0, -1, false, d);
				w->clearSounds();
				w->setClockForCheck(at(1, 0.2));
				press(w, pass == 0 ? 0 : 1);
				out += Common::String::format("%s%s pressed, lit tick by tick", pass ? "; " : "", kNames[pass == 0 ? 0 : 1]);
				for (int t = 0; t < 5; t++) {
					tick1();
					out += " " + lit(w);
				}
				out += ", heard " + heardOrNone(w);
			}
			out += Common::String::format("; %s found %d", "Sign_In.Click", pfx("Sign_In.Click"));
			debugC(3, kDebugScript, "wizard's rule room check play lost click: %s", out.c_str());
			wfr()->setClockForCheck(-2);
		}
		ev(Common::EVENT_MOUSEMOVE, Common::Point(320, 240));
	}

	// The sounds the game plays.
	{
		Common::String out;
		for (int n = 1; n <= 6; n++)
			out += Common::String::format("%sWFR.Potion_%d %d", n > 1 ? ", " : "", n, pfx(Common::String::format("WFR.Potion_%d", n).c_str()));
		for (int n = 1; n <= 5; n++)
			out += Common::String::format(", Correct%d %d", n, pfx(Common::String::format("Wizards_Rule.Correct%d_1_NARRATOR", n).c_str()));
		debugC(3, kDebugScript, "wizard's rule room check sounds: %s", out.c_str());
	}

	_checking = false;
}

} // End of namespace Terraglyph
