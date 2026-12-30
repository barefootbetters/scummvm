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
#include "common/file.h"
#include "common/keyboard.h"
#include "common/system.h"
#include "common/tokenizer.h"
#include "image/bmp.h"
#include "detectivebarbie/detectivebarbie.h"
#include "detectivebarbie/script.h"
#include "detectivebarbie/screens/chase.h"

namespace DetectiveBarbie {

TestScript::TestScript(DetectiveBarbieEngine *vm) : _vm(vm) {
	if (!ConfMan.hasKey("test_script"))
		return;
	Common::File f;
	if (!f.open(Common::FSNode(ConfMan.getPath("test_script")))) {
		warning("Can't open the test script");
		return;
	}
	while (!f.eos()) {
		Common::String line = f.readLine();
		line.trim();
		if (!line.empty() && line[0] != '#')
			_lines.push_back(line);
	}
	_movies = !_lines.empty() && _lines[0] == "start movies";
}

void TestScript::fail(const Common::String &line) {
	const Actor &b = _vm->_actors[_vm->_barbie];
	debug("TEST controls off %d, talk %u, Barbie's depth %d, line %d, waits %d, lines %d", _vm->_controlsOff, _vm->_talkStart, b.depth, b.line[b.depth],
		(int)(b.wake - _vm->_now), _vm->_lines.isTalking());
	debug("TEST FAILED at '%s': place %d, Barbie at %d %d %d", line.c_str(), _vm->_place, b.x, b.y, b.z);
	_next = _lines.size();
	_vm->quitGame();
}

// Goes through every step of the story, and looks for a clue to each place on the way
bool TestScript::checkShuffles(int count) {
	int culprits[3] = {}, used[16] = {}, wrong = 0;
	for (int game = 0; game < count; game++) {
		GameState s;
		s.reset(_vm->_random);
		culprits[s.culprit]++;
		for (int i = 0; i < GameState::kStoryPlaces; i++) {
			used[s.places[i]]++;
			for (int k = 0; k < i; k++)
				wrong += s.places[i] == s.places[k];
		}
		int found[3] = {};
		for (int i = 0; i < GameState::kSpots; i++)
			found[0] += s.clueAt[i] == kToolGear || s.clueAt[i] == kToolCrystal || s.clueAt[i] == kToolSpoke;
		if (found[0] < 3)
			wrong++;
		for (int step = 0; step < GameState::kLastStep; step++) {
			if (step == 1)
				s.startCase();
			s.step = step;
			if (step == 2) {
				s.step = 1;
				s.addTool(kToolPicture2);
			}
			s.advance(_vm->_random, kPlaceLobby);
			// The clues for step 3 come from the chase before it, and one more is in its places
			int clues = 0, chase = 0;
			for (int i = 0; i < GameState::kSpots; i++) {
				const int place = GameState::cluePlace(s.clueAt[i]);
				clues += place == s.storyPlace() || (step == 5 && (place == 9 || place == 4 || place == 8));
				chase += place == s.places[7];
			}
			if (s.step != step || (!clues && step < 7) || (step == 6 && !chase)) {
				debug("Game %d has no clue in step %d, place %d", game, step, s.storyPlace());
				wrong++;
			}
		}
	}
	Common::String places;
	for (int i = 1; i < 16; i++)
		places += Common::String::format(" %d:%d", i, used[i]);
	debug("TEST shuffles: %d games, %d wrong. Culprits %d %d %d. Places%s", count, wrong, culprits[0], culprits[1], culprits[2], places.c_str());
	return !wrong;
}

// Puts the story where a test needs it
bool TestScript::set(const Common::String &what, int number, int value) {
	GameState &s = _vm->_state;
	if (what == "tool")
		_vm->_toolInHand = number;
	else if (what == "scene")
		s.scene = number;
	else if (what == "newgame")
		s.newGame = number;
	else if (what == "culprit")
		s.culprit = number;
	else if (what == "hint" && number < GameState::kHints)
		s.hints[number] = value;
	else if (what == "note" && number < GameState::kTune)
		s.pianoTune[number] = value;
	else if (what == "piece" && number < 4)
		s.portraitPieces[number] = value;
	else if (what == "story" && number <= GameState::kStoryPlaces)
		s.places[number] = value;
	else if (what == "hedges")
		s.hedges = number;
	else if (what == "chase")
		s.wonChase = number;
	else if (what == "level")
		s.chaseLevel = number;
	else if (what == "movies")
		_movies = number;
	else if (what == "postcard" && number < GameState::kPostcards)
		s.addPostcard(number);
	else if (what == "winchases")
		_winChases = number;
	else if (what == "code" && number < ARRAYSIZE(s.globeCode))
		s.globeCode[number] = value;
	else if (what == "gazebo")
		s.gazeboOpen = number;
	else if (what == "score" && number < 3)
		_vm->_launcher.points[number] = value;
	else if (what == "last")
		s.lastSuspect = number;
	else if (what == "gameroom")
		s.gameRoomStage = number;
	else
		return false;
	return true;
}

Common::FSNode TestScript::photo() const {
	return Common::FSNode(ConfMan.getPath("test_script")).getParent().getChild(_photo);
}

// Tries every step from where she is with the game's own walking, until one gets there
void TestScript::findWay(const Common::Point &goal) {
	enum { kStep = 10, kPart = 2, kWide = 400, kDeep = 120, kLongestFall = 200 };
	_way.clear();
	if (_vm->_place == kPlaceMaze)
		return;
	const Actor &barbie = _vm->_actors[_vm->_barbie];
	const bool goingDown = _vm->_goingDown;
	Common::Array<int> from(kWide * kDeep, -1);
	Common::Array<Actor> spots;
	auto cell = [](int x, int z) {
		return x < 0 || z < 0 || x >= kWide * kStep || z >= kDeep * kStep ? -1 : z / kStep * kWide + x / kStep;
	};
	Common::Array<int> parents;
	spots.push_back(barbie);
	parents.push_back(-1);
	int best = 0, bestAway = 1 << 30;
	for (uint i = 0; i < spots.size(); i++) {
		const int away = ABS(spots[i].x - goal.x) + ABS(spots[i].z - goal.y);
		if (away < bestAway) {
			bestAway = away;
			best = i;
		}
		if (away <= kStep)
			break;
		for (int way = 0; way < 8; way++) {
			static const int8 kWays[8][2] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 }, { 1, 1 }, { 1, -1 }, { -1, -1 }, { -1, 1 } };
			Actor next = spots[i];
			for (int part = 0; part < kStep * 2 && ABS(next.x - spots[i].x) < kStep && ABS(next.z - spots[i].z) < kStep; part++) {
				_vm->walk(next, kWays[way][0] * kPart, kWays[way][1] * kPart);
				for (int fall = 0; (next.fall || next.fallSpeed) && fall < kLongestFall; fall++)
					_vm->walk(next, 0, 0);
			}
			const int at = cell(next.x, next.z);
			if (at < 0 || from[at] >= 0)
				continue;
			from[at] = i;
			spots.push_back(next);
			parents.push_back(i);
		}
	}
	_vm->_goingDown = goingDown;
	debug("TEST way to %d %d: %d spots tried, ends %d away", goal.x, goal.y, spots.size(), bestAway);
	for (int i = best; i > 0; i = parents[i])
		_way.push_back(Common::Point(spots[i].x, spots[i].z));
}

void TestScript::keepPage(const Graphics::ManagedSurface &page) {
	const Common::String name = Common::String::format("page%d.bmp", ++_pages);
	Common::DumpFile out;
	if (out.open(Common::Path(name)))
		Image::writeBMP(out, page.rawSurface());
	debug("TEST printed %s, %d by %d", name.c_str(), page.w, page.h);
}

void TestScript::run() {
	Actor &b = _vm->_actors[_vm->_barbie];
	if (_vm->_chase && _winChases)
		_vm->_chase->finish(Chase::kWon);
	while (active() && _vm->_now >= _wait) {
		const Common::String line = _lines[_next];
		const Common::StringArray word = Common::StringTokenizer(line).split();
		auto number = [&](uint i) { return i < word.size() ? atoi(word[i].c_str()) : 0; };

		if (word[0] == "until" || word[0] == "arrive" || word[0] == "intro" || word[0] == "walk") {
			bool done;
			if (word[0] == "arrive") {
				done = _vm->_place == number(1) && !_vm->_leaving;
			} else if (word[0] == "intro") {
				done = _vm->_place == kPlaceLibrary && !_vm->_leaving;
			} else if (word[0] == "walk") {
				enum { kNearEnough = 12 };
				const Common::Point goal(number(1), number(2));
				if (!_giveUp)
					findWay(goal);
				while (_way.size() > 1 && ABS(_way.back().x - b.x) <= kNearEnough && ABS(_way.back().y - b.z) <= kNearEnough)
					_way.pop_back();
				const Common::Point to = _way.empty() ? goal : _way.back();
				const int dx = to.x - b.x, dz = to.y - b.z;
				const bool maze = _vm->_place == kPlaceMaze; // She only turns right at a fork
				const int near = maze ? 1 : kNearEnough, straight = maze ? 0 : 5;
				_vm->_mouse.x = maze && ABS(dz) * 2 > ABS(dx) ? 320 : dx > straight ? 635 : dx < -straight ? 5 : 320;
				_vm->_mouse.y = maze && ABS(dz) * 2 <= ABS(dx) ? 240 : dz > straight ? 5 : dz < -straight ? 475 : 240;
				done = _vm->_leaving || (_way.size() <= 1 && ABS(dx) <= near && ABS(dz) <= near);
			} else if (word[1] == "free") {
				done = !_vm->_controlsOff && !_vm->_talkStart && !b.depth && !_vm->_lines.isTalking();
			} else {
				const int at = word[1] == "winner" ? _vm->_launcher.winner : word[1] == "step" ? _vm->_state.step : word[1] == "x" ? b.x : b.z;
				done = word[2] == "<" ? at < number(3) : at > number(3);
			}
			if (!done) {
				if (!_giveUp)
					_giveUp = _vm->_now + (word[0] == "walk" ? 40000 : 60000);
				if (_vm->_now > _giveUp)
					fail(line);
				return;
			}
			_giveUp = 0;
		} else if (word[0] == "mouse" || word[0] == "click") {
			_vm->_mouse = Common::Point(number(1), number(2));
			_vm->_clicked = word[0] == "click" && !_vm->_controlsOff;
		} else if (word[0] == "touch" || word[0] == "use") {
			// At a place in the room, with a tool or without
			int x = number(1), y = number(2), z = number(3), scale = 256;
			_vm->_room.project(x, y, z, scale);
			if (word[0] == "use")
				_vm->_toolInHand = number(4);
			_vm->_mouse = Common::Point(CLIP(x, 31, 609), CLIP(y, 31, 449));
			_vm->_clicked = !_vm->_controlsOff;
			debug("TEST %s: at %d %d on the screen", line.c_str(), x, y);
		} else if (word[0] == "skip") {
			// Goes ahead in what people are saying
			if (_vm->_talkStart)
				_vm->_talkStart -= number(1);
			if (number(1) >= 200000)
				_vm->_sound.stopSpeech();
		} else if (word[0] == "wait") {
			_wait = _vm->_now + number(1);
		} else if (word[0] == "place") {
			_vm->leaveTo(number(1), number(2));
			_next++;
			return;
		} else if (word[0] == "clue") {
			const int spot = CLIP<int>(number(1), 0, GameState::kSpots - 1);
			_vm->_state.clueAt[spot] = number(2);
			_vm->_state.clueFound[spot] = false;
		} else if (word[0] == "key") {
			// Shift goes "down" or "up". The others are pressed.
			if (word[1] == "shift")
				_vm->_shiftHeld = word[2] == "down";
			else
				_vm->_launcher.keys[word[1] == "enter" ? 2 : 1] = true;
		} else if (word[0] == "button") {
			_vm->_buttonDown = word[1] == "down";
		} else if (word[0] == "rightclick") {
			_vm->_rightClicked = true;
		} else if (word[0] == "chase") {
			// "follow" keeps the mouse on them, "skip" goes ahead without drawing, "won" and "lost" end it
			Chase *chase = _vm->_chase;
			if (!chase)
				fail(line);
			else if (word[1] == "follow")
				chase->follow(number(2));
			else if (number(1)) {
				// As the original's recorder does: so long, with a name, and "follow" or not
				debug("TEST chase %s: %s", word[2].c_str(), chase->describe().c_str());
				chase->follow(word.size() > 3);
				_wait = _vm->_now + number(1);
			} else if (word[1] == "skip")
				chase->skip(number(2));
			else if (word[1] == "won" || word[1] == "lost")
				chase->finish(word[1] == "won" ? Chase::kWon : Chase::kLost);
			else
				debug("TEST chase: %s", chase->describe().c_str());
			_next++;
			return;
		} else if (word[0] == "launcher") {
			const auto &game = _vm->_launcher;
			const Actor *a = _vm->_actors;
			debug("TEST launcher: %d %d %d, winner %d, stage %d, at %u: rows %d %d %d, tube %d %d", game.points[0], game.points[1], game.points[2], game.winner,
			      _vm->_state.gameRoomStage, _vm->_now, a[game.targets].x, a[game.targets + 4].x, a[game.targets + 8].x, a[game.tubes].p[0], a[game.tubes].p[7]);
		} else if (word[0] == "desk") {
			// Which picture, and all 25 tiles
			_vm->_state.pictureNumber = number(1);
			for (uint i = 0; i < ARRAYSIZE(_vm->_state.pictureTiles); i++)
				_vm->_state.pictureTiles[i] = word[2][i] - '0';
		} else if (word[0] == "at") {
			b.x = number(1);
			b.y = number(2);
			b.z = number(3);
			b.fall = 0;
			b.fallSpeed = 1;
		} else if (word[0] == "shot") {
			Common::DumpFile out;
			if (out.open(Common::Path(word[1] + ".bmp")))
				Image::writeBMP(out, _vm->_screen);
		} else if (word[0] == "say") {
			debug("TEST %s: place %d, Barbie at %d %d %d, facing %d, view %d %d %d %d", line.c_str() + 4, _vm->_place, b.x, b.y, b.z, b.p[8],
			      _vm->_room.view().left, _vm->_room.view().top, _vm->_room.view().right - 1, _vm->_room.view().bottom - 1);
		} else if (word[0] == "start") {
			// The engine has already looked at it
		} else if (word[0] == "photo") {
			_photo = word[1];
		} else if (word[0] == "type") {
			for (uint i = 5; i < line.size(); i++)
				_vm->_keys.push_back(line[i] == '<' ? (uint16)Common::KEYCODE_BACKSPACE : (byte)line[i]);
		} else if (word[0] == "give") {
			if (!_vm->_state.give(word[1], number(2)))
				fail(line);
		} else if (word[0] == "step") {
			_vm->_state.step = CLIP<int>(number(1), 0, GameState::kLastStep);
		} else if (word[0] == "set") {
			if (!set(word[1], number(2), number(3)))
				fail(line);
		} else if (word[0] == "save" || word[0] == "load") {
			const Common::Error result = word[0] == "save" ? _vm->saveGameState(number(1), "Test") : _vm->loadGameState(number(1));
			debug("TEST %s: %s", line.c_str(), result.getDesc().c_str());
			_next++;
			if (word[0] == "load")
				return;
			continue;
		} else if (word[0] == "state") {
			const GameState &s = _vm->_state;
			Common::String out = Common::String::format("'%s' step %d culprit %d news %d places", _vm->_playerName.c_str(), s.step, s.culprit, s.news);
			for (int p : s.places)
				out += Common::String::format(" %d", p);
			out += " clues";
			for (byte n : s.clues)
				out += Common::String::format(" %d", n);
			out += " suspects";
			for (byte n : s.suspects)
				out += Common::String::format(" %d", n);
			out += " tools";
			for (byte n : s.tools)
				out += Common::String::format(" %d", n);
			out += " spots";
			for (int i = 0; i < GameState::kSpots; i++) {
				if (s.clueAt[i] >= 0)
					out += Common::String::format(" %d:%d%s", i, s.clueAt[i], s.clueFound[i] ? "f" : "");
			}
			debug("TEST state %s", out.c_str());
			debug("TEST more: scene %d new %d portrait %d%d%d%d door %d becky %d piano %d balloon %d chase %d level %d talks %d %d %d last %d tune at %d path %d postcards %04x flown %d",
				s.scene, s.newGame, s.portraitPieces[0], s.portraitPieces[1], s.portraitPieces[2], s.portraitPieces[3], s.secretDoor, s.beckyTalked, s.pianoSolved,
				s.balloon, s.wonChase, s.chaseLevel, s.talks[0], s.talks[1], s.talks[2], s.lastSuspect, _vm->_tuneAt, _vm->_mazePath, s.postcards, s.balloonFlown);
		} else if (word[0] == "shuffles") {
			if (!checkShuffles(number(1)))
				fail(line);
		} else if (word[0] == "original") {
			// Only for the original game
		} else if (word[0] == "quit") {
			debug("TEST DONE");
			_vm->quitGame();
		} else {
			fail(line);
		}
		_next++;
	}
}

} // End of namespace DetectiveBarbie
