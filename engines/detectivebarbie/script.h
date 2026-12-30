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

#ifndef DETECTIVEBARBIE_SCRIPT_H
#define DETECTIVEBARBIE_SCRIPT_H

#include "common/fs.h"
#include "common/str-array.h"

namespace DetectiveBarbie {

class DetectiveBarbieEngine;

/**
 * Plays the game from a text file, to test it without anyone at the screen. Set
 * test_script to the file in the game's settings. One command a line:
 *
 *   mouse x y        move the pointer
 *   click x y        move it there and click
 *   touch x y z      click on something in the room, where it's seen now
 *   use x y z tool   the same, with a tool in hand
 *   wait ms
 *   skip ms          go ahead in what people are saying
 *   until x|z <|> n  wait for Barbie to get there, for a minute at most
 *   walk x z         point where she should go until she's there, or on her way out
 *   until free       wait until nobody talks
 *   place n e        go to a place, by an entrance
 *   at x y z         put Barbie there
 *   arrive n         wait for a place, for a minute at most
 *   shot name        save the screen as name.bmp
 *   say text         write text and Barbie's place to the log
 *   start signin     as the first line: start at the sign-in screen, not in the lobby
 *   start movies     the same, from the logos on, and with every movie
 *   type text        type on the keyboard. < is backspace
 *   intro            wait for the library after the sign-in
 *   give clue|suspect|tool n
 *   step n           go to a step of the story
 *   set what n [m]   change something else in it. See set()
 *   save n, load n   a ScummVM slot
 *   state            write the story to the log
 *   photo name       the picture to import into the scrapbook, from the script's folder
 *   shuffles n       shuffle n new games, and check that each can be solved
 *   quit
 */
class TestScript {
public:
	TestScript(DetectiveBarbieEngine *vm);

	bool active() const { return _next < _lines.size(); }
	bool startsAtSignIn() const { return active() && _lines[_next].hasPrefix("start "); }
	/** Tests don't wait for movies unless they're about them. */
	bool skipsMovies() const { return active() && !_movies; }
	void run();
	/** The file to import into the scrapbook. */
	Common::FSNode photo() const;
	/** Saves what would have been printed. */
	void keepPage(const Graphics::ManagedSurface &page);

private:
	void findWay(const Common::Point &goal);
	void fail(const Common::String &line);
	bool checkShuffles(int count);
	bool set(const Common::String &what, int number, int value);

	DetectiveBarbieEngine *_vm;
	Common::StringArray _lines;
	uint _next = 0;
	int _pages = 0;
	Common::String _photo;
	Common::Array<Common::Point> _way; ///< Where to walk, the last one first
	uint32 _wait = 0, _giveUp = 0;
	bool _movies = false;
	bool _winChases = false;       ///< Every chase, as soon as it starts
};

} // End of namespace DetectiveBarbie

#endif
