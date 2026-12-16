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

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"

#include "terraglyph/formats/art_archive.h"
#include "terraglyph/detection.h"
#include "terraglyph/rooms/phantomknight/ewan.h"
#include "terraglyph/graphics/inventory.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/rooms/room_class.h"
#include "terraglyph/rooms/room_script.h"
#include "terraglyph/terraglyph.h"
#include "terraglyph/audio/sound.h"

namespace Terraglyph {

void TerraglyphEngine::checkEwan() {
	// Phantom's Ewan's quiz (WP-066).
	const char *const kEwanRoom = "ROOM_Ewan";
	const char *const kKitchen = "ROOM_P13_Kitchen";
	bool found = false;
	for (uint i = 0; i < _art->getRoomCount(); i++)
		found = found || _art->getRoomName(i) == kEwanRoom;
	if (!found) {
		debugC(3, kDebugScript, "ewan check: no Ewan's quiz");
		return;
	}
	_checking = true;
	_script->setGhostChance(nullptr, 0);
	{
		RoomClass *c = createRoomClass(*this, kEwanRoom);
		debugC(3, kDebugScript, "ewan check classes: Ewan %s", dynamic_cast<EwanRoom *>(c) ? "quiz" : "-");
		delete c;
	}
	Common::String next;
	int movie;
	auto tick1 = [&]() {
		next.clear();
		movie = -1;
		return tickOnce(next, movie);
	};
	auto ewan = [&]() { return dynamic_cast<EwanRoom *>(getRoomClass(kEwanRoom)); };
	auto sprite = [&](int s) {
		if (s < 0)
			return Common::String("none");
		return Common::String::format("%s %s mode %d step %u depth %d hit %d%s%s", _currentRoom->getObjectName(s).c_str(), _currentRoom->getAnim(s).c_str(),
		                              _currentRoom->getMode(s), _currentRoom->getStep(s), _currentRoom->getDepth(s), _currentRoom->getHitType(s),
		                              _currentRoom->isRequiresObject(s) ? " requires" : "", _currentRoom->isHidden(s) ? " hidden" : "");
	};
	auto steps = [&]() {
		Common::String r = Common::String::format("board step %u, answers", _currentRoom->getStep(ewan()->getBoard()));
		for (uint i = 0; i < EwanRoom::kAnswers; i++)
			r += Common::String::format(" %u", _currentRoom->getStep(ewan()->getAnswer(i)));
		return r;
	};
	// A new game, the question set, from the kitchen; the opening played.
	auto enterEwan = [&](int q, bool skipOpening) {
		newGameForCheck();
		showRoom(kKitchen);
		ewan()->setQuestion(q);
		_hover = -1;
		showRoom(kEwanRoom);
		if (skipOpening)
			_script->skip();
	};
	// The sound waited for over at once, then a tick.
	auto overTick = [&]() {
		_sound->stopClip(ewan()->getCurrent());
		return tick1();
	};
	auto readAll = [&]() {
		for (uint t = 0; t < 20 && ewan()->getState() < 5; t++)
			overTick();
		overTick();
	};
	auto eraseOut = [&]() {
		int t = 0;
		while (ewan()->isErasing() && t < 400) {
			tick1();
			t++;
		}
		return t;
	};

	// Entry: the board, the answers and the eraser; the page's sounds; the
	// opening; drawn questions.
	{
		enterEwan(0, false);
		Common::String out = Common::String::format("board %s", sprite(ewan()->getBoard()).c_str());
		for (uint i = 0; i < EwanRoom::kAnswers; i++)
			out += Common::String::format("; %c %s", 'A' + i, sprite(ewan()->getAnswer(i)).c_str());
		out += Common::String::format("; eraser %s", sprite(ewan()->getEraser()).c_str());
		int exitSprite = -1;
		for (uint s = 0; s < _currentRoom->getSpriteCount(); s++) {
			if (_currentRoom->getObjectName(s) == "OBJ_EWAN_EXIT")
				exitSprite = s;
		}
		out += Common::String::format("; exit to %s; question %d, state %d, busy %d; sounds '%s'", exitSprite >= 0 ? _currentRoom->getDestination(exitSprite).c_str() : "none",
		                              ewan()->getQuestion(), ewan()->getState(), ewan()->isBusy() ? 1 : 0, ewan()->getQuestionSound().c_str());
		for (uint i = 0; i < EwanRoom::kAnswers; i++)
			out += Common::String::format(" '%s'", ewan()->getAnswerSound(i).c_str());
		tick1();
		out += Common::String::format("; opening '%s' unplayed: a tick on state %d", _script->getOpening().c_str(), ewan()->getState());
		int bad = 0;
		for (uint k = 0; k < 100; k++) {
			newGameForCheck();
			showRoom(kKitchen);
			showRoom(kEwanRoom);
			const int q = ewan()->getQuestion();
			bad += (q < 0 || q > 11 || q == 1 || q == 4) ? 1 : 0;
		}
		out += Common::String::format("; 100 drawn, page 2 or 5 or out of range %d", bad);
		debugC(3, kDebugScript, "ewan check entry: %s", out.c_str());
	}

	// The page read, then each answer, each lit up; then free.
	{
		enterEwan(0, true);
		tick1();
		Common::String out = Common::String::format("tick 1: state %d, sound '%s', %s, busy %d", ewan()->getState(), ewan()->getCurrent().c_str(), steps().c_str(),
		                                            ewan()->isBusy() ? 1 : 0);
		for (uint i = 0; i < EwanRoom::kAnswers; i++) {
			overTick();
			out += Common::String::format("; %c: state %d, sound '%s', %s, busy %d", 'A' + i, ewan()->getState(), ewan()->getCurrent().c_str(), steps().c_str(),
			                              ewan()->isBusy() ? 1 : 0);
		}
		overTick();
		out += Common::String::format("; free: state %d, sound '%s', %s, busy %d", ewan()->getState(), ewan()->getCurrent().c_str(), steps().c_str(),
		                              ewan()->isBusy() ? 1 : 0);
		debugC(3, kDebugScript, "ewan check reading: %s", out.c_str());

		// Hovered: lit up, its sound on, then again after it ends.
		_hover = ewan()->getAnswer(1);
		tick1();
		out = Common::String::format("B hovered: %s, sound '%s', countdown %d", steps().c_str(), ewan()->getHoverSound().c_str(), ewan()->getHoverCountdown());
		int said = -1;
		for (uint t = 2; t <= 200 && said < 0; t++) {
			tick1();
			if (_sound->isClipPlaying(ewan()->getHoverSound()))
				said = t;
		}
		out += Common::String::format("; said at tick %d, countdown %d", said, ewan()->getHoverCountdown());
		_sound->stopClip(ewan()->getHoverSound());
		int again = -1;
		for (uint t = 1; t <= 200 && again < 0; t++) {
			tick1();
			if (_sound->isClipPlaying(ewan()->getHoverSound()))
				again = t;
		}
		out += Common::String::format("; again %d ticks after it ends", again);
		_sound->stopClip(ewan()->getHoverSound());
		_hover = ewan()->getBoard();
		tick1();
		out += Common::String::format("; the board hovered: %s, sound '%s', countdown %d", steps().c_str(), ewan()->getHoverSound().c_str(), ewan()->getHoverCountdown());
		_hover = -1;
		tick1();
		out += Common::String::format("; nothing: %s, sound '%s'", steps().c_str(), ewan()->getHoverSound().c_str());
		debugC(3, kDebugScript, "ewan check hover: %s", out.c_str());
	}

	// A right answer and the eraser, then a wrong one.
	{
		enterEwan(0, true);
		readAll();
		const bool taken = _roomClass->click(ewan()->getAnswer(1));
		const Common::String line = ewan()->getCurrent();
		const bool known = line == "Ewan.NOTEBOOKPAGE_ANSWER_RIGHT_1" || line == "Ewan.NOTEBOOKPAGE_ANSWER_RIGHT_2";
		const int eraser = ewan()->getEraser();
		Common::String out = Common::String::format("page 1, B: taken %d, B step %u, one of RIGHT_1-2 %d, answered %d, erasing %d, eraser %s, Erase_Board %d, busy %d",
		                                            taken ? 1 : 0, _currentRoom->getStep(ewan()->getAnswer(1)), known ? 1 : 0, ewan()->isAnswered(0) ? 1 : 0,
		                                            ewan()->isErasing() ? 1 : 0, sprite(eraser).c_str(), _sound->isClipPlaying("Ewan.Erase_Board") ? 1 : 0,
		                                            ewan()->isBusy() ? 1 : 0);
		const int t = eraseOut();
		const int q = ewan()->getQuestion();
		out += Common::String::format("; erased at tick %d: drawn anew %d, eraser hidden %d, state %d, board on its page %d", t, q != 0 && q != 1 && q != 4 ? 1 : 0,
		                              _currentRoom->isHidden(eraser) ? 1 : 0, ewan()->getState(),
		                              _currentRoom->getAnim(ewan()->getBoard()) == Common::String::format("ANIM_EWAN_BOARDPAGE%d", q + 1) ? 1 : 0);
		_sound->stopClip(ewan()->getCurrent());
		enterEwan(3, true);
		readAll();
		_roomClass->click(ewan()->getAnswer(0));
		const Common::String wrong1 = ewan()->getCurrent();
		out += Common::String::format("; page 4, A: one of WRONG_1.1-5 %d, wrong %d", wrong1.hasPrefix("Ewan.NOTEBOOKPAGE_ANSWER_WRONG_1.") ? 1 : 0, ewan()->isWrong() ? 1 : 0);
		overTick();
		out += Common::String::format("; over: '%s', wrong %d, done %d", ewan()->getCurrent().c_str(), ewan()->isWrong() ? 1 : 0, ewan()->isDone() ? 1 : 0);
		overTick();
		out += Common::String::format("; next %s", next.c_str());
		showRoom(kKitchen);
		out += Common::String::format("; left: EwanPuzzle %d, answered %u", getGameFlag("EwanPuzzle") ? 1 : 0, ewan()->getAnsweredCount());
		debugC(3, kDebugScript, "ewan check answers: %s", out.c_str());
	}

	// The level's count right (level + 3): the board and answers hidden,
	// then the kitchen, and the puzzle won.
	{
		Common::String out;
		for (int level = 0; level < 3; level++) {
			newGameForCheck();
			setDifficulty(level);
			showRoom(kKitchen);
			Common::INIFile ini;
			static const int kDone[] = { 0, 5, 6, 7 };
			for (int k = 0; k < level + 2; k++)
				ini.setKey(Common::String::format("Question%d", kDone[k]), kEwanRoom, "Yes");
			ini.setKey("CurrentQuestion", kEwanRoom, "2");
			ewan()->loadKeys(ini);
			_hover = -1;
			showRoom(kEwanRoom);
			_script->skip();
			readAll();
			_roomClass->click(ewan()->getAnswer(0));
			eraseOut();
			int shown = 0;
			for (uint i = 0; i < EwanRoom::kAnswers; i++)
				shown += _currentRoom->isHidden(ewan()->getAnswer(i)) ? 0 : 1;
			out += Common::String::format("%slevel %d, %u right: board hidden %d, answers shown %d, done %d", level ? "; " : "", level, ewan()->getAnsweredCount(),
			                              _currentRoom->isHidden(ewan()->getBoard()) ? 1 : 0, shown, ewan()->isDone() ? 1 : 0);
			overTick();
			out += Common::String::format(", next %s", next.c_str());
			showRoom(kKitchen);
			out += Common::String::format(", EwanPuzzle %d", getGameFlag("EwanPuzzle") ? 1 : 0);
		}
		setDifficulty(0);
		debugC(3, kDebugScript, "ewan check done: %s", out.c_str());
	}

	// The keys.
	{
		auto list = [&](const Common::INIFile &ini) {
			Common::String r, v;
			if (ini.getKey("CurrentQuestion", kEwanRoom, v))
				r += " CurrentQuestion=" + v;
			for (uint q = 0; q < EwanRoom::kQuestions; q++) {
				if (ini.getKey(Common::String::format("Question%u", q), kEwanRoom, v) && v == "Yes")
					r += Common::String::format(" Question%u=Yes", q);
			}
			return r;
		};
		newGameForCheck();
		Common::INIFile a;
		ewan()->saveKeys(a);
		Common::String out = "new game:" + list(a);
		Common::INIFile in;
		in.setKey("Question11", kEwanRoom, "Yes");
		ewan()->loadKeys(in);
		Common::INIFile b;
		ewan()->saveKeys(b);
		out += "; read Question11 alone:" + list(b);
		debugC(3, kDebugScript, "ewan check keys: %s", out.c_str());
	}

	// -----------------------------------------------------------------------
	// The quiz played through the engine's event path (WP-125): mouse moves,
	// the button down and up, as the run loop takes them.
	{
		auto ev = [&](Common::EventType type, const Common::Point &p) {
			Common::Event e;
			e.type = type;
			e.mouse = p;
			handleEvent(e);
		};
		// A point on @p target: the 3-pixel grid first, then every pixel.
		auto pointOn = [&](int target) {
			for (int stepBy = 3; stepBy >= 1; stepBy -= 2)
				for (int y = 0; y < 480; y += stepBy)
					for (int x = 0; x < 640; x += stepBy)
						if (target >= 0 && _currentRoom->hitTest(x, y) == target)
							return Common::Point(x, y);
			return Common::Point(-1, -1);
		};
		auto drawn = [&]() { return _currentRoom->getCursorAnim().empty() ? Common::String("-") : _currentRoom->getCursorAnim(); };
		auto clickAt = [&](const Common::Point &p) {
			ev(Common::EVENT_MOUSEMOVE, p);
			ev(Common::EVENT_LBUTTONDOWN, p);
			ev(Common::EVENT_LBUTTONUP, p);
		};
		// The right answer on each page, 0x411480's list.
		static const char kRightLetter[] = "BBADBABACAAB";
		const Common::Point away(320, 20);

		// From the kitchen, page 1: the opening, the reading, free.
		enterEwan(0, false);
		{
			ev(Common::EVENT_MOUSEMOVE, away);
			const Common::Point b = pointOn(ewan()->getAnswer(1));
			Common::String out = Common::String::format("entry: opening '%s', held %d, room busy %d, cursor %s, toolbar state %d, B at %d,%d", _script->getOpening().c_str(),
			                                            _script->isBusy() ? 1 : 0, ewan()->isBusy() ? 1 : 0, drawn().c_str(), (int)_inventory->getState(), b.x, b.y);
			{
				Common::String points;
				for (uint i = 0; i < EwanRoom::kAnswers; i++) {
					const Common::Point p = pointOn(ewan()->getAnswer(i));
					points += Common::String::format("%s%c %d,%d", i ? "; " : "", 'A' + i, p.x, p.y);
				}
				const Common::Point bd = pointOn(ewan()->getBoard());
				debugC(3, kDebugScript, "ewan check play points: %s; the board %d,%d", points.c_str(), bd.x, bd.y);
			}
			clickAt(b);
			tick1();
			out += Common::String::format("; B clicked in the opening: B step %u, answered %u, sound '%s'", _currentRoom->getStep(ewan()->getAnswer(1)), ewan()->getAnsweredCount(),
			                              ewan()->getCurrent().c_str());
			_script->skip();
			Common::String reading;
			for (uint t = 0; t < 20 && ewan()->getState() < 5; t++) {
				overTick();
				ev(Common::EVENT_MOUSEMOVE, Common::Point(away.x + (t & 1), away.y));
				reading += Common::String::format("%s%d '%s' %s busy %d cursor %s", t ? "; " : "", ewan()->getState(), ewan()->getCurrent().c_str(), steps().c_str(),
				                                  ewan()->isBusy() ? 1 : 0, drawn().c_str());
				if (ewan()->getState() == 2) {
					clickAt(pointOn(ewan()->getAnswer(0)));
					reading += Common::String::format(" (A clicked: step %u, answered %u)", _currentRoom->getStep(ewan()->getAnswer(0)), ewan()->getAnsweredCount());
				}
			}
			debugC(3, kDebugScript, "ewan check play entry: %s", out.c_str());
			debugC(3, kDebugScript, "ewan check play reading: %s", reading.c_str());
		}
		{
			overTick();
			ev(Common::EVENT_MOUSEMOVE, away);
			Common::String out = Common::String::format("free: state %d, busy %d, cursor %s", ewan()->getState(), ewan()->isBusy() ? 1 : 0, drawn().c_str());
			ev(Common::EVENT_MOUSEMOVE, pointOn(ewan()->getAnswer(2)));
			const Common::String overC = drawn();
			tick1();
			out += Common::String::format("; on C: cursor %s, %s, sound '%s'", overC.c_str(), steps().c_str(), ewan()->getHoverSound().c_str());
			int said = -1;
			for (int t = 2; t <= 100 && said < 0; t++) {
				tick1();
				if (_sound->isClipPlaying(ewan()->getHoverSound()))
					said = t;
			}
			out += Common::String::format(", said at tick %d", said);
			ev(Common::EVENT_MOUSEMOVE, pointOn(ewan()->getBoard()));
			const Common::String overBoard = drawn();
			tick1();
			out += Common::String::format("; on the board: cursor %s, %s, sound '%s', C's playing %d", overBoard.c_str(), steps().c_str(), ewan()->getHoverSound().c_str(),
			                              _sound->isClipPlaying(ewan()->getAnswerSound(2)) ? 1 : 0);
			ev(Common::EVENT_MOUSEMOVE, away);
			tick1();
			out += Common::String::format("; away: %s, sound '%s'", steps().c_str(), ewan()->getHoverSound().c_str());
			debugC(3, kDebugScript, "ewan check play hover: %s", out.c_str());
		}

		// The right answers to the level's count (level 0: 3), each erased.
		{
			Common::String out;
			for (int k = 0; k < 5 && !ewan()->isDone(); k++) {
				if (ewan()->getState() < 5) {
					for (uint t = 0; t < 20 && ewan()->getState() < 5; t++)
						overTick();
					overTick();
				}
				const int q = ewan()->getQuestion();
				const int right = kRightLetter[q] - 'A';
				const int ans = ewan()->getAnswer(right);
				clickAt(pointOn(ans));
				ev(Common::EVENT_MOUSEMOVE, away);
				out += Common::String::format("%spage %d, %c: step %u of %u, '%s', erasing %d, eraser shown %d, Erase_Board %d, busy %d, cursor %s", k ? "; " : "", q + 1, 'A' + right,
				                              _currentRoom->getStep(ans), _currentRoom->getStepCount(ans), ewan()->getCurrent().c_str(), ewan()->isErasing() ? 1 : 0,
				                              _currentRoom->isHidden(ewan()->getEraser()) ? 0 : 1, _sound->isClipPlaying("Ewan.Erase_Board") ? 1 : 0, ewan()->isBusy() ? 1 : 0,
				                              drawn().c_str());
				const int t = eraseOut();
				const int nq = ewan()->getQuestion();
				out += Common::String::format("; erased at tick %d: page %d, answered before %d, eraser hidden %d, state %d", t, nq + 1, ewan()->isAnswered(nq) && nq != q ? 1 : 0,
				                              _currentRoom->isHidden(ewan()->getEraser()) ? 1 : 0, ewan()->getState());
			}
			int shown = 0;
			for (uint i = 0; i < EwanRoom::kAnswers; i++)
				shown += _currentRoom->isHidden(ewan()->getAnswer(i)) ? 0 : 1;
			out += Common::String::format("; %u right: done %d, board hidden %d, answers shown %d", ewan()->getAnsweredCount(), ewan()->isDone() ? 1 : 0,
			                              _currentRoom->isHidden(ewan()->getBoard()) ? 1 : 0, shown);
			// The line waited for ends at once (the self-test outruns the mixer).
			Common::String to = "-";
			for (int t = 0; t < 5 && to == "-"; t++)
				if (overTick())
					to = next;
			out += Common::String::format("; the line over: -> %s, EwanPuzzle %d", to.c_str(), getGameFlag("EwanPuzzle") ? 1 : 0);
			showRoom(kKitchen);
			out += Common::String::format(", left: EwanPuzzle %d", getGameFlag("EwanPuzzle") ? 1 : 0);
			debugC(3, kDebugScript, "ewan check play right: %s", out.c_str());
		}

		// Each page's right answer clicked: its step, the line, the erasing.
		{
			Common::String out;
			for (int q = 0; q < (int)EwanRoom::kQuestions; q++) {
				if (q == 1 || q == 4)
					continue;
				enterEwan(q, true);
				readAll();
				const int right = kRightLetter[q] - 'A';
				const int ans = ewan()->getAnswer(right);
				clickAt(pointOn(ans));
				out += Common::String::format("%s%d %c: %s step %u of %u, right %d erasing %d", out.empty() ? "" : "; ", q + 1, 'A' + right, _currentRoom->getAnim(ans).c_str(),
				                              _currentRoom->getStep(ans), _currentRoom->getStepCount(ans), ewan()->isAnswered(q) ? 1 : 0, ewan()->isErasing() ? 1 : 0);
				_sound->stopClip(ewan()->getCurrent());
				showRoom(kKitchen);
			}
			debugC(3, kDebugScript, "ewan check play pages: %s", out.c_str());
		}

		// A wrong answer on page 4: two lines, the kitchen, and the page kept.
		{
			enterEwan(3, true);
			readAll();
			clickAt(pointOn(ewan()->getAnswer(0)));
			ev(Common::EVENT_MOUSEMOVE, away);
			Common::String out = Common::String::format("page 4, A: step %u, '%s', wrong %d, busy %d, cursor %s", _currentRoom->getStep(ewan()->getAnswer(0)),
			                                            ewan()->getCurrent().c_str(), ewan()->isWrong() ? 1 : 0, ewan()->isBusy() ? 1 : 0, drawn().c_str());
			overTick();
			out += Common::String::format("; then '%s', done %d", ewan()->getCurrent().c_str(), ewan()->isDone() ? 1 : 0);
			Common::String to = "-";
			for (int t = 0; t < 5 && to == "-"; t++)
				if (overTick())
					to = next;
			out += Common::String::format("; -> %s", to.c_str());
			showRoom(kKitchen);
			out += Common::String::format("; left: EwanPuzzle %d", getGameFlag("EwanPuzzle") ? 1 : 0);
			showRoom(kEwanRoom);
			out += Common::String::format("; back in: page %d", ewan()->getQuestion() + 1);
			showRoom(kKitchen);
			debugC(3, kDebugScript, "ewan check play wrong: %s", out.c_str());
		}
	}

	newGameForCheck();
	_script->setGhostChance(&_randomSource, ConfMan.hasKey("ghost_chance") ? (uint)ConfMan.getInt("ghost_chance") : 30);
	_checking = false;
}

} // End of namespace Terraglyph
