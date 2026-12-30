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
#include "common/system.h"
#include "engines/metaengine.h"
#include "common/savefile.h"
#include "detectivebarbie/screens/screen.h"

namespace DetectiveBarbie {

/** What can be clicked, in the order the game checks it. */
enum Zone {
	kZonePrevClue, kZoneNextClue, kZonePrevSuspect, kZoneNextSuspect, kZonePrevTool, kZoneNextTool,
	kZoneClues, kZoneSuspects, kZoneTools, kZoneClues2, kZoneSuspects2, kZoneTools2,
	kZoneSave, kZoneLoad, kZoneHelp, kZoneClose, kZoneQuit, kZoneNewGame, kZoneCredits,
	kZoneCount
};

static const struct {
	Common::Rect area;
	int x, y, sprite;              ///< What it looks like when pressed. No sprite is -1
} kZones[kZoneCount] = {
	{ Common::Rect(305, 94, 376, 137), 340, 114, 3 },
	{ Common::Rect(493, 94, 561, 137), 526, 114, 6 },
	{ Common::Rect(305, 203, 376, 245), 341, 223, 9 },
	{ Common::Rect(493, 203, 561, 245), 525, 224, 12 },
	{ Common::Rect(305, 304, 376, 347), 341, 326, 15 },
	{ Common::Rect(493, 304, 561, 347), 526, 327, 18 },
	{ Common::Rect(324, 72, 530, 154), 0, 0, -1 },
	{ Common::Rect(324, 183, 530, 266), 0, 0, -1 },
	{ Common::Rect(324, 282, 530, 362), 0, 0, -1 },
	{ Common::Rect(428, 72, 530, 171), 0, 0, -1 },
	{ Common::Rect(324, 167, 426, 266), 0, 0, -1 },
	{ Common::Rect(428, 282, 530, 380), 0, 0, -1 },
	{ Common::Rect(313, 368, 364, 400), 0, 0, -1 },
	{ Common::Rect(375, 368, 426, 400), 0, 0, -1 },
	{ Common::Rect(538, 44, 557, 63), 547, 53, 24 },
	{ Common::Rect(557, 43, 594, 80), 575, 61, 21 },
	{ Common::Rect(114, 425, 182, 459), 148, 441, 34 },
	{ Common::Rect(460, 425, 526, 459), 492, 441, 36 },
	{ Common::Rect(584, 427, 611, 454), 596, 439, 40 }
};

static const Common::Rect kView(70, 78, 275, 390);
static const Common::Rect kPrinter(85, 341, 138, 383);
static const Common::Rect kUseIt(202, 341, 259, 373);
static const Common::Rect kAnswers(197, 238, 445, 308);
static const Common::Rect kStatic(172, 76, 296, 244);

/** The top of each saved game's row. */
static const int kSlotTops[] = { 112, 172, 231, 291, 350 };
enum { kSlotHeight = 30, kFirstSaveSlot = 1 }; ///< ScummVM keeps slot 0 for its autosave

/** What the computer says. */
enum {
	kSaySuspects = 0, kSayClues = 1, kSayHelp = 3, kSayTools = 4, kSayLoad = 10, kSaySave = 12, kSaySaveFull = 14,
	kSaySaveBeforeQuit = 16, kSaySaveBeforeNew = 17, kSayQuit = 18, kSayNewGame = 19, kSaySignInLoad = 20
};

static const char *const kLines[] = {
	"bd2x301", "bd2x302", "bd2x303", "bd2x304", "bd2x305", "d2x306", "d2x307", "d2x308", "d2x309", "d2x310", "bd2x311",
	"bd2x312", "bd2x313", "bd2x314", "bd2x315", "bd2x316", "d2x317", "d2x318", "quitting", "restart", "signincc"
};

/** The recordings for each clue: when it's cold, and Barbie and Becky when it's hot. */
static const struct {
	int cold, barbie, becky;
} kClueLines[GameState::kClues] = {
	{ 246, 145, 195 }, { 246, 146, 196 }, { 246, 147, 197 }, { 252, 168, 218 }, { 243, 133, 183 },
	{ 243, 134, 184 }, { 243, 135, 185 }, { 243, 136, 186 }, { 243, 137, 187 }, { 249, 157, 207 },
	{ 249, 158, 208 }, { 249, 159, 209 }, { 249, 160, 210 }, { 249, 161, 211 }, { 244, 138, 188 },
	{ 244, 139, 189 }, { 244, 140, 190 }, { 244, 141, 191 }, { 248, 156, 206 }, { 253, 169, 219 },
	{ 247, 148, 198 }, { 247, 149, 199 }, { 247, 150, 200 }, { 247, 151, 201 }, { 247, 152, 202 },
	{ 250, 162, 212 }, { 250, 163, 213 }, { 250, 164, 214 }, { 250, 165, 215 }, { 250, 166, 216 },
	{ 251, 167, 217 }, { 241, 126, 175 }, { 241, 127, 176 }, { 241, 128, 177 }, { 242, 129, 178 },
	{ 242, 130, 179 }, { 242, 0, 180 }, { 242, 131, 181 }, { 242, 132, 182 }, { 245, 142, 192 },
	{ 245, 143, 193 }, { 245, 144, 194 }, { 240, 121, 170 }, { 240, 122, 171 }, { 240, 123, 172 },
	{ 240, 124, 173 }, { 240, 125, 174 }, { 248, 153, 203 }, { 248, 154, 204 }, { 248, 155, 205 }
};

Computer::Computer(DetectiveBarbieEngine *vm, bool fromSignIn)
	: FlatScreen(vm, fromSignIn ? "signincc.c16" : "cc.c16", "ccspr.s16"), _fromSignIn(fromSignIn), _saved(fromSignIn) {
	enum { kSlotBar = 259, kWave = 55 };
	_slotBar.sprites = _wave.sprites = &_sprites;
	_slotBar.show(kSlotBar);
	_wave.show(kWave);
	_wave.x = 170;
	_wave.y = 339;
	_items = !fromSignIn;
	readSlots();
}

void Computer::readSlots() {
	static const char *const kDays[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
	static const char *const kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	for (int i = 0; i < kSlots; i++) {
		_slots[i] = Slot();
		Common::ScopedPtr<Common::InSaveFile> file(g_system->getSavefileManager()->openForLoading(_vm->getSaveStateName(kFirstSaveSlot + i)));
		ExtendedSavegameHeader header;
		if (!file || !MetaEngine::readSavegameHeader(file.get(), &header))
			continue;
		uint16 year;
		uint8 month, day, hour, minute;
		MetaEngine::decodeSavegameDate(&header, year, month, day);
		MetaEngine::decodeSavegameTime(&header, hour, minute);
		month = CLIP<int>(month, 1, 12);
		static const byte kShift[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
		const int y = month < 3 ? year - 1 : year;
		const int weekday = (y + y / 4 - y / 100 + y / 400 + kShift[month - 1] + day) % 7;
		_slots[i].used = true;
		_slots[i].name = header.description;
		_slots[i].date = Common::String::format("%s, %s %d, %d:%02d%s", kDays[weekday], kMonths[month - 1], day,
		                                        hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "AM" : "PM");
	}
}

void Computer::say(int line) {
	_sound.playSpeech(Common::String::format("%s.wpk", kLines[line]).c_str());
}

void Computer::close(Result result) {
	_result = result;
	_finished = true;
}

Computer::Result Computer::run() {
	enum { kOpeningLines = 5, kFirstOpeningLine = 291 };
	_state.news = false;
	if (_fromSignIn) {
		_mode = kLoad;
	} else {
		_sound.playSpeech(Common::String::format("d2x%d.wpk", kFirstOpeningLine + _vm->_computerOpened).c_str());
		_vm->_computerOpened = (_vm->_computerOpened + 1) % kOpeningLines;
	}
	show();
	if (_fromSignIn)
		say(kSaySignInLoad);
	while (!_finished && frame()) {
		Common::Point at;
		if (takeClick(at))
			click(at);
	}
	hide();
	_sound.stopSpeech();
	return closing() && !_finished ? kClosed : _result;
}

// ---- Drawing ----

void Computer::draw() {
	static const int kFrames[] = { -1, 45, 49, 51, 53, 47 };
	enum {
		kClueSprites = 93, kSuspectSprites = 194, kSuspectSmall = 238, kToolSprites = 215,
		kPrinterSprite = 30, kUseItSprite = 42, kTextMiddle = 208, kTextY = 341
	};
	if (kFrames[_mode] >= 0)
		drawSprite(kFrames[_mode], 172, 234);

	const bool clue = !_state.clues.empty(), suspect = !_state.suspects.empty(), tool = !_state.tools.empty();
	if (_mode == kClues && clue) {
		drawSprite(_state.clues[_state.selectedClue] * 2 + kClueSprites, 172, 233);
		const bool hot = _state.isHot(_state.selectedClue);
		const char *words = hot ? "CLUE IS HOT!" : "Cold Clue";
		_vm->_text.draw(_vm->_screen, kFontClue, words, kTextMiddle - _vm->_text.width(kFontClue, words) / 2, kTextY,
		                hot ? 255 : 0, hot ? 0 : 255, hot ? 0 : 255);
	} else if (_mode == kSuspects && suspect) {
		drawSprite(_state.suspects[_state.selectedSuspect] * 2 + kSuspectSprites, 165, 233);
	} else if (_mode == kTools && tool) {
		drawSprite(_state.tools[_state.selectedTool] * 2 + kToolSprites, 172, 233);
	}
	if ((_mode == kClues && clue) || _mode == kTools) {
		Actor printer;
		printer.sprites = &_sprites;
		printer.x = 112;
		printer.y = 356;
		printer.show(kPrinterSprite);
		if (_printing)
			printer.step();
		drawActor(printer);
	}
	if (_mode == kTools && tool && !_state.toolUsed[_state.selectedTool])
		drawSprite(kUseItSprite, 230, 356);

	if (_items) {
		if (clue)
			drawSprite(_state.clues[_state.selectedClue] * 2 + kClueSprites, 433, 112, 89);
		if (suspect)
			drawSprite(_state.suspects[_state.selectedSuspect] * 2 + kSuspectSmall, 429, 222);
		if (tool)
			drawSprite(_state.tools[_state.selectedTool] * 2 + kToolSprites, 433, 323, 91);
	}

	if (_mode == kSave || _mode == kLoad) {
		enum { kBar = 259, kBarX = 171, kTextX = 77, kStepTime = 250 };
		if (_vm->_now > _slotStep) {
			_slotStep = _vm->_now + kStepTime;
			_slotBar.step();
		}
		for (int i = 0; i < kSlots; i++) {
			const int y = kSlotTops[i] + 15;
			if (i == _slot) {
				_slotBar.x = kBarX;
				_slotBar.y = y;
				drawActor(_slotBar);
			} else {
				drawSprite(kBar, kBarX, y);
			}
			_vm->_text.draw(_vm->_screen, kFontSaveName, _slots[i].name, kTextX, kSlotTops[i] + 1, 247, 9, 255);
			_vm->_text.draw(_vm->_screen, kFontSaveDate, _slots[i].date, kTextX, kSlotTops[i] + 15, 255, 0, 255);
		}
	}

	if (_playingWave)
		drawActor(_wave);
	if (_pressed >= 0)
		drawSprite(kZones[_pressed].sprite, kZones[_pressed].x, kZones[_pressed].y);
	if (_question != kNoQuestion) {
		enum { kQuestionSprite = 88 };
		Actor box;
		box.sprites = &_sprites;
		box.show(kQuestionSprite);
		box.x = 320;
		box.y = 240;
		for (int i = 0; i <= _answer; i++)
			box.step();
		drawActor(box);
	}
	if (_friendShown) {
		enum { kFriend = 264, kFriendBlink = 267, kFriendMouths = 270, kBlinkTime = 100 };
		drawSprite(kFriend, 234, 160);
		const uint32 now = g_system->getMillis();
		if (now > _blink)
			drawSprite(kFriendBlink, 234, 160);
		if (now > _blink + kBlinkTime)
			_blink = now + 2000 + _vm->_random.getRandomNumber(2999);
		const int mouth = _friendLips.mouth(_friendTalk, now);
		if (mouth >= 0)
			drawSprite(kFriendMouths + mouth * 2, 234, 160);
	}
}

// Television static: short runs of bytes that count up, with gaps
void Computer::drawOver() {
	if (!_static)
		return;
	const int size = kStatic.width() * 2;
	const int total = size * kStatic.height();
	auto put = [&](int at, byte value) {
		((byte *)_vm->_screen.getBasePtr(kStatic.left, kStatic.top + at / size))[at % size] = value;
	};
	for (int at = 0; at < total;) {
		byte value = _vm->_random.getRandomNumber(255);
		const byte change = _vm->_random.getRandomNumber(254);
		if (_static < 100)
			at += _vm->_random.getRandomNumber(99 - _static);
		for (int n = _vm->_random.getRandomNumber(_static - 1) + 1; n && at < total; n--, at++, value += change)
			put(at, value);
	}
}

// ---- Clicks ----

void Computer::press(int zone, int ms) {
	if (kZones[zone].sprite >= 0)
		_pressed = zone;
	wait(ms);
	_pressed = -1;
	_vm->_clicked = false;
}

void Computer::ask(Question question) {
	_question = question;
	_answer = -1;
	if (question == kAskQuit)
		say(_saved ? kSayQuit : kSaySaveBeforeQuit);
	else
		say(_saved ? kSayNewGame : kSaySaveBeforeNew);
}

// Until the game is saved, the question is whether to save it first
void Computer::answer(bool yes) {
	const Question question = _question;
	_answer = yes ? 0 : 1;
	wait(150);
	_question = kNoQuestion;
	if (_saved == yes) {
		close(question == kAskQuit ? kQuit : kNewGame);
	} else if (yes) {
		_before = _mode;
		openSave();
	} else {
		_sound.stopSpeech();
		if (_fromSignIn)
			say(kSaySignInLoad);
	}
}

void Computer::openSave() {
	_mode = kSave;
	_slot = 0;
	while (_slot < kSlots && _slots[_slot].used)
		_slot++;
	if (_slot == kSlots)
		_slot = kNoSlot;
	say(_slot == kNoSlot ? kSaySaveFull : kSaySave);
}

void Computer::clickSlot(const Common::Point &at) {
	int slot = 0;
	while (slot < kSlots && (at.y < kSlotTops[slot] || at.y >= kSlotTops[slot] + kSlotHeight))
		slot++;
	if (slot == kSlots)
		return;
	if (_mode == kLoad) {
		if (_slots[slot].used)
			loadSlot(slot);
	} else if (slot != _slot) {
		// They fill up from the top
		if (!slot || _slots[slot - 1].used) {
			_slot = slot;
			say(kSaySave);
		}
	} else {
		const Common::Error result = _vm->saveGameState(kFirstSaveSlot + slot, Names::display(_vm->_playerName));
		if (result.getCode() == Common::kNoError) {
			_saved = true;
			_sound.playEffect("gensel2.wav");
			readSlots();
		} else {
			warning("The game wasn't saved: %s", result.getDesc().c_str());
		}
		wait(1500);
		_mode = _before;
	}
}

void Computer::loadSlot(int slot) {
	_slot = slot;
	const Common::Error result = _vm->loadGameState(kFirstSaveSlot + slot);
	if (result.getCode() != Common::kNoError) {
		warning("The game wasn't loaded: %s", result.getDesc().c_str());
		return;
	}
	_items = false;
	_vm->_leaving = false;       // This screen closes by itself
	_vm->sayName(_vm->_playerName);
	wait(1000);
	close(kLoaded);
}

// Only saved games work here, since there's no game yet
void Computer::clickSignInLoad(const Common::Point &at) {
	if (kZones[kZoneQuit].area.contains(at)) {
		_question = kAskQuit;
		_answer = -1;
		say(kSayQuit);
	} else if (kZones[kZoneCredits].area.contains(at)) {
		press(kZoneCredits, 250);
		credits();
		say(kSaySignInLoad);
	} else if (kZones[kZoneClose].area.contains(at)) {
		press(kZoneClose, 250);
		close(kClosed);
	}
}

void Computer::print() {
	Graphics::ManagedSurface page;
	const int number = _mode == kClues ? _state.clues[_state.selectedClue] : _state.tools[_state.selectedTool];
	_printing = true;
	wait(100);
	if (_vm->loadPage(Common::Path(Common::String::format("%s%03d.bmp", _mode == kClues ? "cluep" : "toolp", number + 1)), page))
		_vm->print(page);
	_printing = false;
}

void Computer::click(const Common::Point &at) {
	if (_question != kNoQuestion) {
		if (kAnswers.contains(at))
			answer(at.x < 320);
		return;
	}
	if (_mode == kSave || _mode == kLoad) {
		if (kView.contains(at))
			clickSlot(at);
		else if (_fromSignIn)
			clickSignInLoad(at);
		else
			_mode = _before;
		return;
	}
	if (_mode == kTools && !_state.tools.empty() && !_state.toolUsed[_state.selectedTool] && kUseIt.contains(at)) {
		_vm->_toolInHand = _state.tools[_state.selectedTool];
		wait(150);
		close(kUseTool);
		return;
	}
	if (kPrinter.contains(at) && ((_mode == kClues && !_state.clues.empty()) || _mode == kTools))
		return print();
	if (kView.contains(at)) {
		play();
		return;
	}

	int zone = 0;
	while (zone < kZoneCount && !kZones[zone].area.contains(at))
		zone++;
	auto step = [&](uint &selected, uint count, int by) {
		if ((int)selected + by >= 0 && selected + by < count)
			selected += by;
		press(zone, 150);
	};
	auto view = [&](Mode mode, bool any, int line) {
		if (_mode != mode && any)
			say(line);
		_mode = mode;
	};
	switch (zone) {
	case kZonePrevClue:
	case kZoneNextClue:
		step(_state.selectedClue, _state.clues.size(), zone == kZoneNextClue ? 1 : -1);
		break;
	case kZonePrevSuspect:
	case kZoneNextSuspect:
		step(_state.selectedSuspect, _state.suspects.size(), zone == kZoneNextSuspect ? 1 : -1);
		break;
	case kZonePrevTool:
	case kZoneNextTool:
		step(_state.selectedTool, _state.tools.size(), zone == kZoneNextTool ? 1 : -1);
		break;
	case kZoneClues:
	case kZoneClues2:
		view(kClues, !_state.clues.empty(), kSayClues);
		break;
	case kZoneSuspects:
	case kZoneSuspects2:
		view(kSuspects, !_state.suspects.empty(), kSaySuspects);
		break;
	case kZoneTools:
	case kZoneTools2:
		view(kTools, !_state.tools.empty(), kSayTools);
		break;
	case kZoneSave:
		openSave();
		break;
	case kZoneLoad:
		_mode = kLoad;
		_slot = kNoSlot;
		say(kSayLoad);
		break;
	case kZoneHelp:
		say(kSayHelp);
		press(zone, 250);
		break;
	case kZoneClose:
		press(zone, 500);
		close(kClosed);
		break;
	case kZoneQuit:
		press(zone, 150);
		ask(kAskQuit);
		break;
	case kZoneNewGame:
		press(zone, 150);
		ask(kAskNewGame);
		break;
	case kZoneCredits:
		press(zone, 250);
		credits();
		break;
	default:
		break;
	}
}

// ---- The view ----

void Computer::play() {
	if (_mode == kClues && !_state.clues.empty()) {
		if (_state.isHot(_state.selectedClue))
			playHotClue();
		else
			_sound.playSpeech(Common::String::format("d2x%d.wpk", kClueLines[_state.clues[_state.selectedClue]].cold).c_str());
	} else if (_mode == kSuspects && !_state.suspects.empty()) {
		playSuspect();
	} else if (_mode == kTools && !_state.tools.empty()) {
		playTool();
	}
}

void Computer::playSuspect() {
	static const char *const kTalks[] = { "hcs1", "hcs2", "lcs1", "lcs2", "mcs1", "mcs2", "pcs1", "pcs2", "zcs1", "zcs2" };
	enum { kWaveStep = 50 };
	const uint talk = MIN<uint>(_state.suspects[_state.selectedSuspect], ARRAYSIZE(kTalks) - 1);
	_sound.playSpeech(Common::String::format("%s.wpk", kTalks[talk]).c_str());
	_playingWave = true;
	_pointer = false;
	while (_sound.isTalking() && wait(kWaveStep, true))
		_wave.step();
	_sound.stopSpeech();
	_playingWave = false;
	_pointer = true;
	_vm->_mouse = Common::Point(320, 240);
	g_system->warpMouse(320, 240);
}

void Computer::playTool() {
	static const char *const kToolLines[] = {
		"key", "gear", "crystal", "flower", "keyls", "key2", "spoke", "ballroom", "frontdsk", "gazebo", "book", "lighths"
	};
	// A torn picture's line is about the place in it
	static const byte kPictureLines[] = { 7, 8, 11, 9 };
	const uint tool = _state.tools[_state.selectedTool];
	uint line = tool;
	if (tool >= kToolPicture1 && tool <= kToolPicture3) {
		const int step = tool == kToolPicture1 ? 1 : tool == kToolPicture2 ? 3 : 4;
		const int picture = CLIP(_state.places[step] - 2, 0, 3);
		_state.pictureHeard[picture] = true;
		line = kPictureLines[picture];
	}
	if (line < ARRAYSIZE(kToolLines))
		_sound.playSpeech(Common::String::format("%s.wpk", kToolLines[line]).c_str());
}

// Barbie calls Becky, who knows where a hot clue leads
void Computer::playHotClue() {
	const auto &lines = kClueLines[_state.clues[_state.selectedClue]];
	enum { kStaticTime = 30 };
	_pointer = false;
	if (lines.barbie)
		_sound.playSpeech(Common::String::format("d2x%d.wpk", lines.barbie).c_str());
	if (waitForSpeech()) {
		_friendShown = true;
		_blink = g_system->getMillis() + 2000;
		_sound.playEffect("tuningin.wav");
		for (_static = 100; _static; _static -= 10)
			wait(kStaticTime);
		const Common::String name = Common::String::format("bd2x%d", lines.becky);
		_friendLips.load(Common::Path(name + ".lip"));
		_sound.playSpeech((name + ".wpk").c_str());
		_friendTalk = g_system->getMillis();
		waitForSpeech();
		_friendTalk = 0;
		_sound.playEffect("tuningin.wav");
		for (_static = 10; _static < 100; _static += 10)
			wait(kStaticTime);
		_static = 0;
		_friendShown = false;
	}
	_pointer = true;
	_vm->_mouse = Common::Point(320, 240);
	g_system->warpMouse(320, 240);
	_vm->_clicked = false;
}

namespace {

class Credits : public FlatScreen {
public:
	Credits(DetectiveBarbieEngine *vm) : FlatScreen(vm, "mcredits.c16", "ccspr.s16") {
		_pointer = false;
	}

	void run() {
		show();
		wait(8000, true);
		hide();
		setBackground("gcredits.c16");
		if (!closing()) {
			show();
			wait(9000, true);
			hide();
		}
	}
};

} // End of anonymous namespace

void Computer::credits() {
	_sound.stopSpeech();
	hide();
	Credits(_vm).run();
	if (!closing())
		show();
}

} // End of namespace DetectiveBarbie
