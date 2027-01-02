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

#include "mohawk/cstime.h"
#include "mohawk/cstime_cases.h"
#include "mohawk/cstime_game.h"
#include "mohawk/cstime_signin.h"
#include "mohawk/cstime_tunnel.h"
#include "mohawk/cstime_ui.h"
#include "mohawk/cstime_view.h"
#include "mohawk/resource.h"
#include "mohawk/cursors.h"
#include "mohawk/video.h"

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/standard-actions.h"

#include "common/config-manager.h"
#include "common/error.h"
#include "common/events.h"
#include "common/fs.h"
#include "common/textconsole.h"
#include "common/system.h"
#include "common/translation.h"

namespace Mohawk {

MohawkEngine_CSTime::MohawkEngine_CSTime(OSystem *syst, const MohawkGameDescription *gamedesc) : MohawkEngine(syst, gamedesc) {
	_rnd = new Common::RandomSource("cstime");

	// If the user just copied the CD contents, the fonts are in a subdirectory.
	const Common::FSNode gameDataDir(ConfMan.getPath("path"));
	// They're in setup/data32 for 'Where in Time is Carmen Sandiego?'.
	SearchMan.addSubDirectoryMatching(gameDataDir, "setup/data32");
	// They're in 95instal for 'Carmen Sandiego's Great Chase Through Time'.
	SearchMan.addSubDirectoryMatching(gameDataDir, "95instal");

	_state = kCSTStateStartup;

	reset();

	_gfx = 0;
	_video = 0;
	_sound = 0;
	_cursor = 0;
	_interface = 0;
	_view = 0;
	_tunnel = 0;
	_signIn = 0;
	_roster = 0;
	_needsUpdate = false;
	_showHotspots = false;
	_case = 0;
	_nextCaseId = 1;
	_caseChanging = false;
	_nextSceneId = 1;
}

MohawkEngine_CSTime::~MohawkEngine_CSTime() {
	delete _tunnel;
	delete _signIn;
	delete _roster;
	delete _interface;
	delete _view;
	delete _sound;
	delete _video;
	delete _gfx;
	delete _rnd;
}

Common::KeymapArray MohawkEngine_CSTime::initKeymaps(const char *target) {
	using namespace Common;

	Keymap *engineKeyMap = new Keymap(Keymap::kKeymapTypeGame, "cstime", "Where in Time is Carmen Sandiego?");

	engineKeyMap->setPartialMatchAllowed(false);

	// The game reads only the mouse buttons and the space bar. No direction
	// is bound, so a gamepad's or a TV remote's D-pad moves the virtual mouse.
	Action *act;

	act = new Action(kStandardActionLeftClick, _("Left click"));
	act->setLeftClickEvent();
	act->addDefaultInputMapping("MOUSE_LEFT");
	act->addDefaultInputMapping("JOY_A");
	// The D-pad's center button, a TV remote's OK.
	act->addDefaultInputMapping("JOY_CENTER");
	engineKeyMap->addAction(act);

	act = new Action(kStandardActionRightClick, _("Right click"));
	act->setRightClickEvent();
	act->addDefaultInputMapping("MOUSE_RIGHT");
	act->addDefaultInputMapping("JOY_B");
	engineKeyMap->addAction(act);

	// The original cuts a speech line short with a right click, so Skip
	// sends one.
	act = new Action(kStandardActionSkip, _("Skip"));
	act->setRightClickEvent();
	act->addDefaultInputMapping("ESCAPE");
	act->addDefaultInputMapping("JOY_Y");
	engineKeyMap->addAction(act);

	act = new Action(kStandardActionPause, _("Pause"));
	act->setKeyEvent(KeyState(KEYCODE_SPACE, ' '));
	act->addDefaultInputMapping("SPACE");
	engineKeyMap->addAction(act);

	return Keymap::arrayOf(engineKeyMap);
}

Common::Error MohawkEngine_CSTime::run() {
	MohawkEngine::run();

	if (!_mixer->isReady()) {
		return Common::kAudioDeviceInitFailed;
	}

	setDebugger(new CSTimeConsole(this));
	_gfx = new CSTimeGraphics(this);
	_video = new VideoManager(this);
	_sound = new Sound(this);
	_cursor = new DefaultCursorManager(this, ID_CURS);

	_interface = new CSTimeInterface(this);
	// The interface's archive stays open from case to case: the time tunnel
	// uses its cursor.
	_interface->openResFile();

	_view = new CSTimeView(this);
	_view->setupView();
	_view->setModule(new CSTimeModule(this));

	while (!shouldQuit()) {
		if (_caseChanging) {
			_caseChanging = false;
			startCase(_nextCaseId);
		}

		switch (_state) {
		case kCSTStateStartup:
			// The original starts at the sign-in screen (app state 8).
			_roster = new CSTimeRoster(this, _targetName + ".users");
			_signIn = new CSTimeSignIn(this);
			_signIn->enter();
			_state = kCSTStateSignIn;
			break;

		case kCSTStateSignIn:
			updateSignIn();
			break;

		case kCSTStateNewCase:
			_state = initCase() ? kCSTStateNewScene : kCSTStateQuit;
			break;

		case kCSTStateNewScene:
			nextScene();
			_state = kCSTStateNormal;
			break;

		case kCSTStateNormal:
			update();
			break;

		case kCSTStateTunnel:
			updateTunnel();
			break;

		case kCSTStateQuit:
			updateQuit();
			break;

		default:
			break;
		}
	}

	return Common::kNoError;
}

void MohawkEngine_CSTime::update() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_MOUSEMOVE:
			_interface->mouseMove(event.mouse);
			_needsUpdate = true;
			break;

		case Common::EVENT_LBUTTONUP:
			_interface->mouseUp(event.mouse);
			break;

		case Common::EVENT_LBUTTONDOWN:
			_interface->mouseDown(event.mouse);
			break;

		case Common::EVENT_RBUTTONDOWN:
			// (All of this case is only run if the relevant option is enabled.)

			// FIXME: Don't do these if the options are open.
			if (_case->getCurrScene()->_activeChar->_flappingState != 0xffff)
				_case->getCurrScene()->_activeChar->interruptFlapping();
			if (getCurrentEventType() == kCSTimeEventWaitForClick)
				mouseClicked();

			// TODO: This is always run, even if not in-game.
			//pauseCurrentNIS();
			// The sound the queue waits for ends (0x42e5e4 in the Windows
			// TIME32.EXE).
			if (_playingSound)
				_sound->stopSound(_events.front().param2);
			// FIXME: There's some more stuff here.
			break;

		case Common::EVENT_KEYDOWN:
			switch (event.kbd.keycode) {
			case Common::KEYCODE_SPACE:
				pauseGame();
				break;

			default:
				break;
			}
			break;

		default:
			break;
		}
	}

	_needsUpdate = true;

	if (_video->updateMovies())
		_needsUpdate = true;

	if (_needsUpdate) {
		_view->_needsUpdate = true;
		_needsUpdate = false;
	}

	eventIdle();
	// The case may have ended.
	if (_state == kCSTStateNormal)
		_interface->idle();

	// Cut down on CPU usage
	_system->delayMillis(10);
}

void MohawkEngine_CSTime::updateTunnel() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_LBUTTONDOWN:
			_tunnel->mouseDown(event.mouse);
			break;

		case Common::EVENT_KEYDOWN:
			if (event.kbd.keycode == Common::KEYCODE_SPACE)
				pauseGame();
			else
				_tunnel->keyDown(event.kbd);
			break;

		default:
			break;
		}
	}

	_tunnel->idle();

	if (_tunnel->isBackToSignIn()) {
		delete _tunnel;
		_tunnel = nullptr;
		_signIn->enter();
		_state = kCSTStateSignIn;
	}

	// Cut down on CPU usage
	_system->delayMillis(10);
}

void MohawkEngine_CSTime::updateSignIn() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		switch (event.type) {
		case Common::EVENT_LBUTTONDOWN:
			_signIn->mouseDown(event.mouse);
			break;

		case Common::EVENT_LBUTTONUP:
			_signIn->mouseUp(event.mouse);
			break;

		case Common::EVENT_KEYDOWN:
			// The space bar types a space in a name here.
			_signIn->keyDown(event.kbd);
			break;

		default:
			break;
		}
	}

	_signIn->idle();

	if (_signIn->isDone())
		startGame();

	// Cut down on CPU usage
	_system->delayMillis(10);
}

void MohawkEngine_CSTime::updateQuit() {
	// There's no case to go on with. Wait for quitGame()'s event.
	Common::Event event;
	while (_eventMan->pollEvent(event))
		;

	_system->delayMillis(10);
}

void MohawkEngine_CSTime::startGame() {
	// The sign-in screen's last step (0x10) takes the case to play from the
	// player's record, and goes to ACME headquarters (app state 0xb). From
	// there a new player sees the opening, and every player goes through the
	// time tunnel into the case (app state 0xc from step 1).
	if (_player.nextCase == 1) {
		// TODO: The opening at headquarters, and case 1's briefing in the
		// tunnel.
		startCase(_player.nextCase);
		return;
	}

	_tunnel = new CSTimeTunnel(this, 0);
	_state = kCSTStateTunnel;
}

void MohawkEngine_CSTime::pauseEngineIntern(bool pause) {
	MohawkEngine::pauseEngineIntern(pause);

	if (pause) {
		_video->pauseVideos();
	} else {
		_video->resumeVideos();
		_system->updateScreen();
	}
}

CSTimeCase *MohawkEngine_CSTime::createCase(uint16 id) {
	switch (id) {
	case 1:
		return new CSTimeCase1(this);
	case 3:
		return new CSTimeCase3(this);
	case 4:
		return new CSTimeCase4(this);
	case 5:
		return new CSTimeCase5(this);
	default:
		return nullptr;
	}
}

bool MohawkEngine_CSTime::changeCase(uint16 id) {
	// There's no player to play the case until one has signed in.
	if (_state != kCSTStateNormal && _state != kCSTStateTunnel)
		return false;

	// The case or the tunnel may be what's asking, so leave it from run().
	_nextCaseId = id;
	_caseChanging = true;
	return true;
}

void MohawkEngine_CSTime::startCase(uint16 id) {
	// Every case starts here, whether it comes from the player's record, the
	// time tunnel or the debugger console.
	if (_case) {
		_interface->fadeToBlack(true);
		uninstallCase();
	}

	delete _tunnel;
	_tunnel = nullptr;

	_nextCaseId = id;
	_state = kCSTStateNewCase;
}

bool MohawkEngine_CSTime::initCase() {
	// App state 0xd at 0x450db5 in the Windows TIME32.EXE.
	uint firstCaseArchive = _mhk.size();
	_case = createCase(_nextCaseId);
	if (!_case) {
		warning("case %d isn't implemented yet", _nextCaseId);
		quitGame();
		return false;
	}
	for (uint i = firstCaseArchive; i < _mhk.size(); i++)
		_caseArchives.push_back(_mhk[i]);

	_interface->getHelp()->reset();
	_interface->install();
	_interface->cursorInstall();
	_interface->fadeToBlack(true);
	_interface->cursorActivate(true);
	_interface->cursorSetShape(1, false);
	for (uint i = 0; i < 19; i++)
		_haveInvItem[i] = 0;
	_interface->getInventoryDisplay()->clearDisplay();
	_interface->getCarmenNote()->clearPieces();
	// TODO: fixup book rect for case 20
	for (uint i = 0; i < 20; i++)
		_caseVariable[i] = 0;
	_interface->getInventoryDisplay()->install();
	_nextSceneId = 1;
	return true;
}

void MohawkEngine_CSTime::nextScene() {
	_case->setCurrScene(_nextSceneId);
	CSTimeScene *scene = _case->getCurrScene();
	// TODO: scene->setState(1);
	scene->_visitCount++;
	scene->installGroup();

	_interface->draw();
	scene->buildScene();
	// Building the scene loaded its palette. The screen stays black until
	// kCSTimeEventInitScene installs it, as in the original.
	_interface->fadeDown();
	scene->setupAmbientAnims();
	_interface->cursorSetShape(1, false);

	addEvent(CSTimeEvent(kCSTimeEventWait, 0xffff, 500));
	scene->idleAmbientAnims();
	// TODO: startEnvironmentSound();
	if (scene->_visitCount == 1) {
		addEventList(scene->getEvents(false));
	} else {
		addEventList(scene->getEvents(true));
	}
	_view->idleView();
	// TODO: maybe startMusic();
}

void MohawkEngine_CSTime::endCase() {
	// The original (app state 0x19 at 0x450db5 in the Windows TIME32.EXE)
	// fades to black here, marks the case as solved in the player's record
	// and saves it, tears the case down and shows the time tunnel.
	_interface->fadeToBlack(true);
	uint16 caseId = _case->getId();
	// 0x453711 and UpdateUser() (0x43d41e).
	_player.markSolved(caseId);
	_roster->updatePlayer(_player);
	uninstallCase();

	if (caseId == 20) {
		// TODO: After the last case, the original goes to ACME headquarters,
		// which plays Closing.mov.
		warning("end of case 20: the ending isn't implemented yet");
		quitGame();
		_state = kCSTStateQuit;
		return;
	}

	_tunnel = new CSTimeTunnel(this, caseId);
	_state = kCSTStateTunnel;
}

void MohawkEngine_CSTime::uninstallCase() {
	_events.clear();
	reset();
	_sound->stopSound();

	// Tear the case down, as 0x447f57 in the Windows TIME32.EXE does.
	_case->getCurrScene()->leave();
	_interface->uninstall();
	delete _case;
	_case = nullptr;
	for (uint i = 0; i < _caseArchives.size(); i++)
		closeResourceFile(_caseArchives[i]);
	_caseArchives.clear();
	_gfx->clearCache();
	_view->clearBackground();
	_system->fillScreen(0);
	_system->updateScreen();
}

Archive *MohawkEngine_CSTime::loadResourceFile(const Common::Path &name) {
	MohawkArchive *archive = new MohawkArchive();
	if (!archive->openFile(name.append(".mhk")))
		error("failed to open %s.mhk", name.toString().c_str());
	_mhk.push_back(archive);
	return archive;
}

void MohawkEngine_CSTime::closeResourceFile(Archive *archive) {
	for (uint i = 0; i < _mhk.size(); i++) {
		if (_mhk[i] == archive) {
			_mhk.remove_at(i);
			delete archive;
			return;
		}
	}
}

void MohawkEngine_CSTime::addEvent(const CSTimeEvent &event) {
	_events.push_back(event);
}

void MohawkEngine_CSTime::addEventList(const Common::Array<CSTimeEvent> &list) {
	for (uint i = 0; i < list.size(); i++)
		addEvent(list[i]);
}

void MohawkEngine_CSTime::insertEventAtFront(const CSTimeEvent &event) {
	if (_events.empty())
		_events.push_front(event);
	else
		_events.insert(++_events.begin(), event);
}

uint16 MohawkEngine_CSTime::getCurrentEventType() {
	if (_events.empty())
		return 0xffff;
	else
		return _events.front().type;
}

void MohawkEngine_CSTime::eventIdle() {
	bool done = false;
	while (_events.size() && !done && true /* TODO: !_options->getState() */) {
		_lastTimeout = 0xffffffff;

		bool advanceQueue = true;
		bool processEvent = true;
		CSTimeEvent &event = _events.front();

		switch (event.type) {
		case kCSTimeEventCharPlayNIS:
			if (_NISRunning) {
				CSTimeChar *chr = _case->getCurrScene()->getChar(event.param1);
				if (chr->NISIsDone()) {
					chr->removeNIS();
					_NISRunning = false;
					chr->setupAmbientAnims(true);
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventCharPlayNISAndHold:
			// This is like kCSTimeEventCharPlayNIS, but the NIS's last frame
			// stays until the character's next NIS or the end of the scene
			// (0x42d21c in the Windows TIME32.EXE).
			if (_NISRunning) {
				if (_case->getCurrScene()->getChar(event.param1)->NISIsDone()) {
					_NISRunning = false;
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventNewScene:
			if (_processingEvent) {
				processEvent = false;
				_events.pop_front();
				_processingEvent = false;
				// FIXME: check skip global, if set:
				// stopMusic(), stopEnvironmentSound(), set scene to _nextSceneId,
				// set scene state to 1, set state to idle loop
			} else {
				triggerEvent(event);
				done = true;
				_processingEvent = true;
			}
			break;

		case kCSTimeEventCharStartFlapping:
			assert(_case->getCurrScene()->_activeChar);
			switch (_case->getCurrScene()->_activeChar->_flappingState) {
			case 0xffff:
				// FIXME: check skip global, if set, processEvent = false and pop event
				advanceQueue = false;
				break;
			case 0:
				_case->getCurrScene()->_activeChar->_flappingState = 0xffff;
				_events.pop_front();
				processEvent = false;
				break;
			default:
				done = true;
				break;
			}
			break;

		case kCSTimeEventEndOfCase:
			// This is like kCSTimeEventCharPlayNIS, but once the NIS is done,
			// the case ends instead of the character going back to its ambients
			// (0x42d21c in the Windows TIME32.EXE).
			if (_NISRunning) {
				CSTimeChar *chr = _case->getCurrScene()->getChar(event.param1);
				if (chr->NISIsDone()) {
					chr->removeNIS();
					_NISRunning = false;
					_events.pop_front();
					endCase();
					// The case is gone, and its events with it.
					return;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventWait:
			// The queue waits until the time is up (0x42d21c in the Windows
			// TIME32.EXE).
			if (_waiting) {
				if (_system->getMillis() >= _waitEnd) {
					_waiting = false;
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventPlaySound:
		case kCSTimeEventSpeech:
			// The queue waits until the sound ends (0x42d21c in the Windows
			// TIME32.EXE).
			if (_playingSound) {
				if (!_sound->isPlaying(event.param2)) {
					_playingSound = false;
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventWaitForClick:
			// The queue waits until mouseClicked() is called (0x42d21c in the
			// Windows TIME32.EXE).
			if (_waiting) {
				if (_clicked) {
					_waiting = false;
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		case kCSTimeEventWaitForSimultaneousAnims:
			// The queue waits until every character's are done (0x42d21c in
			// the Windows TIME32.EXE).
			if (_case->getCurrScene()->simultaneousAnimsAreDone()) {
				_case->getCurrScene()->removeSimultaneousAnims();
				_events.pop_front();
				processEvent = false;
			} else {
				done = true;
			}
			break;

		case kCSTimeEventCharSomeNIS55:
			// This is like kCSTimeEventCharPlayNIS, only using a different flag variable.
			if (_processingNIS55) {
				CSTimeChar *chr = _case->getCurrScene()->getChar(event.param1);
				if (chr->NISIsDone()) {
					chr->removeNIS();
					_processingNIS55 = false;
					chr->setupAmbientAnims(true);
					_events.pop_front();
					processEvent = false;
				} else {
					done = true;
				}
			} else {
				advanceQueue = false;
			}
			break;

		default:
			break;
		}

		if (!done && processEvent) {
			_interface->cursorSetWaitCursor();
			triggerEvent(event);
			if (advanceQueue)
				_events.pop_front();
		}

		if (!_events.size()) {
			Common::Point pos = _system->getEventManager()->getMousePos();
			if (_interface->_sceneRect.contains(pos))
				_case->getCurrScene()->setCursorForCurrentPoint();
			else
				_interface->setCursorForCurrentPoint();
			_interface->mouseMove(pos);
			resetTimeout();
		}
	}
}

void MohawkEngine_CSTime::resetTimeout() {
	_lastTimeout = _system->getMillis();
}

void MohawkEngine_CSTime::mouseClicked() {
	// 0x42e208 in the Windows TIME32.EXE. This ends kCSTimeEventWaitForClick.
	_clicked = true;
}

bool MohawkEngine_CSTime::NISIsRunning() {
	if (_NISRunning || (!_events.empty() && _events.front().type == kCSTimeEventWaitForSimultaneousAnims))
		return true;

	return false;
}

void MohawkEngine_CSTime::reset() {
	_NISRunning = false;
	_processingNIS55 = false;
	_playingSound = false;
	_waiting = false;
	_clicked = false;
	_waitEnd = 0;
	_lastTimeout = 0xffffffff;
	_processingEvent = false;
}

void MohawkEngine_CSTime::triggerEvent(CSTimeEvent &event) {
	debug("triggerEvent: type %d, param1 %d, param2 %d", event.type, event.param1, event.param2);

	switch (event.type) {
	case kCSTimeEventNothing:
	case kCSTimeEventUnused8:
	case kCSTimeEventUnused21:
		break;

	case kCSTimeEventCondition:
		_case->handleConditionalEvent(event);
		break;

	case kCSTimeEventCharPlayNIS:
	case kCSTimeEventCharPlayNISAndHold:
		_case->getCurrScene()->getChar(event.param1)->playNIS(event.param2);
		_NISRunning = true;
		break;

	case kCSTimeEventStartConversation:
		_case->setConversation(event.param2);
		_case->getCurrConversation()->setSourceChar(event.param1);
		_case->getCurrConversation()->incrementTalkCount();
		_case->getCurrConversation()->start();
		break;

	case kCSTimeEventNewScene:
		if (_case->getCurrConversation()->getState() != (uint)~0)
			_case->getCurrConversation()->end(false);
		_interface->clearTextLine();
		_interface->fadeDown();
		_interface->cursorSetShape(1);
		// TODO: swap cursor
		// TODO: unloadPreloadedSounds?
		if (_interface->getInventoryDisplay()->getState() == 4) {
			_interface->getInventoryDisplay()->hide();
			_interface->getInventoryDisplay()->setState(0);
		}
		// TODO: stupid case 20 handling
		_case->getCurrScene()->leave();
		// TODO: set dim palette(true)
		_view->_needsUpdate = true;
		_view->idleView();
		// TODO: set dim palette(false)
		_nextSceneId = event.param2;
		_state = kCSTStateNewScene;
		break;

	case kCSTimeEventCharStartFlapping:
		{
		CSTimeChar *chr = _case->getCurrScene()->getChar(event.param1);
		if (!chr->_unknown2) {
			_case->getCurrScene()->_activeChar->_flappingState = 0;
			break;
		}

		chr->startFlapping(event.param2);
		if (event.param2)
			_interface->drawTextIdToBubble(event.param2);

		CSTimeEvent newEvent;
		newEvent.param1 = 0xffff;
		newEvent.param2 = 0xffff;

		newEvent.type = kCSTimeEventUnknown70;
		insertEventAtFront(newEvent);

		newEvent.type = kCSTimeEventUpdateBubble;
		insertEventAtFront(newEvent);

		newEvent.type = kCSTimeEventUnknown69;
		insertEventAtFront(newEvent);
		}
		break;

	case kCSTimeEventSetCaseVariable:
		// param2 is the variable, and param1 its value.
		_caseVariable[event.param2] = event.param1;
		break;

	case kCSTimeEventDropItemInInventory:
		_interface->dropItemInInventory(event.param2);
		break;

	case kCSTimeEventRemoveItemFromInventory:
		if (!_interface->getInventoryDisplay()->isItemDisplayed(event.param2))
			break;
		_haveInvItem[event.param2] = 0;
		_interface->getInventoryDisplay()->removeItem(event.param2);
		break;

	case kCSTimeEventAddNotePiece:
		_interface->clearTextLine();
		_interface->getCarmenNote()->addPiece(event.param2, event.param1);
		break;

	case kCSTimeEventDisableHotspot:
		_case->getCurrScene()->getHotspot(event.param2).state = 0;
		break;

	case kCSTimeEventDisableFeature:
		if (!_case->getCurrScene()->_objectFeatures[event.param2])
			break;
		_view->removeFeature(_case->getCurrScene()->_objectFeatures[event.param2], true);
		_case->getCurrScene()->_objectFeatures[event.param2] = NULL;
		break;

	case kCSTimeEventAddFeature:
		// TODO: merge this with buildScene somehow?
		if (_case->getCurrScene()->_objectFeatures[event.param2]) {
			_case->getCurrScene()->_objectFeatures[event.param2]->resetFeatureScript(1, 0);
			break;
		}
		{
		uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop | kFeatureNewDisableOnReset;
		_case->getCurrScene()->_objectFeatures[event.param2] = _view->installViewFeature(_case->getCurrScene()->getSceneId() + event.param2, flags, NULL);
		_case->getCurrScene()->applyInsertBefore(_case->getCurrScene()->_objectFeatures[event.param2]);
		_case->getCurrScene()->clearInsertBefore();
		}
		break;

	case kCSTimeEventEnableHotspot:
		_case->getCurrScene()->getHotspot(event.param2).state = 1;
		break;

	case kCSTimeEventSetAsked:
		uint qar, entry;
		qar = event.param2 / 5;
		entry = event.param2 % 5;
		if (qar > 7)
			error("SetAsked event out of range");
		_case->getCurrConversation()->setAsked(qar, entry);
		break;

	case kCSTimeEventStartHelp:
		_interface->getHelp()->start();
		break;

	case kCSTimeEventShowBigNote:
		_interface->getCarmenNote()->drawBigNote();
		break;

	case kCSTimeEventActivateCuffs:
		_interface->getInventoryDisplay()->activateCuffs(true);
		break;

	case kCSTimeEventHelperSetupRestPos:
		_case->getCurrScene()->getChar(_case->getCurrScene()->getHelperId())->setupRestPos();
		break;

	case kCSTimeEventUnknown25:
		_case->getCurrScene()->getChar(event.param1)->_unknown2 = 1;
		break;

	case kCSTimeEventUnknown26:
		_case->getCurrScene()->getChar(event.param1)->_unknown2 = 0;
		break;

	case kCSTimeEventRemoveChar:
		// The original only removes the character's talk and rest features
		// here (0x4289f9 in the Windows TIME32.EXE), leaving its ambients.
		_case->getCurrScene()->getChar(event.param1)->removeChr();
		break;

	case kCSTimeEventCharDisableAmbients:
		_case->getCurrScene()->getChar(event.param1)->disableAmbients();
		break;

	case kCSTimeEventUpdateConversation:
		// What was said or done may have changed which questions there are.
		// While an item just received is on show, the inventory display draws
		// them once it's done.
		_case->getCurrConversation()->selectItemsToDisplay();
		if (_interface->getInventoryDisplay()->getState() != 4)
			_case->getCurrConversation()->display();
		break;

	case kCSTimeEventWait:
		// param2 is in milliseconds. eventIdle() holds the queue until then.
		_waitEnd = _system->getMillis() + (int16)event.param2;
		_waiting = true;
		break;

	case kCSTimeEventSpeech:
		// A line from someone who isn't in the scene. param2 is both its text
		// and its sound.
		_interface->drawTextIdToBubble(event.param2);
		_sound->playSound(event.param2);
		_playingSound = true;

		insertEventAtFront(CSTimeEvent(kCSTimeEventUpdateBubble, 0xffff, 0xffff));
		insertEventAtFront(CSTimeEvent(kCSTimeEventUnknown69, 0xffff, 0xffff));
		break;

	case kCSTimeEventCharSetState:
		_case->getCurrScene()->getChar(event.param1)->_enabled = event.param2;
		break;

	case kCSTimeEventCharSetupRestPos:
		_case->getCurrScene()->getChar(event.param1)->setupRestPos();
		break;

	case kCSTimeEventCharStopAmbients:
		_case->getCurrScene()->getChar(event.param1)->stopAmbients(true);
		break;

	case kCSTimeEventCharRestartAmbients:
		_case->getCurrScene()->getChar(event.param1)->restartAmbients();
		break;

	case kCSTimeEventStopEnvironmentSound:
		warning("ignoring stop environment sound");
		// FIXME
		break;

	case kCSTimeEventWaitForClick:
		// eventIdle() holds the queue until the click.
		_clicked = false;
		_waiting = true;
		break;

	case kCSTimeEventStartMusic:
		warning("ignoring start music");
		// FIXME
		break;

	case kCSTimeEventStopMusic:
		warning("ignoring stop music");
		// FIXME
		break;

	case kCSTimeEventSetMusic:
		warning("ignoring set music");
		// FIXME
		break;

	case kCSTimeEventSymbolsTalk:
	case kCSTimeEventSymbolsOfferItem:
		// Case 16's Shoshoni are talked to in symbols.
		warning("ignoring symbols");
		// FIXME
		break;

	case kCSTimeEventShowSailingPuzzle:
		// Case 11's sea voyage.
		warning("ignoring sailing puzzle");
		// FIXME
		break;

	case kCSTimeEventCharPlaySimultaneousAnim:
		_case->getCurrScene()->getChar(event.param1)->playSimultaneousAnim(event.param2);
		break;

	case kCSTimeEventPlaySound:
		_sound->playSound(event.param2);
		_playingSound = true;
		break;

	case kCSTimeEventSetInsertBeforeChar:
		_case->getCurrScene()->setInsertBeforeChar(event.param1);
		break;

	case kCSTimeEventSetInsertBefore:
		_case->getCurrScene()->setInsertBeforeObject(event.param1);
		break;

	case kCSTimeEventCharSomeNIS55:
		_processingNIS55 = true;
		_case->getCurrScene()->getChar(event.param1)->playNIS(event.param2);
		break;

	case kCSTimeEventShowTextLine:
		_interface->showTextLine(event.param2 != 0);
		break;

	case kCSTimeEventUpdateBubble:
		switch (event.param2) {
		case 0:
			// FIXME
			warning("ignoring bubble update (queue events)");
			break;
		case 1:
			// FIXME
			warning("ignoring bubble update (install)");
			break;
		default:
			_interface->closeBubble();
			break;
		}
		break;

	case kCSTimeEventFadeDown:
		_interface->fadeDown();
		break;

	case kCSTimeEventEndOfCase:
		// param1 is the character and param2 its NIS, as for kCSTimeEventCharPlayNIS.
		// eventIdle() ends the case once the NIS is done.
		_interface->clearTextLine();
		_case->getCurrScene()->getChar(event.param1)->playNIS(event.param2);
		_NISRunning = true;
		break;

	case kCSTimeEventInitScene:
		_interface->displayTextLine("");

		// This ends the scene change's fade.
		_case->getCurrScene()->installPalette();
		_case->installExtraPalettes();

		// FIXME: swapCursor(true)
		break;

	case kCSTimeEventUnknown69:
		// TODO: if persistent text, insert a kCSTimeEventWaitForClick in front of the queue
		break;

	case kCSTimeEventUnknown70:
		if (_case->getCurrConversation()->getState() != (uint)~0 && _case->getCurrConversation()->getState()) {
			_case->getCurrConversation()->finishProcessingQaR();
		} else if (_interface->getHelp()->getState() != (uint)~0 && _interface->getHelp()->getState()) {
			_interface->getHelp()->cleanupAfterFlapping();
		}
		break;

	default:
		error("unknown scene event type %d", event.type);
	}
}

} // End of namespace Mohawk
