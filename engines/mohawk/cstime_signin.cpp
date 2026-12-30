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

#include "mohawk/cstime_signin.h"
#include "mohawk/cstime.h"
#include "mohawk/cstime_ui.h"
#include "mohawk/cstime_view.h"
#include "mohawk/cursors.h"
#include "mohawk/resource.h"
#include "mohawk/sound.h"

#include "common/file.h"
#include "common/savefile.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/textconsole.h"

#include "graphics/font.h"

namespace Mohawk {

// The original compares names without case: it takes 0x20 off every
// character from '[' up.
static char upperChar(char c) {
	return (c >= 'a' && c <= 'z') ? c - 0x20 : c;
}

static int compareNames(const Common::String &a, const Common::String &b) {
	for (uint i = 0; i < a.size() && i < b.size(); i++) {
		char ca = upperChar(a[i]);
		char cb = upperChar(b[i]);
		if (ca != cb)
			return ca < cb ? -1 : 1;
	}
	if (a.size() == b.size())
		return 0;
	return a.size() < b.size() ? -1 : 1;
}

CSTimePlayer::CSTimePlayer() {
	memset(name, 0, sizeof(name));
	// As the original's record constructor (0x453320) sets them.
	static const int16 defaultOptions[kCSTimePlayerOptions] = { 0, 1, 1, 0, 1, 0 };
	for (uint i = 0; i < kCSTimePlayerOptions; i++)
		options[i] = defaultOptions[i];
	for (uint i = 0; i <= kCSTimeCaseCount; i++)
		caseState[i] = kCSTimeCaseUnsolved;
	nextCase = 1;
	// TODO: A template starts at kCSTimeRankTemplate and a custom game at
	// kCSTimeRankCustom; neither is implemented yet.
	rank = 0;
	savedCase = -1;
	savedGame = -1;
}

CSTimePlayer::CSTimePlayer(const Common::String &playerName) : CSTimePlayer() {
	Common::strlcpy(name, playerName.c_str(), sizeof(name));
}

Common::String CSTimePlayer::getName() const {
	return Common::String(name, Common::strnlen(name, sizeof(name)));
}

void CSTimePlayer::read(Common::ReadStream *stream) {
	stream->read(name, sizeof(name));
	for (uint i = 0; i < kCSTimePlayerOptions; i++)
		options[i] = stream->readSint16LE();
	for (uint i = 0; i <= kCSTimeCaseCount; i++)
		caseState[i] = stream->readSint16LE();
	nextCase = stream->readSint16LE();
	rank = stream->readSint16LE();
	savedCase = stream->readSint16LE();
	savedGame = stream->readSint16LE();
}

void CSTimePlayer::write(Common::WriteStream *stream) const {
	stream->write(name, sizeof(name));
	for (uint i = 0; i < kCSTimePlayerOptions; i++)
		stream->writeSint16LE(options[i]);
	for (uint i = 0; i <= kCSTimeCaseCount; i++)
		stream->writeSint16LE(caseState[i]);
	stream->writeSint16LE(nextCase);
	stream->writeSint16LE(rank);
	stream->writeSint16LE(savedCase);
	stream->writeSint16LE(savedGame);
}

bool CSTimePlayer::isSolved(uint16 caseId) const {
	return caseId >= 1 && caseId <= kCSTimeCaseCount && caseState[caseId] == kCSTimeCaseSolved;
}

bool CSTimePlayer::hasSolvedAny() const {
	for (uint i = 1; i <= kCSTimeCaseCount; i++)
		if (caseState[i] == kCSTimeCaseSolved)
			return true;
	return false;
}

bool CSTimePlayer::isFinished() const {
	return rank == kCSTimeRankFinished || isSolved(kCSTimeCaseCount);
}

void CSTimePlayer::markSolved(uint16 caseId) {
	// The original's 0x453711: only the player's next case counts.
	if (caseId < 1 || caseId > kCSTimeCaseCount || caseId != nextCase)
		return;

	if (caseId == savedCase) {
		// The original deletes the saved game (Time%04d.sg) here. ScummVM
		// doesn't save a case in progress yet.
		savedCase = -1;
		savedGame = -1;
	}

	if (caseState[caseId] != kCSTimeCaseSolved) {
		caseState[caseId] = kCSTimeCaseSolved;
		if (rank >= 0) {
			switch (caseId) {
			case 3:
				rank = 1;
				break;
			case 6:
				rank = 2;
				break;
			case 9:
				rank = 3;
				break;
			case 14:
				rank = 4;
				break;
			case 19:
				rank = 5;
				break;
			case 20:
				rank = 6;
				break;
			default:
				break;
			}
		}
	}

	if (caseId == kCSTimeCaseCount)
		return;

	// On to the next case: there's no case 2, and a custom game leaves some
	// cases out.
	nextCase++;
	while (nextCase <= kCSTimeCaseCount && (nextCase == 2 || caseState[nextCase] == kCSTimeCaseLeftOut))
		nextCase++;
	if (nextCase > kCSTimeCaseCount) {
		nextCase = caseId;
		rank = kCSTimeRankFinished;
	}
}

CSTimeRoster::CSTimeRoster(MohawkEngine_CSTime *vm, const Common::String &fileName) : _vm(vm), _fileName(fileName) {
	load();
}

void CSTimeRoster::load() {
	_players.clear();

	// The original keeps its roster in a Users file, which its installer
	// copies from the disc. Until ScummVM has written one, start from the
	// disc's copy as the installed game does.
	Common::SeekableReadStream *stream = _vm->getSaveFileManager()->openForLoading(_fileName);
	if (!stream) {
		Common::File *file = new Common::File();
		if (file->open("users")) {
			stream = file;
		} else {
			delete file;
			return;
		}
	}

	uint count = stream->size() / kRecordSize;
	for (uint i = 0; i < count && i < kMaxPlayers; i++) {
		CSTimePlayer player;
		player.read(stream);
		_players.push_back(player);
	}
	if (stream->err())
		warning("Failed to read the player roster");
	delete stream;
}

void CSTimeRoster::save() {
	// Uncompressed, so the file is the original's.
	Common::OutSaveFile *stream = _vm->getSaveFileManager()->openForSaving(_fileName, false);
	if (!stream) {
		warning("Can't open %s to save the player roster", _fileName.c_str());
		return;
	}

	for (uint i = 0; i < _players.size(); i++)
		_players[i].write(stream);
	stream->finalize();
	if (stream->err())
		warning("Failed to save the player roster");
	delete stream;
}

int CSTimeRoster::findPlayer(const Common::String &name) const {
	// IsUserInRoster() (0x43cfd9).
	for (uint i = 0; i < _players.size(); i++)
		if (compareNames(_players[i].getName(), name) == 0)
			return i;
	return -1;
}

uint CSTimeRoster::findClosest(const Common::String &prefix) const {
	// GetClosestMatch() (0x43cc91): the player before the first name that
	// starts with the prefix, or that sorts after it, so the match shows
	// with a name above it.
	uint i;
	for (i = 0; i < _players.size(); i++) {
		Common::String name = _players[i].getName();
		uint j;
		char cp = 0, cn = 0;
		for (j = 0; j < prefix.size(); j++) {
			cp = upperChar(prefix[j]);
			cn = upperChar(j < name.size() ? name[j] : 0);
			if (cp != cn)
				break;
		}
		if (cp < cn || j == prefix.size())
			break;
	}
	return (i == 0) ? 0 : i - 1;
}

int CSTimeRoster::addPlayer(const CSTimePlayer &player) {
	// AddUser() (0x43c20a) keeps the roster sorted.
	Common::String name = player.getName();
	uint i;
	for (i = 0; i < _players.size(); i++)
		if (compareNames(name, _players[i].getName()) < 0)
			break;
	_players.insert_at(i, player);
	save();
	return i;
}

void CSTimeRoster::removePlayer(const Common::String &name) {
	// DeleteUser() (0x43c51b). The original also deletes the player's saved
	// game, which ScummVM doesn't make yet.
	int i = findPlayer(name);
	if (i < 0) {
		warning("DeleteUser(): no match found");
		return;
	}
	_players.remove_at(i);
	save();
}

void CSTimeRoster::updatePlayer(const CSTimePlayer &player) {
	// UpdateUser() (0x43d41e).
	int i = findPlayer(player.getName());
	if (i < 0) {
		warning("UpdateUser(): no match found");
		return;
	}
	_players[i] = player;
	save();
}

// The sign-in screen's resources in data/SignIn.mhk.
enum {
	kSignInBaseId = 2000,
	kSignInGroupSize = 25,
	kSignInBackground = 2000,
	kSignInRankBadge = 2000, // tBMP 2000 + the rank
	kSignInLastCaseBadge = 2007,
	kSignInTitle = 2800,
	kSignInSoundPress = 2050,
	kSignInSoundRelease = 2051,
	kSignInSoundSelect = 2053,
	kSignInSoundKey = 2054,
	kSignInSoundAdded = 2055,
	kSignInSoundDeleteAgain = 2056,
	kSignInSoundDeleted = 2057,
	kSignInSoundNameTaken = 2058
};

static const uint32 kSignInFeatureFlags = kFeatureSortStatic | kFeatureNewNoLoop;

// The text colors, in the screen's palette.
enum {
	kSignInMessageColor = 32,
	kSignInNameColor = 62,
	kSignInPlayerColor = 240,
	kSignInSelectedColor = 62
};

static const uint kSignInRows = 5;
static const uint kSignInMaxName = 22;

static const char *const kMsgDefault = "Type a new name and press ENTER, or select an existing name from the list.";
static const char *const kMsgNameTaken = "This name already exists.  To play with this name, select it from the list.";
static const char *const kMsgPlay = "Press PLAY GAME to play with this name.";
static const char *const kMsgPlayOrReplay = "Press PLAY GAME to play with this name. Press CASE LOG to replay a Case.";
static const char *const kMsgReplay = "Press CASE LOG to replay a Case.";
static const char *const kMsgTemplate = "Press PLAY GAME to create a Custom-Game for this Template.";
static const char *const kMsgDeleteAgain = "To delete this name, please click the DELETE button again";

// Where things are on the screen (from 0x4cff08 and 0x4cfd10).
static const Common::Rect kMessageRect(50, 400, 590, 414);
static const Common::Rect kNameRect(298, 144, 465, 166);
static const Common::Rect kListRect(298, 191, 573, 278);

CSTimeSignIn::CSTimeSignIn(MohawkEngine_CSTime *vm) : _vm(vm) {
	_archive = nullptr;
	_step = kStepDone;
	_titleShown = false;
	_background = nullptr;
	_title = nullptr;
	_text = nullptr;
	_caret = false;
	_caretTime = 0;
	_top = 0;
	_selected = -1;
	_deleting = false;

	// The buttons, with the feature each state shows (0x441953).
	static const struct {
		Common::Rect rect;
		uint16 shownId, pressedId;
	} buttons[kButtonCount] = {
		{ Common::Rect(468, 148, 560, 163), 2008, 2008 }, // ENTER
		{ Common::Rect(95, 268, 215, 284), 2002, 2003 },  // CASE LOG
		{ Common::Rect(95, 299, 215, 315), 2004, 2005 },
		{ Common::Rect(95, 330, 215, 346), 2006, 2007 },
		{ Common::Rect(468, 288, 560, 303), 2009, 2009 }, // DELETE
		{ Common::Rect(573, 192, 590, 205), 2012, 2012 }, // up
		{ Common::Rect(573, 265, 590, 280), 2013, 2013 }, // down
		{ Common::Rect(373, 351, 509, 372), 2010, 2011 }  // PLAY GAME
	};

	for (uint i = 0; i < kButtonCount; i++) {
		_buttons[i].rect = buttons[i].rect;
		_buttons[i].featureIds[kButtonHidden] = 0xffff;
		_buttons[i].featureIds[kButtonShown] = buttons[i].shownId;
		_buttons[i].featureIds[kButtonPressed] = buttons[i].pressedId;
		_buttons[i].state = kButtonHidden;
		_buttons[i].feature = nullptr;
	}
}

CSTimeSignIn::~CSTimeSignIn() {
	uninstall();
	if (_archive)
		_vm->closeResourceFile(_archive);
}

void CSTimeSignIn::enter() {
	_step = kStepOpen;
	_deleting = false;
}

void CSTimeSignIn::idle() {
	if (_step == kStepIdle && _vm->_system->getMillis() >= _caretTime) {
		// The caret blinks only while a name is typed (0x447586).
		_caret = !_caret && _selected < 0;
		_caretTime = _vm->_system->getMillis() + 750;
	}

	runStep();

	_vm->getView()->_needsUpdate = true;
	_vm->getView()->idleView();
}

void CSTimeSignIn::runStep() {
	switch (_step) {
	case kStepOpen:
		// 2.
		if (!_archive)
			_archive = _vm->loadResourceFile("data/signin");
		// TODO: The case log's group (2200) and the template screen's (2400)
		// come with those screens.
		_vm->getView()->installGroup(kSignInBaseId, kSignInGroupSize, 0, true, kSignInBaseId);
		if (!_titleShown) {
			_vm->getView()->installGroup(kSignInTitle, 1, 0, true, kSignInTitle);
			_step = kStepTitle;
		} else {
			_step = kStepInstall;
		}
		break;

	case kStepTitle:
		// 3.
		setPalette(kSignInTitle);
		_title = _vm->getView()->installViewFeature(kSignInTitle, kSignInFeatureFlags, nullptr);
		_step = kStepTitleWait;
		break;

	case kStepTitleWait:
		// 4.
		if (_title->_data.enabled && !_title->_data.paused)
			break;
		_vm->getView()->removeFeature(_title, true);
		_title = nullptr;
		_vm->getView()->removeGroup(kSignInTitle);
		_titleShown = true;
		_step = kStepInstall;
		break;

	case kStepInstall:
		// 5.
		setPalette(kSignInBackground);
		install();
		_step = kStepShow;
		break;

	case kStepShow:
		// 6.
		_message = kMsgDefault;
		scrollTo(MAX(_selected, 0), true);
		for (uint i = 0; i < kButtonCount; i++)
			setButton(i, _buttons[i].state == kButtonPressed ? kButtonShown : _buttons[i].state);
		if (_selected >= 0)
			showPlayerButtons();
		_vm->_cursor->showCursor();
		_vm->getView()->setBitmapCursor(1);
		setKeyboard(true);
		_step = kStepIdle;
		break;

	case kStepIdle:
		// 7.
		if (!_signInName.empty()) {
			Common::String name = _signInName;
			_signInName.clear();
			signIn(name);
		}
		break;

	case kStepLeave:
		// 0x10.
		_vm->getInterface()->fadeToBlack(true);
		setKeyboard(false);
		_vm->getView()->setBitmapCursor(0);
		_vm->_cursor->hideCursor();
		uninstall();
		_vm->getView()->removeGroup(kSignInBaseId);
		_vm->_gfx->clearCache();
		_vm->closeResourceFile(_archive);
		_archive = nullptr;
		_step = kStepDone;
		break;

	case kStepDone:
		break;
	}
}

void CSTimeSignIn::setPalette(uint16 id) {
	if (!_vm->hasResource(ID_TPAL, id)) {
		warning("Sign-in: no palette %d", id);
		return;
	}

	Common::SeekableReadStream *stream = _vm->getResource(ID_TPAL, id);
	_vm->getView()->setColors(stream);
	delete stream;
}

void CSTimeSignIn::install() {
	CSTimeView *view = _vm->getView();
	_background = view->installViewFeature(kSignInBackground, kSignInFeatureFlags, nullptr);
	_background->_drawProc = (Module::FeatureProc)&CSTimeModule::signInBackgroundDrawProc;

	// The message line, the name being typed and the list of players. The
	// original draws each in a feature of its own.
	_text = view->installViewFeature(0, 0, nullptr);
	_text->_data.bounds = Common::Rect(640, 480);
	_text->_data.bitmapIds[0] = 0;
	_text->_moveProc = nullptr;
	_text->_drawProc = (Module::FeatureProc)&CSTimeModule::signInTextDrawProc;
	_text->_timeProc = nullptr;
	_text->_flags = kFeatureOldSortForeground;
}

void CSTimeSignIn::uninstall() {
	CSTimeView *view = _vm->getView();
	for (uint i = 0; i < kButtonCount; i++) {
		if (_buttons[i].feature) {
			view->removeFeature(_buttons[i].feature, true);
			_buttons[i].feature = nullptr;
		}
	}

	Feature **features[] = { &_text, &_background, &_title };
	for (uint i = 0; i < ARRAYSIZE(features); i++) {
		if (!*features[i])
			continue;
		view->removeFeature(*features[i], true);
		*features[i] = nullptr;
	}
}

void CSTimeSignIn::setButton(uint button, ButtonState state) {
	// 0x440fb8.
	Button &b = _buttons[button];
	b.state = state;
	if (b.feature) {
		_vm->getView()->removeFeature(b.feature, true);
		b.feature = nullptr;
	}
	if (b.featureIds[state] != 0xffff)
		b.feature = _vm->getView()->installViewFeature(b.featureIds[state], kSignInFeatureFlags, nullptr);
}

bool CSTimeSignIn::hitButton(uint button, const Common::Point &pos) const {
	return _buttons[button].rect.contains(pos);
}

void CSTimeSignIn::showPlayerButtons() {
	// 0x444fa3: the buttons for the picked player.
	const CSTimePlayer &player = _vm->getPlayer();
	if (player.getName().empty())
		return;

	setButton(kButtonDelete, kButtonShown);
	setButton(kButtonEnter, kButtonShown);
	// TODO: A name starting with '*' is a template, which shows its own
	// button in place of CASE LOG.
	setButton(kButtonCaseLog, player.hasSolvedAny() ? kButtonShown : kButtonHidden);
	setButton(kButtonIntro, player.caseState[1] > 0 ? kButtonShown : kButtonHidden);
	setButton(kButtonOptions, kButtonShown);
	setButton(kButtonPlay, player.isFinished() ? kButtonHidden : kButtonShown);
	// TODO: The original applies the player's options here (0x4539b8).
}

void CSTimeSignIn::hidePlayerButtons() {
	// 0x444c40.
	setButton(kButtonCaseLog, kButtonHidden);
	setButton(kButtonIntro, kButtonHidden);
	setButton(kButtonOptions, kButtonHidden);
	setButton(kButtonPlay, kButtonHidden);
	setButton(kButtonDelete, kButtonHidden);
	select(-1);
}

void CSTimeSignIn::playSound(uint16 id) {
	_vm->_sound->stopSound();
	_vm->_sound->playSound(id);
}

void CSTimeSignIn::clickSound(uint16 id) {
	// A button that acts when it's let go plays its sound first.
	playSound(id);
	_vm->getView()->_needsUpdate = true;
	_vm->getView()->idleView();
	_vm->_system->delayMillis(300);
}

void CSTimeSignIn::scrollTo(int index, bool fromStart) {
	// 0x43c7c4 keeps the player at index in view.
	int size = _vm->getRoster()->size();
	if (index < (int)_top || index >= (int)(_top + kSignInRows)) {
		if (index < (int)kSignInRows && fromStart)
			_top = 0;
		else if (size - index < (int)kSignInRows)
			_top = MAX(size - (int)kSignInRows, 0);
		else
			_top = index;
	}

	setButton(kButtonUp, _top != 0 ? kButtonShown : kButtonHidden);
	setButton(kButtonDown, (int)(_top + kSignInRows) < size ? kButtonShown : kButtonHidden);
}

void CSTimeSignIn::scroll(bool down) {
	// 0x43d373: a page at a time.
	int top = _top;
	if (!down)
		top = MAX(top - (int)kSignInRows, 0);
	else if (top + kSignInRows < _vm->getRoster()->size())
		top += kSignInRows;
	scrollTo(top, false);
}

void CSTimeSignIn::select(int index) {
	// 0x43d3e7.
	_selected = index;
	scrollTo(index, true);
}

void CSTimeSignIn::pick(int index) {
	// A click on a player in the list (0x443994).
	playSound(kSignInSoundSelect);
	select(index);
	CSTimePlayer &player = _vm->getPlayer();
	player = _vm->getRoster()->getPlayer(index);
	_name = player.getName();
	showPlayerButtons();

	if (player.rank == kCSTimeRankTemplate)
		_message = kMsgTemplate;
	else if (player.isFinished())
		_message = kMsgReplay;
	else if (player.hasSolvedAny())
		_message = kMsgPlayOrReplay;
	else
		_message = kMsgPlay;
}

void CSTimeSignIn::addPlayer() {
	// Enter, or the ENTER button (0x44355b).
	if (_buttons[kButtonEnter].state == kButtonHidden)
		return;

	_name.trim();
	CSTimeRoster *roster = _vm->getRoster();
	if (roster->findPlayer(_name) >= 0) {
		_message = kMsgNameTaken;
		playSound(kSignInSoundNameTaken);
		return;
	}

	if (roster->isFull()) {
		// TODO: The original shows a dialog.
		warning("The roster is full");
		return;
	}

	// TODO: Ctrl+C makes a template, and a template's custom game is named
	// here.
	CSTimePlayer &player = _vm->getPlayer();
	player = CSTimePlayer(_name);
	select(roster->addPlayer(player));
	showPlayerButtons();
	playSound(kSignInSoundAdded);
	_message = kMsgPlay;
}

void CSTimeSignIn::deletePlayer() {
	// DELETE, clicked twice (0x443994).
	_vm->getRoster()->removePlayer(_vm->getPlayer().getName());
	_name.clear();
	scrollTo(_top, false);
	hidePlayerButtons();
	setButton(kButtonEnter, kButtonHidden);
	_message = kMsgDefault;
	playSound(kSignInSoundDeleted);
}

void CSTimeSignIn::typeChar(char c) {
	// 0x447684. Typing over a picked player starts a new name.
	if (_selected >= 0) {
		select(-1);
		_name.clear();
	}

	const Graphics::Font &font = _vm->getInterface()->getRolloverFont();
	if (_name.size() < kSignInMaxName && font.getStringWidth(_name + c) + 10 < kNameRect.width())
		_name += c;

	setButton(kButtonEnter, _name.empty() ? kButtonHidden : kButtonShown);
	hidePlayerButtons();
	scrollTo(_vm->getRoster()->findClosest(_name), true);
	playSound(kSignInSoundKey);
}

void CSTimeSignIn::eraseChar() {
	bool changed = false;
	if (_selected >= 0) {
		select(-1);
		_name.clear();
		changed = true;
	} else if (!_name.empty()) {
		_name.deleteLastChar();
		changed = true;
	}

	if (!changed)
		return;

	setButton(kButtonEnter, _name.empty() ? kButtonHidden : kButtonShown);
	hidePlayerButtons();
	scrollTo(_vm->getRoster()->findClosest(_name), true);
	playSound(kSignInSoundKey);
}

void CSTimeSignIn::play() {
	// PLAY GAME (0x4443b6).
	if (_vm->getPlayer().rank == kCSTimeRankTemplate) {
		// TODO: The original asks for a custom game's name.
		notImplemented("templates");
		return;
	}

	clickSound(kSignInSoundRelease);
	_step = kStepLeave;
}

void CSTimeSignIn::notImplemented(const char *what) {
	warning("Sign-in: %s isn't implemented yet", what);
}

void CSTimeSignIn::setKeyboard(bool on) {
	// A name is typed, so a device without a keyboard needs its own.
	if (_vm->_system->hasFeature(OSystem::kFeatureVirtualKeyboard))
		_vm->_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, on);
}

void CSTimeSignIn::mouseDown(const Common::Point &pos) {
	debug(1, "Sign-in: mouse down at (%d, %d) in step %d", pos.x, pos.y, _step);
	if (_step != kStepIdle)
		return;

	if (_deleting && !hitButton(kButtonDelete, pos)) {
		_deleting = false;
		_message = kMsgDefault;
	}

	// As the original, a click on a button's place takes it, whether or not
	// the button shows.
	if (hitButton(kButtonEnter, pos)) {
		if (_buttons[kButtonEnter].state != kButtonHidden) {
			playSound(kSignInSoundSelect);
			addPlayer();
		}
	} else if (hitButton(kButtonCaseLog, pos) || hitButton(kButtonIntro, pos) || hitButton(kButtonOptions, pos)) {
		uint button = hitButton(kButtonCaseLog, pos) ? kButtonCaseLog : (hitButton(kButtonIntro, pos) ? kButtonIntro : kButtonOptions);
		if (_buttons[button].state != kButtonHidden) {
			playSound(kSignInSoundPress);
			setButton(button, kButtonPressed);
		}
	} else if (hitButton(kButtonDelete, pos)) {
		if (_buttons[kButtonDelete].state == kButtonHidden)
			return;
		if (!_deleting) {
			_deleting = true;
			_message = kMsgDeleteAgain;
			playSound(kSignInSoundDeleteAgain);
		} else {
			_deleting = false;
			deletePlayer();
		}
	} else if (hitButton(kButtonUp, pos) || hitButton(kButtonDown, pos)) {
		bool down = hitButton(kButtonDown, pos);
		if (_buttons[down ? kButtonDown : kButtonUp].state != kButtonHidden) {
			playSound(kSignInSoundSelect);
			scroll(down);
		}
	} else if (hitButton(kButtonPlay, pos) && _buttons[kButtonPlay].state != kButtonHidden) {
		playSound(kSignInSoundPress);
		setButton(kButtonPlay, kButtonPressed);
	} else {
		for (uint row = 0; row < kSignInRows; row++) {
			if (!getRowRect(row).contains(pos))
				continue;
			if (_top + row < _vm->getRoster()->size())
				pick(_top + row);
			break;
		}
	}
}

void CSTimeSignIn::mouseUp(const Common::Point &pos) {
	debug(1, "Sign-in: mouse up at (%d, %d) in step %d", pos.x, pos.y, _step);
	if (_step != kStepIdle)
		return;

	for (uint i = 0; i < kButtonCount; i++)
		if (_buttons[i].state == kButtonPressed)
			setButton(i, kButtonShown);

	if (hitButton(kButtonCaseLog, pos)) {
		if (_buttons[kButtonCaseLog].state != kButtonHidden) {
			// TODO: The case log (steps 8 to 10), where a solved case is
			// picked to replay.
			clickSound(kSignInSoundRelease);
			notImplemented("the case log");
		}
	} else if (hitButton(kButtonIntro, pos)) {
		if (_buttons[kButtonIntro].state != kButtonHidden) {
			// TODO: Steps 0xe and 0xf play the opening movie again.
			clickSound(kSignInSoundRelease);
			notImplemented("the opening movie");
		}
	} else if (hitButton(kButtonOptions, pos)) {
		if (_buttons[kButtonOptions].state != kButtonHidden) {
			// TODO: This opens the interface's dialog (0x439162).
			clickSound(kSignInSoundRelease);
			notImplemented("this button's dialog");
		}
	} else if (!hitButton(kButtonEnter, pos) && !hitButton(kButtonDelete, pos) &&
	           !hitButton(kButtonUp, pos) && !hitButton(kButtonDown, pos) &&
	           hitButton(kButtonPlay, pos) && _buttons[kButtonPlay].state != kButtonHidden) {
		play();
	}
}

void CSTimeSignIn::keyDown(const Common::KeyState &kbd) {
	debug(1, "Sign-in: key %d down in step %d", kbd.keycode, _step);
	if (_step != kStepIdle)
		return;

	switch (kbd.keycode) {
	case Common::KEYCODE_RETURN:
	case Common::KEYCODE_KP_ENTER:
		addPlayer();
		return;

	case Common::KEYCODE_BACKSPACE:
	case Common::KEYCODE_DELETE:
		eraseChar();
		return;

	default:
		break;
	}

	// Letters and digits, and spaces once there are two letters.
	char c = kbd.ascii;
	if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
	    (c == ' ' && _name.size() >= 2 && _selected < 0))
		typeChar(c);
}

void CSTimeSignIn::signIn(const Common::String &name) {
	int index = _vm->getRoster()->findPlayer(name);
	if (index >= 0) {
		pick(index);
	} else {
		_selected = -1;
		_name = name;
		setButton(kButtonEnter, kButtonShown);
		addPlayer();
	}

	if (_buttons[kButtonPlay].state != kButtonHidden)
		play();
}

Common::Rect CSTimeSignIn::getRowRect(uint row) const {
	// The list's rows (0x43bc76 and on).
	int top = kListRect.top + 3 + row * 17;
	return Common::Rect(kListRect.left, top, kListRect.right, top + 15);
}

void CSTimeSignIn::drawText() {
	CSTimeInterface *iface = _vm->getInterface();
	CSTimeRoster *roster = _vm->getRoster();

	// The players' ranks and next cases are pictures or text in the list.
	for (uint row = 0; row < kSignInRows && _top + row < roster->size(); row++) {
		const CSTimePlayer &player = roster->getPlayer(_top + row);
		Common::Rect rect = getRowRect(row);
		if (player.rank >= 0) {
			MohawkSurface *badge = _vm->_gfx->findImage(kSignInRankBadge + player.rank);
			Graphics::Surface *surface = badge->getSurface();
			int x = rect.left + (150 + 220) / 2 - surface->w / 2;
			int y = (rect.top + rect.bottom) / 2 - surface->h / 2;
			_vm->_gfx->copyAnimImageToScreen(kSignInRankBadge + player.rank, x, y);
		}
		int nextCase = player.nextCase > 1 ? player.nextCase - 1 : player.nextCase;
		if (player.rank != kCSTimeRankTemplate && nextCase == kCSTimeCaseCount - 1)
			_vm->_gfx->copyAnimImageToScreen(kSignInLastCaseBadge, rect.right - 35, rect.top);
	}

	Graphics::Surface *screen = _vm->_system->lockScreen();

	const Graphics::Font &messageFont = iface->getNormalFont();
	messageFont.drawString(screen, _message, kMessageRect.left,
		kMessageRect.top + (kMessageRect.height() - messageFont.getFontHeight()) / 2,
		kMessageRect.width(), kSignInMessageColor, Graphics::kTextAlignCenter);

	const Graphics::Font &nameFont = iface->getRolloverFont();
	Common::String name = _name;
	if (_caret && _selected < 0)
		name += '|';
	nameFont.drawString(screen, name, kNameRect.left,
		kNameRect.top + (kNameRect.height() - nameFont.getFontHeight()) / 2,
		kNameRect.width(), kSignInNameColor, Graphics::kTextAlignLeft);

	const Graphics::Font &listFont = iface->getDialogFont();
	int textTop = (15 - listFont.getFontHeight()) / 2;
	for (uint row = 0; row < kSignInRows && _top + row < roster->size(); row++) {
		const CSTimePlayer &player = roster->getPlayer(_top + row);
		Common::Rect rect = getRowRect(row);
		byte color = ((int)(_top + row) == _selected) ? kSignInSelectedColor : kSignInPlayerColor;
		listFont.drawString(screen, player.getName(), rect.left, rect.top + textTop, rect.width(), color, Graphics::kTextAlignLeft);

		if (player.rank < 0) {
			const char *text = (player.rank == kCSTimeRankTemplate) ? "Template" : "Custom";
			listFont.drawString(screen, text, rect.left + 150, rect.top + textTop, 70, color, Graphics::kTextAlignCenter);
		}

		int nextCase = player.nextCase > 1 ? player.nextCase - 1 : player.nextCase;
		if (player.rank != kCSTimeRankTemplate && nextCase != kCSTimeCaseCount - 1) {
			Common::String number = Common::String::format("%02d", nextCase);
			listFont.drawString(screen, number, rect.right - 35, rect.bottom - 4 - listFont.getFontAscent(), 35, color, Graphics::kTextAlignLeft);
		}
	}

	_vm->_system->unlockScreen();
}

} // End of namespace Mohawk
