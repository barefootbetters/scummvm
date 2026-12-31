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

#include "mohawk/cstime_tunnel.h"
#include "mohawk/cstime.h"
#include "mohawk/cstime_signin.h"
#include "mohawk/cstime_view.h"
#include "mohawk/cursors.h"
#include "mohawk/resource.h"
#include "mohawk/sound.h"

#include "common/system.h"
#include "common/textconsole.h"

namespace Mohawk {

// The tunnel's resources in data/Tunnel.mhk. Those for a case are at
// kTunnelBaseId + 100 * the case.
enum {
	kTunnelBaseId = 3000,
	kTunnelMoviePalette = 3004,
	kTunnelAgentLine = 3005, // 3005 to 3008, one at random
	kTunnelAskIntro = 3013,
	kTunnelAsk = 3014,
	kTunnelAnswer = 3015,
	kTunnelSound = 3050
};

// Lines that are waited for run on their own clock; the rest don't.
static const uint32 kTunnelFeatureFlags = kFeatureSortStatic | kFeatureNewNoLoop;
static const uint32 kTunnelLineFlags = kTunnelFeatureFlags | kFeatureNewInternalTiming;

CSTimeTunnel::CSTimeTunnel(MohawkEngine_CSTime *vm, uint16 solvedCase) : _vm(vm) {
	// From the sign-in screen, the original starts at step 2.
	_step = solvedCase ? kStepEnter : kStepNextCase;
	_solvedCase = solvedCase;
	_case = solvedCase;
	_answer = kAnswerNone;
	_agentLines = 0;
	_tunnelFeature = nullptr;
	_askFeature = nullptr;
	_waitFeature = nullptr;

	_archive = _vm->loadResourceFile("data/tunnel");

	// The original shows the system cursor only while it asks the question.
	_vm->getView()->setBitmapCursor(0);
	_vm->_cursor->hideCursor();
}

CSTimeTunnel::~CSTimeTunnel() {
	_movie.reset();
	_vm->_video->stopVideos();
	leave();
	_vm->closeResourceFile(_archive);
}

void CSTimeTunnel::idle() {
	if (!isWaiting())
		runStep();

	if (_movie) {
		// The movie draws over the view, which waits for it.
		if (_vm->_video->updateMovies())
			_vm->_system->updateScreen();
		return;
	}

	_vm->getView()->_needsUpdate = true;
	_vm->getView()->idleView();
}

bool CSTimeTunnel::isWaiting() {
	if (_movie) {
		if (!_movie->endOfVideo())
			return true;
		// The movie's palette stays, as in the original: the tunnel's own
		// has only its greys, and the features that follow either set
		// theirs or, like the question, draw with the movie's.
		_movie.reset();
	}

	if (_waitFeature) {
		if (!_waitFeature->_data.paused && _waitFeature->_data.enabled)
			return true;
		_vm->getView()->removeFeature(_waitFeature, true);
		_waitFeature = nullptr;
	}

	return _step == kStepAnswer && _answer == kAnswerNone;
}

void CSTimeTunnel::runStep() {
	// The comments give the original's steps, for case 1.
	switch (_step) {
	case kStepEnter:
		// 0x18 to 0x1b.
		enter(21, 3);
		playAgentLine();
		_step = kStepCaseLine1;
		break;

	case kStepCaseLine1:
		// 0x2c.
		playFeature(getCaseBaseId() + 1, kTunnelLineFlags);
		_step = kStepCaseMovie1;
		break;

	case kStepCaseMovie1:
		// 0x2e.
		// TODO: Case 7 also plays chtt07a4 and case 19 chtt19a2.
		playMovie(Common::String::format("chtt%02da1.mov", _solvedCase));
		_step = kStepCaseLine2;
		break;

	case kStepCaseLine2:
		// 0x30.
		playFeature(getCaseBaseId() + 2, kTunnelLineFlags);
		_step = kStepCaseMovie2;
		break;

	case kStepCaseMovie2:
		// 0x32 goes back to the sign-in screen if the player's game is
		// finished, or the sign-in screen asked for it.
		// TODO: The sign-in screen asks when a case is replayed from its case
		// log.
		if (_vm->getPlayer().rank == kCSTimeRankFinished) {
			leave();
			_step = kStepSignIn;
			break;
		}
		// 0x33.
		playMovie(Common::String::format("chtt%02da3.mov", _solvedCase));
		_step = kStepAskIntro;
		break;

	case kStepAskIntro:
		// 0x35.
		playFeature(kTunnelAskIntro, kTunnelFeatureFlags);
		_step = kStepAsk;
		break;

	case kStepAsk:
		// 0x1e: the question loops until it's answered.
		_askFeature = _vm->getView()->installViewFeature(kTunnelAsk, kFeatureSortStatic, nullptr);
		_vm->_cursor->showCursor();
		_vm->getView()->setBitmapCursor(1);
		_step = kStepAnswer;
		break;

	case kStepAnswer:
		// 0x1f to 0x22.
		_vm->getView()->removeFeature(_askFeature, true);
		_askFeature = nullptr;
		_vm->getView()->setBitmapCursor(0);
		_vm->_cursor->hideCursor();
		playFeature(kTunnelAnswer, kTunnelFeatureFlags);
		_step = (_answer == kAnswerNo) ? kStepNoMovie : kStepNextCase;
		break;

	case kStepNoMovie:
		// 0x23.
		playMovie(Common::String::format("chttm%02d.mov", _vm->_rnd->getRandomNumberRng(1, 9)));
		_step = kStepQuit;
		break;

	case kStepQuit:
		// 0x25: the original exits.
		_vm->quitGame();
		_step = kStepDone;
		break;

	case kStepNextCase:
		// 0x26: the next case comes from the player's record, which the end
		// of the case moved on (0x453711).
		// TODO: Step 3 asks whether to go on with the player's saved game, if
		// it's of this case.
		if (_solvedCase)
			leave();
		_case = _vm->getPlayer().nextCase;
		// 0xe to 0x10.
		enter(23, 1);
		playAgentLine();
		// 0x12 to 0x15: another line, and a third half the time.
		_agentLines = (_vm->_rnd->getRandomNumberRng(1, 10) > 5) ? 2 : 1;
		_step = kStepNextCaseLines;
		break;

	case kStepNextCaseLines:
		playAgentLine();
		if (--_agentLines == 0)
			_step = kStepBriefing;
		break;

	case kStepBriefing:
		// 0x16 picks the next case's briefing.
		// TODO: Case 10 also plays chtt09b2.
		playMovie(getBriefingMovie());
		_step = kStepNextCaseLine;
		break;

	case kStepNextCaseLine:
		// 0x38.
		playFeature(getCaseBaseId(), kTunnelLineFlags);
		_step = kStepStartCase;
		break;

	case kStepStartCase:
		// 0x3a loads the case.
		_vm->changeCase(_case);
		_step = kStepDone;
		break;

	case kStepSignIn:
	case kStepDone:
		break;
	}
}

void CSTimeTunnel::mouseDown(const Common::Point &pos) {
	debug(1, "Tunnel: mouse down at (%d, %d) in step %d", pos.x, pos.y, _step);
	if (_step != kStepAnswer)
		return;

	if (Common::Rect(200, 235, 290, 290).contains(pos))
		setAnswer(kAnswerYes);
	else if (Common::Rect(320, 235, 410, 290).contains(pos))
		setAnswer(kAnswerNo);
}

void CSTimeTunnel::keyDown(const Common::KeyState &kbd) {
	debug(1, "Tunnel: key %d down in step %d", kbd.keycode, _step);
	if (_step != kStepAnswer)
		return;

	if (kbd.keycode == Common::KEYCODE_y)
		setAnswer(kAnswerYes);
	else if (kbd.keycode == Common::KEYCODE_n)
		setAnswer(kAnswerNo);
}

void CSTimeTunnel::setAnswer(Answer answer) {
	if (_answer == kAnswerNone)
		_answer = answer;
}

void CSTimeTunnel::enter(uint size, uint caseSize) {
	CSTimeView *view = _vm->getView();
	view->installGroup(kTunnelBaseId, size, 0, true, kTunnelBaseId);
	// There's no tunnel after case 20, but there's one before it.
	if (_case < 20)
		view->installGroup(getCaseBaseId(), caseSize, 0, true, getCaseBaseId());

	setPalette(kTunnelBaseId);
	_vm->_sound->playSound(kTunnelSound, Audio::Mixer::kMaxChannelVolume, true);
	_tunnelFeature = view->installViewFeature(kTunnelBaseId, kTunnelFeatureFlags, nullptr);
}

void CSTimeTunnel::leave() {
	CSTimeView *view = _vm->getView();
	Feature **features[] = { &_waitFeature, &_askFeature, &_tunnelFeature };
	for (uint i = 0; i < ARRAYSIZE(features); i++) {
		if (!*features[i])
			continue;
		view->removeFeature(*features[i], true);
		*features[i] = nullptr;
	}

	_vm->_sound->stopSound(kTunnelSound);
	if (_case < 20)
		view->removeGroup(getCaseBaseId());
	view->removeGroup(kTunnelBaseId);
	_vm->_gfx->clearCache();
}

uint16 CSTimeTunnel::getCaseBaseId() const {
	return kTunnelBaseId + _case * 100;
}

Common::String CSTimeTunnel::getBriefingMovie() const {
	// Case 1's briefing has a name of its own (0x27).
	if (_case == 1)
		return "chtt00a1.mov";

	// The others are named for the case before them. There's no case 2, so
	// case 3's is chtt01b1 (0x36).
	return Common::String::format("chtt%02db1.mov", (_case == 3) ? 1 : _case - 1);
}

void CSTimeTunnel::setPalette(uint16 id) {
	Common::SeekableReadStream *stream = _vm->getResource(ID_TPAL, id);
	_vm->getView()->setColors(stream);
	delete stream;
}

void CSTimeTunnel::playFeature(uint16 id, uint32 flags) {
	_waitFeature = _vm->getView()->installViewFeature(id, flags, nullptr);
}

void CSTimeTunnel::playAgentLine() {
	playFeature(kTunnelAgentLine + _vm->_rnd->getRandomNumber(3), kTunnelLineFlags);
}

void CSTimeTunnel::playMovie(const Common::String &name) {
	// As in the original, draw the view once more before the palette changes:
	// the line before the movie is gone by now, and the view isn't drawn again
	// until the movie ends.
	_vm->getView()->_needsUpdate = true;
	_vm->getView()->idleView();

	// The movies are dithered to this palette, as the original's QuickTime
	// did.
	setPalette(kTunnelMoviePalette);
	_movie = _vm->_video->playMovie(Common::Path("movies").appendComponent(name));
	if (!_movie) {
		warning("failed to open movie %s", name.c_str());
		return;
	}
	_movie->moveTo(152, 120);
}

} // End of namespace Mohawk
