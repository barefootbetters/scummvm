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


#include "common/debug.h"
#include "detectivebarbie/lines.h"
#include "detectivebarbie/sound.h"

namespace DetectiveBarbie {

static const char *const kChatter[] = {
	"d2x319", "d2x320", "d2x220", "d2x321", "d2x221", "d2x322", "d2x323", "d2x222", "d2x223", "d2x324", "d2x325", "d2x326",
	"d2x228", "d2x229", "d2x327", "d2x328"
};
static const char *const kClueFound[] = { "d2x793", "d2x794", "d2x795" };
static const char *const kToolFound[] = {
	"d2x230", "d2x231", "d2x232", "d2x233", "d2x234", "d2x235", "d2x236", "d2x237", "d2x238", "d2x239"
};
static const char *const kToolWorks[] = {
	"d2x254", "d2x255", "d2x256", "d2x257", "d2x258", "d2x259", "d2x260", "d2x261", "d2x262", "d2x263", "d2x264", "d2x265", "d2x266"
};
static const char *const kWrongTool[] = {
	"d2x267", "d2x268", "d2x269", "d2x270", "d2x271", "d2x272", "d2x273", "d2x274", "d2x275"
};
static const char *const kAboutClue[] = {
	"d2x246", "d2x246", "d2x246", "d2x252", "d2x243", "d2x243", "d2x243", "d2x243", "d2x243", "d2x249", "d2x249", "d2x249",
	"d2x249", "d2x249", "d2x244", "d2x244", "d2x244", "d2x244", "d2x248", "d2x253", "d2x247", "d2x247", "d2x247", "d2x247",
	"d2x247", "d2x250", "d2x250", "d2x250", "d2x250", "d2x250", "d2x251", "d2x241", "d2x241", "d2x241", "d2x242", "d2x242",
	"d2x242", "d2x242", "d2x242", "d2x245", "d2x245", "d2x245", "d2x240", "d2x240", "d2x240", "d2x240", "d2x240", "d2x248",
	"d2x248", "d2x248"
};
static const char *const kPiano[] = { "d2x102", "d2x103" };
static const char *const kOpened[] = { "d2x786", "d2x787", "d2x788", "d2x789", "d2x790", "d2x791", "d2x792" };
static const char *const kRunaway[] = { "d2x368", "d2x370", "d2x371" };
static const char *const kLook[] = { "d2x296", "d2x297", "d2x298", "d2x299", "d2x300" };
static const char *const kDesk[] = { "d2x33", "d2x38", "d2x35", "d2x39", "d2x36" };
static const char *const kDeskPicture[] = { "d2x32", "d2x33", "d2x34", "d2x38", "d2x35", "d2x39", "d2x36" };
static const char *const kDeskPuzzle[] = { "d2x37", "d2x40", "d2x41", "d2x42" };
static const char *const kGazebo[] = { "d2x58", "d2x59", "d2x60" };
static const char *const kGlobe[] = { "d2x80", "d2x81", "d2x82" };
static const char *const kBeckyHello[] = { "bd2x743", "bd2x744", "bd2x745", "bd2x746", "bd2x747" };
static const char *const kBeckyReply[] = { "d2x753", "d2x754", "d2x755", "d2x756", "d2x757" };
static const char *const kBeckyTalk[] = {
	"d2x734", "bd2x735", "d2x736", "bd2x737", "d2x738", "bd2x739", "d2x740", "bd2x741"
};

static const char *const kHarryScores[] = { "bd2x769", "bd2x770", "bd2x771", "bd2x772", "bd2x773" };

static const char *const kRacersStart[] = { "d2x417", "d2x417b" };
static const char *const kBoatsStart[] = { "d2x416" };
static const char *const kGlidersStart[] = { "d2x415a", "d2x415", "d2x415b" };
static const char *const kRacersJump[] = {
	"bd2x958", "d2x975", "bd2x950", "bd2x954", "d2x976", "bd2x951", "bd2x955", "d2x977", "bd2x952", "d2x978", "bd2x956", "bd2x957",
	"bd2x953", "d2x979", "bd2x959", "bd2x960"
};
static const char *const kBoatsJump[] = {
	"d2x980", "bd2x964", "d2x981", "bd2x965", "d2x982", "bd2x966", "d2x983", "bd2x967", "d2x984", "bd2x963"
};
static const char *const kGliderFriend[] = {
	"bd2x958", "d2x980", "bd2x950", "bd2x954", "d2x982", "bd2x951", "bd2x955", "d2x977", "bd2x952", "d2x978", "bd2x956", "bd2x957",
	"bd2x953", "d2x979", "bd2x959", "bd2x960"
};

static const struct {
	const char *const *files;
	int count;
} kFiles[kLineLists] = {
	{ kChatter, ARRAYSIZE(kChatter) },
	{ kClueFound, ARRAYSIZE(kClueFound) },
	{ kToolFound, ARRAYSIZE(kToolFound) },
	{ kToolWorks, ARRAYSIZE(kToolWorks) },
	{ kWrongTool, ARRAYSIZE(kWrongTool) },
	{ kAboutClue, ARRAYSIZE(kAboutClue) },
	{ kPiano, ARRAYSIZE(kPiano) },
	{ kOpened, ARRAYSIZE(kOpened) },
	{ kRunaway, ARRAYSIZE(kRunaway) },
	{ kLook, ARRAYSIZE(kLook) },
	{ kDesk, ARRAYSIZE(kDesk) },
	{ kDeskPicture, ARRAYSIZE(kDeskPicture) },
	{ kDeskPuzzle, ARRAYSIZE(kDeskPuzzle) },
	{ kGazebo, ARRAYSIZE(kGazebo) },
	{ kGlobe, ARRAYSIZE(kGlobe) },
	{ kBeckyHello, ARRAYSIZE(kBeckyHello) },
	{ kBeckyReply, ARRAYSIZE(kBeckyReply) },
	{ kBeckyTalk, ARRAYSIZE(kBeckyTalk) },
	{ kHarryScores, ARRAYSIZE(kHarryScores) },
	{ kRacersStart, ARRAYSIZE(kRacersStart) },
	{ kBoatsStart, ARRAYSIZE(kBoatsStart) },
	{ kGlidersStart, ARRAYSIZE(kGlidersStart) },
	{ kRacersJump, ARRAYSIZE(kRacersJump) },
	{ kBoatsJump, ARRAYSIZE(kBoatsJump) },
	{ kGliderFriend, ARRAYSIZE(kGliderFriend) }
};

Lines::Lines(Sound &sound, Common::RandomSource &random) : _sound(sound), _random(random) {
	_lists[kSayChatter].least = 20000;
	_lists[kSayChatter].most = 60000;
}

Lines::Line Lines::take(LineList list) {
	const int n = _lists[list].next;
	_lists[list].next = (n + 1) % kFiles[list].count;
	return { list, kFiles[list].files[n] };
}

void Lines::say(LineList list) {
	enum { kMostWaiting = 20 };
	if (_queue.size() < kMostWaiting)
		_queue.push_back(take(list));
}

void Lines::say(LineList list, int line) {
	if (line >= 0 && line < kFiles[list].count)
		_queue.push_back({ list, kFiles[list].files[line] });
}

void Lines::repeat(LineList list, int least, int most) {
	_lists[list].least = least;
	_lists[list].most = most;
	_lists[list].due = 1;
}

void Lines::stopRepeating(LineList list) {
	_lists[list].due = 0;
	for (uint i = _queue.size(); i-- > 0;) {
		if (_queue[i].list == list)
			_queue.remove_at(i);
	}
	if (_talking && _saying == list)
		_sound.stopSpeech();
}

bool Lines::isWaiting(LineList list) const {
	if (_talking && _saying == list)
		return true;
	for (const Line &line : _queue) {
		if (line.list == list)
			return true;
	}
	return false;
}

void Lines::pause() {
	if (_talking)
		_sound.stopSpeech();
	_talking = false;
	_paused = true;
}

void Lines::resume(uint32 now) {
	_paused = false;
	_lists[kSayChatter].due = now + _random.getRandomNumberRng(_lists[kSayChatter].least, _lists[kSayChatter].most);
}

void Lines::clear() {
	pause();
	_queue.clear();
	for (auto &list : _lists)
		list.due = 0;
}

void Lines::start(const Line &line) {
	debug(1, "Says %s", line.file.c_str());
	_sound.playSpeech((line.file + ".wpk").c_str());
	_saying = line.list;
	_talking = true;
}

void Lines::update(uint32 now) {
	enum { kGap = 1000 };
	if (_paused || _sound.isTalking())
		return;
	if (_talking) {
		_talking = false;
		_quietUntil = now + kGap;
	}
	if (now < _quietUntil)
		return;
	if (!_queue.empty()) {
		start(_queue.remove_at(0));
		return;
	}
	for (int i = 0; i < kLineLists; i++) {
		if (_lists[i].due && now >= _lists[i].due) {
			_lists[i].due = now + _random.getRandomNumberRng(_lists[i].least, _lists[i].most);
			start(take((LineList)i));
			return;
		}
	}
}

} // End of namespace DetectiveBarbie
