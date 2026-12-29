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

#ifndef DETECTIVEBARBIE_LINES_H
#define DETECTIVEBARBIE_LINES_H

#include "common/array.h"
#include "common/random.h"
#include "common/str.h"

namespace DetectiveBarbie {

class Sound;

/** The things people say while the player walks around. */
enum LineList {
	kSayChatter,        ///< Barbie, now and then
	kSayClueFound,
	kSayToolFound,
	kSayToolWorks,
	kSayWrongTool,
	kSayAboutClue,      ///< One for each clue, once it's no longer hot
	kSayPiano,          ///< The piano needs a tune
	kSayOpened,         ///< One for each thing that opens for good
	kSayRunaway,        ///< One for each place where someone runs off
	kSayLook,           ///< She sees something new
	kSayDesk,           ///< The front desk's puzzle needs its tile
	kSayDeskPicture,    ///< The same, once she knows where to look
	kSayDeskPuzzle,     ///< It has its tile
	kSayGazebo,         ///< The gazebo needs a flower
	kSayGlobe,          ///< The lighthouse's lock is open
	kSayBeckyHello,     ///< Becky
	kSayBeckyReply,     ///< Barbie
	kSayBeckyTalk,      ///< The two in turn
	kSayHarryScores,    ///< Harry, when he hits something
	kSayRacersStart,    ///< Before the beach racers go. The second one is only for a real chase
	kSayBoatsStart,
	kSayGlidersStart,   ///< Practice has only the second one
	kSayRacersJump,     ///< In practice
	kSayBoatsJump,
	kSayGliderFriend,   ///< The one she practices with
	kLineLists
};

/** Says lines one after another, with a pause between them. */
class Lines {
public:
	Lines(Sound &sound, Common::RandomSource &random);

	/** The next line of a list, once everything before it is said. */
	void say(LineList list);
	void say(LineList list, int line);
	/** Says one of the list again and again, with a random wait of milliseconds between. */
	void repeat(LineList list, int least, int most);
	void stopRepeating(LineList list);
	bool isWaiting(LineList list) const;

	bool isTalking() const { return _talking || !_queue.empty(); }

	/** While people talk to each other, nothing here is said. */
	void pause();
	void resume(uint32 now);
	void clear();
	void update(uint32 now);

private:
	struct Line {
		LineList list;
		Common::String file;
	};
	struct {
		int next = 0;
		uint32 due = 0;
		int least = 0, most = 0;
	} _lists[kLineLists];
	Line take(LineList list);
	void start(const Line &line);

	Sound &_sound;
	Common::RandomSource &_random;
	Common::Array<Line> _queue;
	bool _paused = true, _talking = false;
	int _saying = -1;
	uint32 _quietUntil = 0;
};

} // End of namespace DetectiveBarbie

#endif
