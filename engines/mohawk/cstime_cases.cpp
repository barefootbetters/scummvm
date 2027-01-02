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

#include "mohawk/cstime_cases.h"
#include "mohawk/cstime_ui.h"
#include "mohawk/cstime_view.h"
#include "mohawk/resource.h"

#include "common/textconsole.h"

namespace Mohawk {

CSTimeCase1::CSTimeCase1(MohawkEngine_CSTime *vm) : CSTimeCase(vm, 1) {
}

CSTimeCase1::~CSTimeCase1() {
}

bool CSTimeCase1::checkConvCondition(uint16 conditionId) {
	const Common::Array<CSTimeHotspot> &hotspots = getCurrScene()->getHotspots();

	bool gotTorch = _vm->_haveInvItem[1];

	// These are all for conversations in the first scene (with the boatman).
	switch (conditionId) {
	case 0:
		// Got the torch?
		return (gotTorch);
	case 1:
		// Is the bag still on land?
		return (hotspots[5].state == 1);
	case 2:
		// Is the bag on the boat, but player hasn't taken the torch?
		return (hotspots[5].state != 1 && !gotTorch);
	default:
		break;
	}

	return false;
}

bool CSTimeCase1::checkAmbientCondition(uint16 charId, uint16 ambientId) {
	return true;
}

bool CSTimeCase1::checkObjectCondition(uint16 objectId) {
	const Common::Array<CSTimeHotspot> &hotspots = getCurrScene()->getHotspots();

	switch (_currScene) {
	case 1:
		switch (objectId) {
		case 1:
			// Hide bag on boat if it's not there.
			return (hotspots[5].state == 1);
		case 2:
			// Hide bag on land if it's not there.
			return (hotspots[5].state != 1);
		case 3:
			// Hide torch if it's been picked up.
			return (hotspots[4].state == 1);
		default:
			break;
		}
		break;

	case 2:
		// The first note piece.
		return !_vm->getInterface()->getCarmenNote()->havePiece(0);

	case 3:
		// The features representing different stages in the body sequence.
		if (objectId == 6 && _vm->_caseVariable[3] != 0)
			return false;
		else if (objectId == 7 && _vm->_caseVariable[3] != 1)
			return false;
		else if (objectId == 8 && _vm->_caseVariable[3] != 2)
			return false;
		else if (objectId > 8)
			return false;
		break;

	case 4:
		// The second note piece?
		if (objectId == 0)
			return (hotspots[0].state > 0);
		break;

	case 5:
		// The third note piece.
		if (objectId == 1)
			return !_vm->getInterface()->getCarmenNote()->havePiece(2);
		break;

	default:
		break;
	}

	return true;
}

void CSTimeCase1::selectHelpStrings() {
	CSTimeHelp *help = _vm->getInterface()->getHelp();

	if (_currScene == 1) {
		if (_vm->_haveInvItem[1]) {
			// Got the torch, ready to leave.
			help->addQaR(15, 55);
		} else if (getCurrScene()->getHotspot(6).state == 1) {
			// Should get the torch.
			help->addQaR(13, 53);
		} else if (_conversations[0]->getAsked(2, 1)) {
			// Should move the bag.
			help->addQaR(12, 52);
		} else if (_conversations[0]->getAsked(0, 0) || _conversations[0]->getAsked(1, 0) || _conversations[0]->getAsked(2, 0)) {
			// Should keep talking to the boatman.
			help->addQaR(11, 51);
		} else {
			// Should talk to the boatman.
			help->addQaR(10, 50);
		}
	} else {
		if (!_conversations[1]->getAsked(2, 0)) {
			if (!_conversations[1]->getAsked(0, 0) && !_conversations[1]->getAsked(1, 0)) {
				// Should talk to Hatshepsut.
				help->addQaR(16, 56);
			} else {
				// Should ask Hatshepsut what to do.
				help->addQaR(17, 57);
			}
		} else if (!_conversations[2]->getAsked(0, 2) && !_vm->_caseVariable[1]) {
			// Haven't asked the head priest what to do, and we haven't dealt with the body.
			help->addQaR(18, 58);
		}
		if (!_vm->getInterface()->getCarmenNote()->havePiece(0)) {
			// Should get that note piece.
			help->addQaR(14, 54);
		}
		if (_currScene == 5) {
			if (!_vm->getInterface()->getCarmenNote()->havePiece(2)) {
				// Should get the last note piece.
				help->addQaR(28, 68);
			} else {
				// Should work out where that henchman is.
				help->addQaR(29, 69);
			}
		} else {
			if (_conversations[2]->getAsked(0, 2)) {
				if (!_vm->_caseVariable[1]) {
					// We haven't dealt with the body yet.
					help->addQaR(21, 61);
				}
				if (!_scenes[3]->_visitCount) {
					// We haven't checked out that dark tomb.
					help->addQaR(22, 62);
				}
			} else {
				if (_conversations[2]->getAsked(0, 0) || _conversations[2]->getAsked(1, 0) || _conversations[2]->getAsked(2, 0)) {
					// We should keep talking to the head priest.
					help->addQaR(20, 60);
					if (!_scenes[3]->_visitCount) {
						// We haven't checked out that dark tomb.
						help->addQaR(23, 63);
					}
				} else if (_scenes[2]->_visitCount) {
					// We've visited the tomb, but not talked to the head priest.
					help->addQaR(19, 59);
				}
			}
			if (_vm->_caseVariable[2] && !_vm->_caseVariable[1]) {
				// We're in the middle of the body sequence.
				help->addQaR(24, 64);
			}
			if (_scenes[3]->_visitCount) {
				if (_vm->_haveInvItem[1]) {
					// Need to light that torch.
					help->addQaR(25, 65);
				} else if (_vm->_haveInvItem[2] && !_vm->_caseVariable[2]) {
					// Need to start the body sequence.
					help->addQaR(27, 67);
				}
			}
		}
	}

	help->addQaR(99, 0);
}

void CSTimeCase1::handleConditionalEvent(const CSTimeEvent &event) {
	CSTimeEvent newEvent;

	switch (event.param2) {
	case 0:
		// Trying to enter the first room of the tomb.
		if (!_conversations[1]->getAsked(2, 0)) {
			// We need a plan first.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 12352));
		} else if (!_vm->getInterface()->getCarmenNote()->havePiece(0)) {
			// Shouldn't we take a look at that note?
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 10355));
		} else {
			// Onward!
			_vm->addEvent(CSTimeEvent(kCSTimeEventNewScene, event.param1, 3));
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 12551));
		}
		break;

	case 1:
		// Poking at the jars. The response depends on whether the hieroglyphs on the tomb wall
		// have been seen yet or not.
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(),
			_vm->_caseVariable[2] ? 14304 : 14303));
		break;

	case 2:
		// Leaving the dark tomb.
		if (!_vm->getInterface()->getCarmenNote()->havePiece(1)) {
			// Should probably get that note.
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, 16356));
		} else {
			bool doAfter = true;
			if (_vm->_haveInvItem[1]) {
				// Still have the unlit torch.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14553));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14356));
			} else if (_vm->_caseVariable[4]) {
				// Let's start the mummy-making again!
				_vm->_caseVariable[4] = 0;
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14565));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
			} else if (_vm->_caseVariable[2] && !_vm->_caseVariable[6]) {
				// One-time remark after we saw the hieroglyphs.
				_vm->_caseVariable[6] = 1;
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14355));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14563));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
			} else
				doAfter = false;

			if (doAfter) {
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventInitScene, 0xffff, 0xffff));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharSetupRestPos, 1, 0xffff));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
			}

			// Move back to the main room.
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventNewScene, 0xffff, 3));
		}
		break;

	case 3:
		// Body sequence logic.
		if (!_vm->_caseVariable[2]) {
			// We haven't seen the hieroglyphs yet. No guessing!
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14354));
			break;
		}

		switch (event.param1) {
		case 1:
			// Second part.
			if (_vm->_caseVariable[3] == 1) {
				_vm->_caseVariable[3] = 2;
				// Yes, that was the right thing.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14361));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14555));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
				// Update the features.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 8));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, event.param1));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 2, 1));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableFeature, 2, 6));
			} else if (_vm->_caseVariable[3] == 2) {
				// We've already done that part!
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14357));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, event.param1));
			} else {
				incorrectBodySequence(4, 14559, event.param1);
			}
			break;

		case 2:
			// Third/final part.
			if (_vm->_caseVariable[3] == 2) {
				_vm->_caseVariable[1] = 1;
				// Move to the final room (we can't get here without having all the notes so far).
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventNewScene, 0xffff, 5));
				// Yes, that was the right thing. We'll move onward now.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14558));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14556));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
				// Update the features.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 9));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, event.param1));
			} else {
				incorrectBodySequence(9, 14560, event.param1);
			}
			break;

		case 3:
			// First part.
			if (_vm->_caseVariable[3]) {
				// We've already done that part!
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14357));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, event.param1));
			} else {
				_vm->_caseVariable[3] = 1;
				// Yes, that was the right thing.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 14360));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14554));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
				// Update the features.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, event.param1));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 7));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 2, 0));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableFeature, 2, 6));
			}
			break;

		case 4:
			if (_vm->_caseVariable[3] == 2)
				incorrectBodySequence(5, 14561, event.param1);
			else
				incorrectBodySequence(2, 14561, event.param1);
			break;

		case 5:
			if (_vm->_caseVariable[3] == 2)
				incorrectBodySequence(6, 14562, event.param1);
			else
				incorrectBodySequence(3, 14562, event.param1);
			break;

		default:
			break;
		}

		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableFeature, 0xffff, event.param1));
		break;

	case 4:
		// Woven bag dragged.
		if (_conversations[0]->getAsked(2, 1)) {
			// We were asked to move it.
			if (event.param1 == 5) {
				// Yay, the player got it on the boat!
				// Congratulate the player and enable the torch.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 2, 10551));
				getCurrScene()->getHotspot(4).invObjId = 1;
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventEnableHotspot, 0xffff, 6));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 2));
			} else {
				assert(event.param1 < 7);
				// It didn't get dropped onto the boat, so we complain about it.
				newEvent.type = kCSTimeEventCharStartFlapping;
				// Does the Good Guide complain (if we gave it to her, or put it in the inventory)?
				newEvent.param1 = (event.param1 == 1 || event.param1 == 6) ? getCurrScene()->getHelperId() : 2;
				// Which string?
				static const uint16 strings[7] = { 30201, 30103, 30202, 30203, 30203, 0, 10352};
				newEvent.param2 = strings[event.param1];
				_vm->insertEventAtFront(newEvent);
			}
		} else {
			// We're just randomly moving the woven bag!
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 10351));

			if (event.param1 == 5) {
				// This went onto the boat hotspot, so the bag was removed; put it back.
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventEnableHotspot, 0xffff, 5));
				_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 1));
			}
		}
		break;

	case 5:
		// We're ready to shove off!
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 10356));
		break;

	case 6:
		// Trying to leave the first scene by walking.
		if (_vm->_haveInvItem[1]) {
			// If you have the torch, the Good Guide prods you to use the boat.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 10305));
		} else {
			// Otherwise, the boatman tells you that you can't leave yet.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 2, 10506));
		}
		break;

	case 7:
		// Clicking on the woven bag.
		if (_conversations[0]->getAsked(2, 0)) {
			// If we were asked to move it, the Good Guide prods us to try dragging.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, getCurrScene()->getHelperId(), 10306));
		} else {
			// Otherwise, the boatman tells us what it is.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 2, 10502));
		}
		break;

	case 8:
		// One-time-only reminder that you can re-ask questions.
		if (_vm->_caseVariable[7])
			break;
		_vm->_caseVariable[7] = 1;
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, 12359));
		break;

	case 9:
		// Trying to give the torch to the Good Guide; you get a different message
		// depending on whether it's already in your inventory or not.
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, _vm->_haveInvItem[1] ? 9906 : 30119));
		break;

	default:
		error("unknown Conditional Event type %d for case 1", event.param2);
	}
}

void CSTimeCase1::incorrectBodySequence(uint16 stage, uint16 speech, uint16 feature) {
	// (This adds events backwards, so read from the bottom up.)

	// You did it wrong! Set the case variable for leaving the dark tomb, and get sent there.
	_vm->_caseVariable[4] = 1;
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventNewScene, 0xffff, 4));

	CSTimeEvent event;
	event.type = kCSTimeEventCharStartFlapping;
	event.param1 = getCurrScene()->getHelperId();
	if (!_vm->_caseVariable[5]) {
		// The first time, you get a nice "let's have another look" suggestion.
		event.param2 = 14353;
		_vm->_caseVariable[5] = 1;
	} else if (_vm->_rnd->getRandomBit()) {
		// Randomly repeat that suggestion...
		event.param2 = 14353;
	} else {
		// Or else something a little grumpier.
		event.param2 = 14358 + _vm->_rnd->getRandomBit();
	}
	_vm->insertEventAtFront(event);

	// "What a mess!"
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14557));
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 1, 1));
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));

	// Enable the head priest(?!).
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharSetState, 1, 1));

	// Explain what went wrong.
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, speech));
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBefore, 0, 0xffff));
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 1, 0));

	// Reset the features, with an animation if necessary.
	if (stage == 9) {
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, 9));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, feature));
	} else {
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, stage + 8));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, feature));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 2, 1));
		event.type = kCSTimeEventDisableFeature;
		event.param1 = 2;
		if (_vm->_caseVariable[3] == 0)
			event.param2 = 6;
		else if (_vm->_caseVariable[3] == 1)
			event.param2 = 7;
		else
			event.param2 = 8;
		_vm->insertEventAtFront(event);
	}

	// And so, we're back to the beginning of the body sequence.
	_vm->_caseVariable[3] = 0;
}

// Case 3: Julius Caesar's Rome. The sewer's pipes, the pump and the town's
// water.

// What the case variables hold (0x4e3624 in the Windows TIME32.EXE).
enum {
	kCase3Solved = 1,
	// The pipes in the sewer. The middle takes two, the lower id first.
	kCase3Center1 = 2,
	kCase3Center2 = 3,
	kCase3LeftSlot = 4,
	kCase3RightSlot = 5,
	// The water in town: 0 is off, 1 is right and 2 is wrong. The latrine's
	// is only ever 1 or 2.
	kCase3FountainWater = 6,
	kCase3LatrineWater = 7,
	kCase3BathWater = 8,
	kCase3FailedTries = 9,
	kCase3PlumberRemarked = 10,
	kCase3Pumped = 11,
	kCase3PumpedWithoutLeak = 12,
	kCase3JustPumped = 13,
	kCase3Leaked = 14,
	// A bit for each remark made only once.
	kCase3RemarksMade = 15
};

// The pipes are inventory objects 1 to 8. The elbows join the pipe on the
// left to the one above (1) or below (2), and the pipe on the right to the
// one below (3) or above (4). Then there's a vertical pipe, a vertical
// one-way pipe, another vertical pipe and a horizontal one.
enum {
	kCase3Pipes = 8,
	kCase3OneWayPipe = 6,
	kCase3HorizontalPipe = 8
};

// The sewer's hotspots.
enum {
	kCase3CenterHotspot = 6,
	kCase3LeftSlotHotspot = 7,
	kCase3RightSlotHotspot = 8,
	kCase3FirstFloorHotspot = 14,
	kCase3LastFloorHotspot = 21,
	kCase3DropHotspot = 22
};

// Where each pipe goes, as a hotspot and a feature of the sewer (0x4c624e).
static const uint16 kCase3FloorHotspots[kCase3Pipes + 1] = { 0, 19, 17, 16, 14, 15, 18, 20, 21 };
static const uint16 kCase3FloorFeatures[kCase3Pipes + 1] = { 0, 20, 18, 17, 15, 16, 19, 21, 22 };
static const uint16 kCase3CenterHotspots[kCase3Pipes + 1] = { 0, 0, 2, 3, 1, 5, 5, 5, 4 };
static const uint16 kCase3CenterFeatures[kCase3Pipes + 1] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
// 0xffff is a pipe that doesn't fit.
static const uint16 kCase3LeftSlotFeatures[kCase3Pipes + 1] = { 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 9, 11, 13, 0xffff };
static const uint16 kCase3RightSlotFeatures[kCase3Pipes + 1] = { 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 10, 12, 14, 0xffff };

CSTimeCase3::CSTimeCase3(MohawkEngine_CSTime *vm) : CSTimeCase(vm, 3) {
}

CSTimeCase3::~CSTimeCase3() {
}

uint16 CSTimeCase3::getSceneResourceId(uint sceneId) {
	// Caesar's house has its own set of art once we've been to town
	// (0x41ba41).
	if (sceneId == 1 && _scenes[1]->_visitCount > 0)
		return 16000;

	return CSTimeCase::getSceneResourceId(sceneId);
}

bool CSTimeCase3::checkConvCondition(uint16 conditionId) {
	// 0x419f6b.
	switch (conditionId) {
	case 1:
		// Is the bath without water?
		return _vm->_caseVariable[kCase3BathWater] == 0;
	case 2:
		// Is the bath's water wrong?
		return _vm->_caseVariable[kCase3BathWater] == 2;
	case 3:
		// Is there still a sewer to fix?
		return _vm->_caseVariable[kCase3Solved] == 0;
	case 4:
		return false;
	default:
		break;
	}

	return true;
}

bool CSTimeCase3::checkAmbientCondition(uint16 charId, uint16 ambientId) {
	// 0x41a22b. The third character in town is the water.
	if (_currScene != 2 || charId != 2)
		return true;

	switch (ambientId) {
	case 0:
		return _vm->_caseVariable[kCase3FountainWater] == 1;
	case 1:
		return _vm->_caseVariable[kCase3FountainWater] == 2;
	case 2:
		return _vm->_caseVariable[kCase3BathWater] == 1;
	case 3:
		return _vm->_caseVariable[kCase3BathWater] == 2;
	default:
		break;
	}

	return true;
}

bool CSTimeCase3::checkObjectCondition(uint16 objectId) {
	// 0x41a2ed.
	CSTimeCarmenNote *note = _vm->getInterface()->getCarmenNote();

	switch (_currScene) {
	case 1:
		// The first note piece.
		if (objectId == 0)
			return !note->havePiece(0);
		break;

	case 2:
		if (objectId < 2)
			return false;
		if (objectId == 2)
			return _vm->_caseVariable[kCase3LatrineWater] != 1;
		break;

	case 3:
		if (objectId == 0) {
			// The third note piece.
			return !note->havePiece(2);
		} else if (objectId <= kCase3Pipes) {
			// The pipes in the middle.
			return isPipeInCenter(objectId);
		} else if (objectId <= 14) {
			// The pipes in the slots, left and right in turn.
			uint16 slot = (objectId & 1) ? kCase3LeftSlot : kCase3RightSlot;
			return _vm->_caseVariable[slot] == 5 + (objectId - 9) / 2;
		} else if (objectId <= 22) {
			// The pipes on the floor.
			return getCurrScene()->getHotspot(objectId - 1).state > 0;
		}
		break;

	default:
		break;
	}

	return true;
}

void CSTimeCase3::selectHelpStrings() {
	// 0x419ff4.
	CSTimeHelp *help = _vm->getInterface()->getHelp();
	bool solved = _vm->_caseVariable[kCase3Solved] != 0;

	if (!_scenes[1]->_visitCount) {
		// Haven't been to town.
		help->addQaR(10, 50);
	} else if (_currScene == 2 && !_scenes[2]->_visitCount) {
		// In town, and haven't been to the sewer.
		help->addQaR(11, 51);
	} else if (_scenes[2]->_visitCount && !askedHowToHelp()) {
		// Should talk to the plumber.
		help->addQaR(12, 52);
	} else if (solved) {
		// The water's right. It's time for the note, and then for the cuffs.
		if (_vm->getInterface()->getInventoryDisplay()->getCuffsState())
			help->addQaR(14, 54);
		else
			help->addQaR(13, 53);
	} else if (askedHowToHelp()) {
		// Should fix the pipes.
		help->addQaR(15, 55);
	}

	if (!solved) {
		if (help->getAsked(15))
			help->addQaR(21, 61);
		if (_vm->_caseVariable[kCase3Pumped]) {
			// A hint about the pipes in the middle.
			if (isPipeInCenter(4))
				help->addQaR(22, 62);
			else
				help->addQaR(16, 56);
		}
		if (_currScene == 3 && (_vm->_caseVariable[kCase3FountainWater] == 2 || _vm->_caseVariable[kCase3BathWater] == 2))
			help->addQaR(17, 57);
		if (!_vm->_caseVariable[kCase3PumpedWithoutLeak] && allPipesPlaced())
			help->addQaR(20, 60);
	}

	if (_currScene == 2) {
		if (!_scenes[2]->_visitCount)
			help->addQaR(18, 58);
		if (_vm->_caseVariable[kCase3BathWater] == 2 || _vm->_caseVariable[kCase3FountainWater] == 2)
			help->addQaR(19, 59);
	}

	help->addQaR(90, 0);
}

void CSTimeCase3::handleConditionalEvent(const CSTimeEvent &event) {
	// 0x41a68e. (Events are added at the front backwards, so read each part
	// from the bottom up.)
	uint16 *vars = _vm->_caseVariable;

	switch (event.param2) {
	case 1:
		// Arriving at Caesar's house again.
		if (!vars[kCase3Solved]) {
			talk(2, 10556);
			talk(0, 10354);
			talk(2, 10555);
		} else if (getCurrScene()->getChar(2)->_unknown2) {
			// Caesar thanks us, and leaves.
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 2, 0));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventSetInsertBeforeChar, 0, 0));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventUnknown26, 2, 0));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 2, 1));
			talk(2, 10558);
			talk(0, 10355);
			talk(2, 10557);
		}
		break;

	case 2:
		// Caesar talks, if he's there.
		if (caesarIsHere())
			talk(2, event.param1);
		break;

	case 3:
		// The Good Guide talks, if Caesar's there.
		if (caesarIsHere())
			talk(0, event.param1);
		break;

	case 4:
		// Trying to walk into town.
		if (!_conversations[0]->getAsked(2, 2)) {
			// We haven't offered to help.
			talk(2, 10502);
		} else {
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventNewScene, 0xffff, 2));
			if (caesarIsHere())
				talk(2, 10501);
		}
		break;

	case 5:
		// Clicking on the bath.
		if (vars[kCase3BathWater] == 0)
			talk(1, 12501);
		else
			talk(1, vars[kCase3BathWater] == 1 ? 12503 : 12502);
		break;

	case 6:
		// Clicking on the latrine.
		if (doOnce(0)) {
			talk(1, 12552);
			talk(0, 12351);
		}
		talk(1, vars[kCase3LatrineWater] == 1 ? 12505 : 12504);
		break;

	case 7:
		// Clicking on the fountain.
		if (!vars[kCase3Pumped]) {
			talk(0, 12353);
			talk(1, 12506);
		} else if (vars[kCase3FountainWater] == 0) {
			talk(1, 12506);
		} else if (vars[kCase3FountainWater] == 1) {
			talk(1, 12508);
		} else {
			talk(0, 12352);
			talk(1, 12507);
		}
		break;

	case 8:
		// Back in the sewer. If that's from a try which didn't work, the
		// remarks turn into hints.
		if (vars[kCase3Solved]) {
			if (caesarIsHere())
				talk(1, 14560);
		} else if (vars[kCase3JustPumped]) {
			vars[kCase3FailedTries]++;
			switch (vars[kCase3FailedTries]) {
			case 1:
				talk(1, 14565);
				talk(0, 14356);
				talk(1, 14564);
				break;
			case 2:
				talk(1, 14559);
				talk(0, 14355);
				talk(1, 14558);
				break;
			case 3:
			case 4:
			case 5:
			case 6:
			case 7:
				talk(0, 14357);
				talk(1, 14566);
				break;
			case 8:
			case 14: {
				// The Good Guide gives the hint unasked, unless we've had it.
				bool rightElbow = isPipeInCenter(4);
				if (vars[kCase3FailedTries] == 14 || !_vm->getInterface()->getHelp()->getAsked(rightElbow ? 22 : 16))
					talk(0, rightElbow ? 5962 : 5956);
				vars[kCase3FailedTries] = 8;
				break;
			}
			default:
				break;
			}
		}
		vars[kCase3JustPumped] = 0;
		break;

	case 9:
		// Clicking on the pump.
		if (vars[kCase3Solved]) {
			talk(1, 14562);
			break;
		}
		pumpWater(true);
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventWaitForSimultaneousAnims, 0, 0));
		playWater(1, 0);
		playWater(0, 5);
		if (!vars[kCase3Pumped]) {
			vars[kCase3Pumped] = 1;
			talk(0, 14354);
			talk(1, 14554);
		}
		break;

	case 10:
		// The plumber's remark on the pump.
		if (vars[kCase3Solved]) {
			talk(1, 14562);
		} else if (!vars[kCase3PlumberRemarked]) {
			vars[kCase3PlumberRemarked] = 1;
			talk(1, 14505);
		} else {
			talk(1, _vm->_rnd->getRandomNumberRng(14506, 14507));
		}
		break;

	case 11:
		// In town after pumping: what the bather makes of the water.
		if (vars[kCase3BathWater] == 2) {
			talk(1, 12553);
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 1, _scenes[1]->getChar(1)->_enabled ? 0 : 2));
		} else if (vars[kCase3Solved] && !_vm->getInterface()->getCarmenNote()->havePiece(1)) {
			// The second note piece.
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddNotePiece, 0xffff, 1));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlayNIS, 1, 1));
			talk(1, 12554);
		}
		break;

	case 12:
		// Setting up the town.
		vars[kCase3LatrineWater] = 2;
		_scenes[1]->getChar(1)->_enabled = false;
		break;

	case 13:
		talk(0, _vm->_rnd->getRandomNumberRng(30106, 30107));
		break;

	case 14:
		dropPipe(event.param1, kCase3Center1);
		break;

	case 15:
		dropPipe(event.param1, kCase3LeftSlot);
		break;

	case 16:
		dropPipe(event.param1, kCase3RightSlot);
		break;

	case 17:
		// Letting go of a pipe. It goes back to the floor, unless it found a
		// place, and the empty places stop taking pipes.
		if (event.param1 != 0xffff) {
			assert(event.param1 <= kCase3Pipes);
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, kCase3FloorFeatures[event.param1]));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventEnableHotspot, 0xffff, kCase3FloorHotspots[event.param1]));
		}
		if (!vars[kCase3RightSlot])
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, kCase3RightSlotHotspot));
		if (!vars[kCase3LeftSlot])
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, kCase3LeftSlotHotspot));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, kCase3CenterHotspot));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, kCase3DropHotspot));
		break;

	case 18: {
		// Picking up a pipe. Its home is the floor again.
		uint16 pipe = event.param1;
		assert(pipe <= kCase3Pipes);
		if (getCurrScene()->getCurrentHotspot() < kCase3CenterHotspot)
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, getCurrScene()->getCurrentHotspot()));
		if (removePipe(pipe)) {
			// Without it there's no water in town.
			vars[kCase3FountainWater] = 0;
			vars[kCase3LatrineWater] = 2;
			vars[kCase3BathWater] = 0;
		}
		_inventoryObjs[pipe]->featureId = kCase3FloorFeatures[pipe];
		_inventoryObjs[pipe]->hotspotId = kCase3FloorHotspots[pipe];
		break;
	}

	case 19:
		// Giving a pipe to the Good Guide.
		talk(0, askedHowToHelp() ? 30105 : 14303);
		break;

	case 20:
		// Giving a pipe to the plumber.
		if (askedHowToHelp())
			talk(1, 30401);
		else
			talk(0, 14303);
		break;

	case 21:
		if (!askedHowToHelp())
			talk(0, 14303);
		break;

	case 22:
		// Asking how to help. The plumber shows what the pump does now.
		if (askedHowToHelp())
			break;
		pumpWater(false);
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventWaitForSimultaneousAnims, 0, 0));
		playWater(1, 0);
		playWater(0, 5);
		talk(1, 14568);
		break;

	case 23:
		if (doOnce(1)) {
			talk(1, 14551);
			talk(0, 14351);
		}
		break;

	case 24:
		if (doOnce(2)) {
			talk(1, 14552);
			talk(0, 14352);
		}
		break;

	case 25:
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventPlaySound, 0xffff, 14151));
		break;

	default:
		error("unknown Conditional Event type %d for case 3", event.param2);
	}
}

void CSTimeCase3::talk(uint16 charId, uint16 speech) {
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharStartFlapping, charId, speech));
}

void CSTimeCase3::playWater(uint16 charId, uint16 anim) {
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCharPlaySimultaneousAnim, charId, anim));
}

bool CSTimeCase3::doOnce(uint bit) {
	// 0x41ba60 and 0x41ba80.
	if (_vm->_caseVariable[kCase3RemarksMade] & (1 << bit))
		return false;

	_vm->_caseVariable[kCase3RemarksMade] |= 1 << bit;
	return true;
}

bool CSTimeCase3::caesarIsHere() {
	return _scenes[0]->getChar(2)->_unknown2 != 0;
}

bool CSTimeCase3::askedHowToHelp() {
	return _conversations[2]->getAsked(1, 1);
}

bool CSTimeCase3::isPipeInCenter(uint16 pipe) {
	return _vm->_caseVariable[kCase3Center1] == pipe || _vm->_caseVariable[kCase3Center2] == pipe;
}

bool CSTimeCase3::allPipesPlaced() {
	return _vm->_caseVariable[kCase3Center1] && _vm->_caseVariable[kCase3Center2] &&
		_vm->_caseVariable[kCase3LeftSlot] && _vm->_caseVariable[kCase3RightSlot];
}

bool CSTimeCase3::placePipe(uint16 pipe, uint16 slot) {
	// 0x41bab0.
	uint16 *vars = _vm->_caseVariable;

	if (!vars[slot]) {
		vars[slot] = pipe;
		return true;
	}

	if (slot != kCase3Center1 || vars[kCase3Center2])
		return false;

	// The middle takes a second pipe only if the two don't overlap: opposite
	// elbows, or a vertical and a horizontal pipe.
	uint16 first = MIN(vars[kCase3Center1], pipe);
	uint16 second = MAX(vars[kCase3Center1], pipe);
	bool fits = (first == 1 && second == 3) || (first == 2 && second == 4) ||
		(first > 4 && first < kCase3HorizontalPipe && second == kCase3HorizontalPipe);
	if (!fits)
		return false;

	vars[kCase3Center1] = first;
	vars[kCase3Center2] = second;
	return true;
}

bool CSTimeCase3::removePipe(uint16 pipe) {
	// 0x41bbe0.
	uint16 *vars = _vm->_caseVariable;

	if (vars[kCase3RightSlot] == pipe) {
		vars[kCase3RightSlot] = 0;
	} else if (vars[kCase3LeftSlot] == pipe) {
		vars[kCase3LeftSlot] = 0;
	} else if (vars[kCase3Center2] == pipe) {
		vars[kCase3Center2] = 0;
	} else if (vars[kCase3Center1] == pipe) {
		vars[kCase3Center1] = vars[kCase3Center2];
		vars[kCase3Center2] = 0;
	} else {
		return false;
	}

	return true;
}

void CSTimeCase3::dropPipe(uint16 pipe, uint16 slot) {
	assert(pipe >= 1 && pipe <= kCase3Pipes);

	uint16 hotspotId, featureId;
	if (slot == kCase3LeftSlot) {
		hotspotId = kCase3LeftSlotHotspot;
		featureId = kCase3LeftSlotFeatures[pipe];
	} else if (slot == kCase3RightSlot) {
		hotspotId = kCase3RightSlotHotspot;
		featureId = kCase3RightSlotFeatures[pipe];
	} else {
		hotspotId = kCase3CenterHotspots[pipe];
		featureId = kCase3CenterFeatures[pipe];
	}

	if (!askedHowToHelp()) {
		// We should ask the plumber first.
		talk(0, 14303);
	} else if (featureId == 0xffff) {
		// It doesn't fit there.
		talk(1, _vm->_rnd->getRandomNumberRng(30403, 30404));
	} else if (!placePipe(pipe, slot)) {
		// There's a pipe in the way.
		talk(1, _vm->_rnd->getRandomNumberRng(30406, 30407));
	} else {
		if (slot == kCase3Center1 && _vm->_caseVariable[kCase3Center2] == kCase3HorizontalPipe && pipe != kCase3HorizontalPipe) {
			// Keep the horizontal pipe in front of the vertical one.
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, kCase3HorizontalPipe));
			_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventDisableFeature, 0xffff, kCase3HorizontalPipe));
		}
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, featureId));
		_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventEnableHotspot, 0xffff, hotspotId));
		_inventoryObjs[pipe]->featureId = featureId;
		_inventoryObjs[pipe]->hotspotId = hotspotId;
		getCurrScene()->getHotspot(hotspotId).invObjId = pipe;
		checkAllPipesPlaced();
		return;
	}

	// Back to the floor.
	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventCondition, pipe, 17));
}

void CSTimeCase3::checkAllPipesPlaced() {
	// 0x419ee9.
	if (allPipesPlaced() && doOnce(3))
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, 14567));
}

void CSTimeCase3::pumpWater(bool comment) {
	// 0x419420: where the water goes with the pipes as they are. It either
	// leaks in the sewer, or gets to town and takes us there.
	uint16 *vars = _vm->_caseVariable;

	bool elbow1 = isPipeInCenter(1);
	bool elbow2 = isPipeInCenter(2);
	bool elbow3 = isPipeInCenter(3);
	bool elbow4 = isPipeInCenter(4);
	bool vertical = isPipeInCenter(5) || isPipeInCenter(kCase3OneWayPipe) || isPipeInCenter(7);
	bool horizontal = isPipeInCenter(kCase3HorizontalPipe);
	// Water gets through a slot's pipe both ways, unless it's the one-way pipe.
	bool left = vars[kCase3LeftSlot] != 0;
	bool leftOpen = left && vars[kCase3LeftSlot] != kCase3OneWayPipe;
	bool right = vars[kCase3RightSlot] != 0;
	bool rightOpen = right && vars[kCase3RightSlot] != kCase3OneWayPipe;

	_vm->insertEventAtFront(CSTimeEvent(kCSTimeEventWaitForSimultaneousAnims, 0, 0));

	// Where it leaks, as the third character's animations.
	int leaks[] = { -1, -1, -1, -1, -1, -1, -1 };
	if (!elbow1 && !elbow4 && !vertical)
		leaks[0] = 5;

	if (vertical && rightOpen && left && !horizontal)
		leaks[1] = 3;
	else if (left && !elbow4 && !horizontal && !elbow3)
		leaks[1] = 2;

	if (elbow4 && leftOpen && right && !elbow2)
		leaks[2] = 1;
	else if (right && !elbow2 && !elbow3 && !vertical)
		leaks[2] = 0;

	if (!left)
		leaks[3] = (vertical && rightOpen) ? 9 : 8;

	if (elbow4 && !left)
		leaks[4] = 7;
	else if (right && elbow3 && !left)
		leaks[4] = 6;

	if (!right)
		leaks[5] = (elbow4 && leftOpen) ? 13 : 12;

	if (vertical && !right)
		leaks[6] = 11;
	else if (left && elbow3 && !right)
		leaks[6] = 10;

	bool leak = false;
	for (uint i = 0; i < ARRAYSIZE(leaks); i++) {
		if (leaks[i] < 0)
			continue;
		playWater(2, leaks[i]);
		leak = true;
	}

	// Does the latrine's water get to the trough?
	bool drains = elbow4 || (vertical && rightOpen && left);

	if (leak) {
		if (drains)
			playWater(2, 15);
		else if (left || (right && elbow3))
			playWater(2, 14);
		playWater(0, 8);
		playWater(1, 2);
		if (comment) {
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, vars[kCase3Leaked] ? 14553 : 14563));
			vars[kCase3Leaked] = 1;
		}
		return;
	}

	if ((elbow4 && leftOpen) || (vertical && rightOpen)) {
		vars[kCase3BathWater] = 2;
	} else {
		vars[kCase3BathWater] = 1;
		// The bather's idle animations play now.
		_scenes[1]->getChar(1)->_enabled = true;
	}
	vars[kCase3LatrineWater] = (vertical && !rightOpen) ? 2 : 1;
	vars[kCase3FountainWater] = ((elbow2 && !leftOpen && right) || (horizontal && !rightOpen)) ? 1 : 2;

	if (vars[kCase3BathWater] == 1 && vars[kCase3LatrineWater] == 1 && vars[kCase3FountainWater] == 1) {
		vars[kCase3Solved] = 1;
		_conversations[2]->setSecondGreeting(6112);
		// The pipes stay where they are.
		for (uint i = 1; i <= kCase3RightSlotHotspot; i++)
			_scenes[2]->getHotspot(i).invObjId = 0xffff;
		for (uint i = kCase3FirstFloorHotspot; i <= kCase3LastFloorHotspot; i++)
			_scenes[2]->getHotspot(i).invObjId = 0xffff;
	}

	playWater(0, drains ? 7 : 6);
	playWater(1, 1);
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 1, vars[kCase3PumpedWithoutLeak] ? 14556 : 14555));
	vars[kCase3PumpedWithoutLeak] = 1;
	_vm->addEvent(CSTimeEvent(kCSTimeEventNewScene, 1, 2));
	_vm->addEvent(CSTimeEvent(kCSTimeEventInitScene, 1, 2));
	_vm->addEvent(CSTimeEvent(kCSTimeEventCondition, 1, 11));
	if (!vars[kCase3Solved])
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, _vm->_rnd->getRandomNumberRng(12356, 12357)));
	vars[kCase3JustPumped] = 1;
}

// What the case variables hold (0x4e3624 in the Windows TIME32.EXE). The
// case's data sets most of them, to 0xffff.
enum {
	// The crewmen who are done with their work, and come to the shore.
	kCase4IvorReady = 1,
	kCase4OlafReady = 2,
	kCase4TyrkirReady = 3,
	kCase4BoulderRolled = 4,
	kCase4TyrkirSeen = 5,
	// The vote on the shore, the Thing.
	kCase4Thing = 7,
	// The grapes on each riverstone, from the nearest to Tyrkir on.
	kCase4GrapesOnStone1 = 8,
	kCase4GrapesOnStone2 = 9,
	kCase4GrapesOnStone3 = 10,
	kCase4TriedForGrapes = 11,
	kCase4SilverTaken = 12
};

enum {
	kCase4ThingNotHeld = 0,
	kCase4ThingTied = 1,
	kCase4ThingSettled = 2
};

enum {
	kCase4BattleAxe = 1,
	kCase4Grapes = 2,
	kCase4Silver = 3
};

enum {
	kCase4ConvIvor = 0,
	kCase4ConvLeif = 1,
	kCase4ConvOlaf = 2,
	kCase4ConvTyrkir = 3,
	kCase4ConvThing = 4,
	kCase4ConvJoinVote = 5,
	// Leif's questions about the days of the week.
	kCase4ConvFirstQuestion = 6,
	kCase4ConvLastQuestion = 9
};

// On the shore, in scene 7.
enum {
	kCase4CharLeif = 2,
	kCase4CharIvor = 3,
	kCase4CharOlaf = 4,
	kCase4CharTyrkir = 5
};

enum {
	kCase4HotspotLeif = 1,
	kCase4HotspotIvor = 2,
	kCase4HotspotOlaf = 3,
	kCase4HotspotTyrkir = 4,
	kCase4HotspotCrew = 9
};

// On the riverbank, in scene 4.
enum {
	kCase4HotspotTyrkirInRiver = 1,
	kCase4HotspotStone1 = 2,
	kCase4HotspotStone2 = 3,
	kCase4HotspotStone3 = 4,
	kCase4HotspotRiverNote = 5,
	kCase4HotspotSilver = 6,
	kCase4HotspotRockPile = 7,
	kCase4HotspotWater = 10
};

CSTimeCase4::CSTimeCase4(MohawkEngine_CSTime *vm) : CSTimeCase(vm, 4) {
}

CSTimeCase4::~CSTimeCase4() {
}

uint16 CSTimeCase4::getSceneResourceId(uint sceneId) {
	// The riverbank has its own set of art after the first visit (0x41dd9d).
	if (sceneId == 4 && _scenes[3]->_visitCount != 1)
		return 28000;

	return CSTimeCase::getSceneResourceId(sceneId);
}

bool CSTimeCase4::checkConvCondition(uint16 conditionId) {
	// 0x41bc70.
	if (conditionId != 1)
		return true;

	// Have two of the crew turned us down, and is someone still at work?
	uint refusals = 0;
	if (_conversations[kCase4ConvIvor]->getAsked(2, 0))
		refusals++;
	if (_conversations[kCase4ConvOlaf]->getAsked(2, 0))
		refusals++;
	if (_conversations[kCase4ConvTyrkir]->getAsked(2, 0))
		refusals++;

	return refusals >= 2 && !crewIsReady();
}

bool CSTimeCase4::checkAmbientCondition(uint16 charId, uint16 ambientId) {
	// 0x41c0b2.
	const uint16 *vars = _vm->_caseVariable;

	switch (_currScene) {
	case 1:
		return ambientId != 1;

	case 2:
		// The second character in the settlement is the crew at the shore,
		// in the distance.
		if (charId != 1)
			break;
		switch (ambientId) {
		case 1:
			return vars[kCase4IvorReady] && vars[kCase4Thing] != kCase4ThingSettled;
		case 2:
			return vars[kCase4Thing] != kCase4ThingSettled;
		case 3:
			return vars[kCase4OlafReady] && !vars[kCase4TyrkirReady] && vars[kCase4Thing] != kCase4ThingSettled;
		case 4:
			return vars[kCase4TyrkirReady] && !vars[kCase4OlafReady] && vars[kCase4Thing] != kCase4ThingSettled;
		case 5:
			return vars[kCase4TyrkirReady] && vars[kCase4OlafReady] && vars[kCase4Thing] != kCase4ThingSettled;
		default:
			break;
		}
		break;

	case 4:
		// The silver's glint.
		if (charId == 2 && ambientId == 0)
			return getCurrScene()->getHotspot(kCase4HotspotSilver).state == 1;
		break;

	default:
		break;
	}

	return true;
}

bool CSTimeCase4::checkObjectCondition(uint16 objectId) {
	// 0x41c226.
	const uint16 *vars = _vm->_caseVariable;
	CSTimeCarmenNote *note = _vm->getInterface()->getCarmenNote();
	CSTimeScene *scene = getCurrScene();

	switch (_currScene) {
	case 1:
		// Leif's ship, until the scene's opening takes it away.
		if (objectId == 0)
			return scene->getHotspot(2).state != 1;
		return false;

	case 2:
		if (objectId == 0)
			return !note->havePiece(0);
		if (objectId == 1)
			return false;
		break;

	case 3:
		if (objectId == 0)
			return !_vm->_haveInvItem[kCase4BattleAxe];
		if (objectId == 1)
			return !note->havePiece(1);
		break;

	case 4:
		switch (objectId) {
		case 0:
			return !vars[kCase4TyrkirSeen];
		case 1:
			return !note->havePiece(2);
		case 2:
			return scene->getHotspot(kCase4HotspotRockPile).state > 0;
		case 3:
			return scene->getHotspot(kCase4HotspotSilver).state > 0;
		case 4:
			return scene->getHotspot(kCase4HotspotRockPile).state != 1;
		case 7:
			return vars[kCase4GrapesOnStone3] && !vars[kCase4TyrkirReady];
		case 8:
			// Tyrkir on the second stone.
			return scene->getHotspot(kCase4HotspotRockPile).state != 1 &&
				scene->getHotspot(kCase4HotspotStone1).state != 1 && !vars[kCase4TyrkirReady];
		default:
			return false;
		}

	case 5:
		switch (objectId) {
		case 0:
			return scene->getHotspot(2).state > 0;
		case 1:
			return vars[kCase4BoulderRolled] != 0;
		case 2:
			if (!vars[kCase4BoulderRolled])
				return false;
			// The Good Guide stands on the rock.
			scene->getChar(0)->_enabled = false;
			return true;
		case 3:
			return scene->getHotspot(3).state > 0;
		default:
			break;
		}
		break;

	case 6:
		// The boulder and the stump.
		if (objectId < 2)
			return !vars[kCase4BoulderRolled];
		break;

	case 7:
		if (objectId < 2)
			return false;
		break;

	case 8:
	case 9:
		return false;

	default:
		break;
	}

	return true;
}

void CSTimeCase4::selectHelpStrings() {
	// 0x41bd61.
	const uint16 *vars = _vm->_caseVariable;
	CSTimeHelp *help = _vm->getInterface()->getHelp();
	bool cuffsAreOn = _vm->getInterface()->getInventoryDisplay()->getCuffsState();
	bool settled = vars[kCase4Thing] == kCase4ThingSettled;
	bool atShip = _currScene == 7 || _currScene == 8;

	if (!crewIsReady()) {
		// Should talk to Leif, and then to his crew.
		if (hasTalkedTo(kCase4ConvLeif) || _conversations[kCase4ConvLeif]->getAsked(3, 0))
			help->addQaR(11, 51);
		else
			help->addQaR(10, 50);
	} else if (!atShip && !settled) {
		// Should go back to the shore.
		help->addQaR(12, 52);
	}

	// Who each crewman is, what he needs, and that we have it.
	if (!vars[kCase4OlafReady]) {
		if (!hasTalkedTo(kCase4ConvOlaf)) {
			if (_currScene == 6)
				help->addQaR(22, 63);
		} else if (!_vm->_haveInvItem[kCase4BattleAxe]) {
			help->addQaR(13, 53);
		} else {
			help->addQaR(14, 54);
		}
	}

	if (!vars[kCase4IvorReady]) {
		if (!hasTalkedTo(kCase4ConvIvor)) {
			if (_currScene == 3)
				help->addQaR(23, 64);
		} else if (!_vm->_haveInvItem[kCase4Silver]) {
			help->addQaR(15, 55);
		} else {
			help->addQaR(16, 56);
		}
	}

	if (!vars[kCase4TyrkirReady]) {
		if (!hasTalkedTo(kCase4ConvTyrkir)) {
			if (_currScene == 4)
				help->addQaR(24, 65);
		} else if (!_vm->_haveInvItem[kCase4Grapes]) {
			help->addQaR(17, 57);
		} else {
			help->addQaR(18, 58);
		}
	}

	if (settled) {
		// The raid waits for the note.
		if (!cuffsAreOn)
			help->addQaR(20, 61);
		else if (!atShip)
			help->addQaR(26, 67);
	}

	if (_currScene == 7 && vars[kCase4Thing] == kCase4ThingTied && cuffsAreOn)
		help->addQaR(21, 62);
	if (_currScene == 8)
		help->addQaR(25, 66);

	help->addQaR(99, 0);
}

void CSTimeCase4::handleConditionalEvent(const CSTimeEvent &event) {
	// 0x41c54e. (Events are added at the front backwards, so read each part
	// from the bottom up.)
	uint16 *vars = _vm->_caseVariable;
	uint16 helper = getCurrScene()->getHelperId();
	bool cuffsAreOn = _vm->getInterface()->getInventoryDisplay()->getCuffsState();

	switch (event.param2) {
	case 1:
		// Walking to the shore: who's there.
		if (vars[kCase4Thing] == kCase4ThingSettled)
			break;
		if (vars[kCase4IvorReady])
			setCrewmanAshore(kCase4CharIvor, kCase4HotspotIvor, true);
		if (vars[kCase4OlafReady])
			setCrewmanAshore(kCase4CharOlaf, kCase4HotspotOlaf, true);
		if (vars[kCase4TyrkirReady])
			setCrewmanAshore(kCase4CharTyrkir, kCase4HotspotTyrkir, true);
		// TODO: The music changes to 22101 once everyone's there.
		_scenes[6]->getChar(kCase4CharLeif)->_enabled = crewIsReady();
		break;

	case 2:
		// Taking the silver brings down the rocks, which makes a way across
		// the river and uncovers the note.
		if (vars[kCase4SilverTaken])
			break;
		vars[kCase4SilverTaken] = 1;
		insertEvent(kCSTimeEventEnableHotspot, event.param1, kCase4HotspotRiverNote);
		insertEvent(kCSTimeEventEnableHotspot, event.param1, kCase4HotspotStone1);
		insertEvent(kCSTimeEventEnableHotspot, event.param1, kCase4HotspotStone2);
		insertEvent(kCSTimeEventEnableHotspot, event.param1, kCase4HotspotStone3);
		insertEvent(kCSTimeEventAddFeature, event.param1, 4);
		insertEvent(kCSTimeEventCharPlayNIS, 2, 0);
		insertEvent(kCSTimeEventSetInsertBeforeChar, helper, 0xffff);
		insertEvent(kCSTimeEventUnknown26, 2, 0xffff);
		insertEvent(kCSTimeEventDisableHotspot, 2, kCase4HotspotRockPile);
		insertEvent(kCSTimeEventDisableFeature, 2, 2);
		break;

	case 3:
		// Clicking on the grapes. They're too high without Olaf's rock.
		if (!vars[kCase4BoulderRolled]) {
			vars[kCase4TriedForGrapes] = 1;
			talk(helper, 18351);
			insertEvent(kCSTimeEventCharPlayNIS, helper, 5);
			talk(helper, 18302);
		} else {
			talk(event.param1, 18353);
			insertEvent(kCSTimeEventDropItemInInventory, event.param1, kCase4Grapes);
			insertEvent(kCSTimeEventCharPlayNIS, event.param1, 6);
			insertEvent(kCSTimeEventDisableFeature, event.param1, 0);
			insertEvent(kCSTimeEventDisableHotspot, event.param1, 2);
			if (!vars[kCase4TriedForGrapes])
				talk(event.param1, 18302);
		}
		break;

	case 4:
		// Talking to Leif on the shore.
		if (!crewIsReady()) {
			insertEvent(kCSTimeEventStartConversation, kCase4CharLeif, kCase4ConvLeif);
		} else {
			// Everyone says again what he wants.
			insertEvent(kCSTimeEventStartConversation, helper, kCase4ConvJoinVote);
			talk(kCase4CharTyrkir, 23152);
			talk(kCase4CharOlaf, 22952);
			talk(kCase4CharIvor, 22552);
			insertEvent(kCSTimeEventSetInsertBeforeChar, kCase4CharLeif, 22552);
			talk(kCase4CharLeif, 22752);
		}
		break;

	case 5:
		// The vote, without us. It's a tie.
		talk(kCase4CharLeif, 22756);
		insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharOlaf, 22756);
		insertEvent(kCSTimeEventCharPlayNIS, kCase4CharLeif, 0);
		insertEvent(kCSTimeEventRemoveChar, kCase4CharOlaf, 0);
		talk(kCase4CharLeif, 22754);
		insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharTyrkir, 22754);
		insertEvent(kCSTimeEventCharPlayNIS, kCase4CharIvor, 0);
		insertEvent(kCSTimeEventSetInsertBeforeChar, kCase4CharLeif, 0);
		insertEvent(kCSTimeEventRemoveChar, kCase4CharTyrkir, 0);
		talk(kCase4CharLeif, 22755);
		talk(kCase4CharLeif, 22753);
		break;

	case 6:
		// We'd like to vote. Leif wants to know whether we're Norsemen.
		insertEvent(kCSTimeEventStartConversation, kCase4CharLeif, kCase4ConvFirstQuestion);
		talk(kCase4CharLeif, 22762);
		talk(kCase4CharLeif, 22758);
		talk(helper, 22354);
		talk(kCase4CharLeif, 22757);
		break;

	case 7:
		// The second question is one of the other three.
		insertEvent(kCSTimeEventStartConversation, kCase4CharLeif,
			_vm->_rnd->getRandomNumberRng(kCase4ConvFirstQuestion + 1, kCase4ConvLastQuestion));
		break;

	case 8:
		// Both answers were right. The vote, with us.
		winVote(event.param1);
		break;

	case 9:
		// Talking to the Good Guide on the shore.
		if (vars[kCase4Thing] == kCase4ThingTied)
			insertEvent(kCSTimeEventStartConversation, helper, kCase4ConvThing);
		else
			insertEvent(kCSTimeEventStartHelp, event.param1, event.param2);
		break;

	case 10:
		throwGrapes(event.param1);
		break;

	case 11:
		// Arriving at the shore.
		if (vars[kCase4Thing] == kCase4ThingNotHeld) {
			if (crewIsReady()) {
				// The Thing starts.
				vars[kCase4Thing] = kCase4ThingTied;
				insertEvent(kCSTimeEventCondition, event.param1, 5);
				talk(kCase4CharOlaf, 22951);
				talk(kCase4CharTyrkir, 23151);
				talk(kCase4CharLeif, 22751);
			}
			insertEvent(kCSTimeEventHelperSetupRestPos, event.param1, event.param2);
		}
		if (vars[kCase4Thing] != kCase4ThingSettled) {
			insertEvent(kCSTimeEventHelperSetupRestPos, event.param1, event.param2);
		} else if (cuffsAreOn) {
			// The boat's ready, and so is the note.
			insertEvent(kCSTimeEventNewScene, event.param1, 9);
			talk(helper, 22362);
		}
		insertEvent(kCSTimeEventInitScene, event.param1, event.param2);
		insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharLeif, event.param2);
		insertEvent(kCSTimeEventRemoveChar, kCase4CharLeif, event.param2);
		if (vars[kCase4Thing] == kCase4ThingSettled)
			insertEvent(kCSTimeEventAddFeature, 2, 1);
		break;

	case 12:
		// Leaving the shore. After the vote, nobody's there to come back to.
		if (vars[kCase4Thing] == kCase4ThingSettled) {
			setCrewmanAshore(kCase4CharIvor, kCase4HotspotIvor, false);
			setCrewmanAshore(kCase4CharOlaf, kCase4HotspotOlaf, false);
			setCrewmanAshore(kCase4CharTyrkir, kCase4HotspotTyrkir, false);
			setCrewmanAshore(kCase4CharLeif, kCase4HotspotLeif, false);
		}
		insertEvent(kCSTimeEventNewScene, event.param1, 2);
		talk(kCase4CharLeif, 22702);
		break;

	case 13:
		// Clicking on the crew.
		talk(kCase4CharLeif, crewIsReady() ? 22703 : 22701);
		break;

	case 14:
		// Walking to the settlement, before we've offered to help or after.
		if (!_conversations[kCase4ConvLeif]->getAsked(1, 2)) {
			talk(helper, 10353);
		} else {
			insertEvent(kCSTimeEventNewScene, event.param1, 2);
			talk(kCase4CharLeif, 22702);
		}
		break;

	case 15:
		// The boulder has rolled down the hill. Olaf carves his runes there.
		insertEvent(kCSTimeEventEnableHotspot, event.param1, 3);
		insertEvent(kCSTimeEventEnableHotspot, event.param1, 0);
		insertEvent(kCSTimeEventAddFeature, event.param1, 3);
		insertEvent(kCSTimeEventCharPlayNIS, 1, 1);
		insertEvent(kCSTimeEventUnknown26, 1, 1);
		talk(1, 18551);
		insertEvent(kCSTimeEventUnknown25, 1, 18551);
		break;

	case 16:
		// The settlement, after the vote.
		if (vars[kCase4Thing] == kCase4ThingSettled)
			insertEvent(kCSTimeEventAddFeature, event.param1, 1);
		break;

	case 17:
		// Ivor has left his forge.
		// TODO: The settlement's environment sound changes to 26100.
		break;

	default:
		error("unknown Conditional Event type %d for case 4", event.param2);
	}
}

void CSTimeCase4::insertEvent(uint16 type, uint16 param1, uint16 param2) {
	_vm->insertEventAtFront(CSTimeEvent(type, param1, param2));
}

void CSTimeCase4::talk(uint16 charId, uint16 speech) {
	insertEvent(kCSTimeEventCharStartFlapping, charId, speech);
}

bool CSTimeCase4::crewIsReady() {
	return _vm->_caseVariable[kCase4IvorReady] && _vm->_caseVariable[kCase4OlafReady] &&
		_vm->_caseVariable[kCase4TyrkirReady];
}

bool CSTimeCase4::hasTalkedTo(uint conversation) {
	// Each of the first three lines starts with a question of its own.
	return _conversations[conversation]->getAsked(0, 0) || _conversations[conversation]->getAsked(1, 0) ||
		_conversations[conversation]->getAsked(2, 0);
}

void CSTimeCase4::setCrewmanAshore(uint16 charId, uint16 hotspotId, bool ashore) {
	_scenes[6]->getHotspot(hotspotId).state = ashore ? 1 : 0;
	_scenes[6]->getChar(charId)->_unknown2 = ashore ? 1 : 0;
}

void CSTimeCase4::throwGrapes(uint16 charId) {
	// Grapes on a riverstone. Tyrkir jumps to the second stone for the ones
	// there, and from it to the third. Those on the first stone he only eats.
	uint16 *vars = _vm->_caseVariable;
	bool onFirstRock = getCurrScene()->getHotspot(kCase4HotspotStone1).state == 1;

	if (vars[kCase4TyrkirReady])
		return;

	if (vars[kCase4GrapesOnStone1]) {
		insertEvent(kCSTimeEventCharPlayNIS, charId, 3);
		vars[kCase4GrapesOnStone1] = 0;
		return;
	}

	if (vars[kCase4GrapesOnStone3] && (!onFirstRock || vars[kCase4GrapesOnStone2])) {
		// He gets to the bank.
		vars[kCase4GrapesOnStone3] = 0;
		insertEvent(kCSTimeEventSetCaseVariable, 1, kCase4TyrkirReady);
		insertEvent(kCSTimeEventCharPlayNIS, 1, 5);
		insertEvent(kCSTimeEventSetInsertBeforeChar, 0, 0xffff);
		insertEvent(kCSTimeEventDisableFeature, 0, 8);
		insertEvent(kCSTimeEventDisableFeature, 0, 7);
	}

	if (vars[kCase4GrapesOnStone2]) {
		vars[kCase4GrapesOnStone2] = 0;
		insertEvent(kCSTimeEventAddFeature, charId, 8);
		insertEvent(kCSTimeEventDisableHotspot, charId, kCase4HotspotStone1);
		insertEvent(kCSTimeEventDisableHotspot, charId, kCase4HotspotWater);
		if (onFirstRock) {
			insertEvent(kCSTimeEventCharPlayNIS, 1, 4);
		} else {
			insertEvent(kCSTimeEventCharPlayNIS, 1, 6);
			insertEvent(kCSTimeEventDisableFeature, 1, 8);
		}
		insertEvent(kCSTimeEventDisableHotspot, 1, kCase4HotspotTyrkirInRiver);
		insertEvent(kCSTimeEventUnknown26, 1, 1);
	}

	// Grapes he can't reach yet stay on the stone.
	if (vars[kCase4GrapesOnStone3])
		insertEvent(kCSTimeEventAddFeature, charId, 7);
}

void CSTimeCase4::winVote(uint16 sceneChar) {
	uint16 helper = getCurrScene()->getHelperId();

	if (_vm->getInterface()->getInventoryDisplay()->getCuffsState()) {
		insertEvent(kCSTimeEventNewScene, sceneChar, 9);
	} else {
		// We still need the rest of the note.
		talk(helper, 22361);
		insertEvent(kCSTimeEventEnableHotspot, helper, kCase4HotspotCrew);
	}

	insertEvent(kCSTimeEventUnknown26, kCase4CharIvor, 9);
	insertEvent(kCSTimeEventUnknown26, kCase4CharTyrkir, 9);
	insertEvent(kCSTimeEventUnknown26, kCase4CharOlaf, 9);
	insertEvent(kCSTimeEventDisableHotspot, kCase4CharOlaf, kCase4HotspotLeif);
	insertEvent(kCSTimeEventDisableHotspot, kCase4CharOlaf, kCase4HotspotIvor);
	insertEvent(kCSTimeEventDisableHotspot, kCase4CharOlaf, kCase4HotspotOlaf);
	insertEvent(kCSTimeEventDisableHotspot, kCase4CharOlaf, kCase4HotspotTyrkir);
	insertEvent(kCSTimeEventAddFeature, kCase4CharOlaf, 1);
	insertEvent(kCSTimeEventCharPlayNIS, kCase4CharLeif, 1);
	insertEvent(kCSTimeEventUnknown26, kCase4CharLeif, 1);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharIvor, 1);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharOlaf, 1);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharTyrkir, 1);
	talk(kCase4CharLeif, 22767);
	insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharLeif, 22767);
	insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharOlaf, 22767);
	insertEvent(kCSTimeEventCharPlayNIS, helper, 7);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharOlaf, 7);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharLeif, 7);
	talk(kCase4CharLeif, 22754);
	insertEvent(kCSTimeEventCharSetupRestPos, kCase4CharTyrkir, 22754);
	insertEvent(kCSTimeEventCharPlayNIS, kCase4CharIvor, 0);
	insertEvent(kCSTimeEventSetInsertBeforeChar, kCase4CharLeif, 0);
	insertEvent(kCSTimeEventRemoveChar, kCase4CharTyrkir, 0);
	talk(kCase4CharLeif, 22755);
	talk(kCase4CharLeif, 22753);
	talk(kCase4CharLeif, 22761);

	_vm->_caseVariable[kCase4Thing] = kCase4ThingSettled;
}

// The variables of the fifth case.
enum {
	// How each guard's mirror is turned: 0 not touched yet, 1, 2, or 3, which
	// sends the moonlight on.
	kCase5SummerMirror = 1,
	kCase5AutumnMirror = 2,
	kCase5WinterMirror = 3,
	kCase5SpringMirror = 4,
	kCase5MoonIsHere = 5,
	kCase5MoonSeen = 6,
	kCase5PoemsSeen = 7,
	// What the Good Guide wears, by inventory id. 0 is none.
	kCase5Lining = 8,
	kCase5Jacket = 9,
	// The last guard didn't let us touch his mirror.
	kCase5MirrorRefused = 10
};

enum {
	kCase5MirrorTurned = 3
};

enum {
	kCase5LavenderJacket = 1,
	kCase5RedJacket = 3,
	kCase5GoldJacket = 4,
	kCase5SilverJacket = 5,
	kCase5GreenLining = 6,
	kCase5YellowLining = 7,
	kCase5BlueLining = 8,
	kCase5RedLining = 9
};

enum {
	kCase5ConvMurasaki = 0,
	kCase5ConvPoems = 5
};

enum {
	// In the guards' houses, scenes 2 to 5.
	kCase5CharGuard = 1,
	// In her room, scene 1, and behind the screen, scene 6.
	kCase5CharMurasaki = 2,
	kCase5CharScreen = 2
};

CSTimeCase5::CSTimeCase5(MohawkEngine_CSTime *vm) : CSTimeCase(vm, 5) {
}

CSTimeCase5::~CSTimeCase5() {
}

void CSTimeCase5::installExtraPalettes() {
	// The colors of the Good Guide's jacket and lining (0x42e609).
	const uint16 *vars = _vm->_caseVariable;

	if (vars[kCase5Jacket])
		installClothesPalette(vars[kCase5Jacket]);
	if (vars[kCase5Lining])
		installClothesPalette(vars[kCase5Lining]);
}

bool CSTimeCase5::checkConvCondition(uint16 conditionId) {
	// 0x41e397.
	switch (conditionId) {
	case 1:
		return _vm->_caseVariable[kCase5PoemsSeen] != 0;
	case 2:
		// Has the guard stepped in front of his mirror?
		return !getCurrScene()->getChar(kCase5CharGuard)->_enabled;
	case 3:
		return !_vm->getInterface()->getCarmenNote()->havePiece(1);
	default:
		break;
	}

	return true;
}

bool CSTimeCase5::checkAmbientCondition(uint16 charId, uint16 ambientId) {
	// 0x41e645. Murasaki writes again once the moon shines in.
	if (_currScene == 1 && charId == kCase5CharMurasaki) {
		if (ambientId == 0)
			return !_vm->_caseVariable[kCase5MoonIsHere];
		if (ambientId == 1)
			return _vm->_caseVariable[kCase5MoonIsHere] != 0;
	}

	return true;
}

bool CSTimeCase5::checkObjectCondition(uint16 objectId) {
	// 0x41e6ba.
	const uint16 *vars = _vm->_caseVariable;

	switch (_currScene) {
	case 1:
		// The moonlight, and the first note piece.
		if (objectId == 0)
			return vars[kCase5MoonIsHere] != 0;
		if (objectId == 1)
			return getCurrScene()->getHotspot(3).state > 0;
		break;

	case 2:
		return isMirrorAt(kCase5SummerMirror, objectId);

	case 3:
	case 4:
	case 5: {
		// The first three show the mirror with moonlight on it, and the other
		// three without.
		uint16 mirror = _currScene - 1;
		if (isMirrorLit(mirror) != (objectId < 3))
			return false;
		return isMirrorAt(mirror, objectId);
	}

	case 6:
		// The clothes on the racks, and on the hook one of the two.
		if (objectId == 16)
			return vars[kCase5Lining] && !vars[kCase5Jacket];
		if (objectId > 10 && objectId < 16)
			return vars[kCase5Jacket] && !vars[kCase5Lining] && objectId == vars[kCase5Jacket] + 10;
		return !isWorn(objectId);

	case 7:
		// The moonlight between the houses.
		for (uint16 mirror = kCase5SummerMirror; mirror <= kCase5SpringMirror && mirror <= objectId; mirror++)
			if (vars[mirror] != kCase5MirrorTurned)
				return false;
		return true;

	case 8:
		// The third note piece, and the clothes on the racks.
		if (objectId == 0)
			return !_vm->getInterface()->getCarmenNote()->havePiece(2);
		return !isWorn(objectId);

	default:
		break;
	}

	return true;
}

void CSTimeCase5::selectHelpStrings() {
	// 0x41e41a.
	const uint16 *vars = _vm->_caseVariable;
	CSTimeHelp *help = _vm->getInterface()->getHelp();
	CSTimeCarmenNote *note = _vm->getInterface()->getCarmenNote();

	if (!_conversations[kCase5ConvMurasaki]->getAsked(0, 2)) {
		// Should talk to Murasaki.
		help->addQaR(10, 50);
	} else if (!vars[kCase5MoonIsHere]) {
		bool seenHouse = false;
		for (uint i = 2; i <= 5; i++)
			if (_scenes[i - 1]->_visitCount)
				seenHouse = true;

		if (!seenHouse) {
			// Should go outside.
			help->addQaR(11, 51);
		} else {
			// Should use the mirrors, the summer house's first.
			help->addQaR(12, 52);
			if (help->getAsked(12) && vars[kCase5SummerMirror] != kCase5MirrorTurned)
				help->addQaR(13, 53);

			if (_currScene >= 2 && _currScene <= 5 && !getCurrScene()->getChar(kCase5CharGuard)->_enabled) {
				help->addQaR(14, 54);
			} else if (vars[kCase5MirrorRefused]) {
				if (!vars[kCase5PoemsSeen])
					help->addQaR(21, 61);
				else
					help->addQaR(22, 62);
			}
		}

		if (_currScene == 6)
			help->addQaR(15, 55);
	} else {
		// The note, and then the thief.
		if (!note->havePiece(0))
			help->addQaR(16, 56);
		else if (!note->havePiece(1))
			help->addQaR(17, 57);
		else if (!note->havePiece(2))
			help->addQaR(18, 58);
		else
			help->addQaR(19, 59);

		if (_currScene == 8)
			help->addQaR(20, 60);
	}

	help->addQaR(99, 0);
}

void CSTimeCase5::handleConditionalEvent(const CSTimeEvent &event) {
	// 0x41ea22. (Events are added at the front backwards, so read each part
	// from the bottom up.)
	uint16 *vars = _vm->_caseVariable;
	uint16 helper = getCurrScene()->getHelperId();

	switch (event.param2) {
	case 0:
		// Coming back to Murasaki's room.
		if (!vars[kCase5MoonIsHere]) {
			if (getCurrScene()->_visitCount == 2 || _vm->_rnd->getRandomNumberRng(0, 3) == 0)
				talk(kCase5CharMurasaki, _vm->_rnd->getRandomNumberRng(0, 1) ? 10556 : 10563);
		} else if (!vars[kCase5MoonSeen]) {
			vars[kCase5MoonSeen] = 1;
			talk(0, 10353);
			talk(kCase5CharMurasaki, 10561);
		}
		insertEvent(kCSTimeEventInitScene, event.param1, event.param2);
		insertEvent(kCSTimeEventHelperSetupRestPos, event.param1, event.param2);
		break;

	case 1:
		// Talking to Murasaki.
		if (!vars[kCase5MoonIsHere])
			insertEvent(kCSTimeEventStartConversation, kCase5CharMurasaki, kCase5ConvMurasaki);
		else
			talk(kCase5CharMurasaki, 10502);
		break;

	case 2:
		// Her mirror.
		if (!vars[kCase5MoonIsHere])
			talk(kCase5CharMurasaki, 10501);
		else
			talk(0, 10306);
		break;

	case 3:
		// Her poems.
		insertEvent(kCSTimeEventStartConversation, kCase5CharMurasaki, kCase5ConvPoems);
		if (!vars[kCase5PoemsSeen]) {
			vars[kCase5PoemsSeen] = 1;
			talk(helper, 10304);
		} else {
			talk(helper, 10307);
		}
		break;

	case 4:
		// Her wardrobe, which has light enough to search once the moon's here.
		insertEvent(kCSTimeEventNewScene, event.param1, vars[kCase5MoonIsHere] ? 8 : 6);
		if (!_scenes[5]->_visitCount)
			talk(kCase5CharMurasaki, 10553);
		break;

	case 5:
		// Going outside. We have to know what she needs, and be dressed for it.
		if (!_conversations[kCase5ConvMurasaki]->getAsked(0, 2))
			talk(helper, 10355);
		else if (!vars[kCase5Jacket])
			talk(kCase5CharMurasaki, 10562);
		else
			insertEvent(kCSTimeEventNewScene, event.param1, 7);
		break;

	case 6:
		tryMirror(kCase5SummerMirror, kCase5RedJacket, kCase5YellowLining, 12551, 12553, 12554);
		break;

	case 7:
		tryMirror(kCase5AutumnMirror, kCase5GoldJacket, kCase5GreenLining, 14551, 14553, 14554);
		break;

	case 8:
		tryMirror(kCase5WinterMirror, kCase5SilverJacket, kCase5RedLining, 16551, 16554, 16555);
		break;

	case 9:
		tryMirror(kCase5SpringMirror, kCase5LavenderJacket, kCase5BlueLining, 18551, 18553, 18554);
		break;

	case 10:
		// Behind the screen, the Good Guide has changed.
		installExtraPalettes();
		break;

	case 11:
		putOn(event.param1);
		break;

	case 12:
		if (_vm->_rnd->getRandomNumberRng(0, 4) == 0)
			talk(0, 22351);
		break;

	default:
		error("unknown Conditional Event type %d for case 5", event.param2);
	}
}

void CSTimeCase5::insertEvent(uint16 type, uint16 param1, uint16 param2) {
	_vm->insertEventAtFront(CSTimeEvent(type, param1, param2));
}

void CSTimeCase5::talk(uint16 charId, uint16 speech) {
	insertEvent(kCSTimeEventCharStartFlapping, charId, speech);
}

void CSTimeCase5::installClothesPalette(uint16 item) {
	Common::SeekableReadStream *stream = _vm->getResource(ID_TPAL, 9000 + item);
	_vm->getView()->setColors(stream);
	delete stream;
}

bool CSTimeCase5::isWorn(uint16 item) {
	return item && (item == _vm->_caseVariable[kCase5Lining] || item == _vm->_caseVariable[kCase5Jacket]);
}

bool CSTimeCase5::isMirrorLit(uint16 mirror) {
	// The moon shines into the summer house, and from there from one house to
	// the next.
	for (uint16 i = kCase5SummerMirror; i < mirror; i++)
		if (_vm->_caseVariable[i] != kCase5MirrorTurned)
			return false;

	return true;
}

bool CSTimeCase5::isMirrorAt(uint16 mirror, uint16 objectId) {
	// 0x41e309. A mirror nobody has touched looks like position 1.
	uint16 position = _vm->_caseVariable[mirror];
	return (objectId % 3) + 1 == (position ? position : 1);
}

void CSTimeCase5::tryMirror(uint16 mirror, uint16 jacket, uint16 lining, uint16 praise, uint16 wrong, uint16 halfWrong) {
	bool jacketFits = _vm->_caseVariable[kCase5Jacket] == jacket;
	bool liningFits = _vm->_caseVariable[kCase5Lining] == lining;

	if (jacketFits && liningFits)
		turnMirror(mirror, praise);
	else
		refuseMirror((jacketFits || liningFits) ? halfWrong : wrong);
}

void CSTimeCase5::turnMirror(uint16 mirror, uint16 praise) {
	// 0x41dfb6.
	uint16 *vars = _vm->_caseVariable;
	bool lit = isMirrorLit(mirror);
	bool first = !vars[mirror];

	vars[kCase5MirrorRefused] = 0;
	if (first)
		vars[mirror] = 1;
	uint16 oldPosition = vars[mirror];
	vars[mirror] = (oldPosition % 3) + 1;

	// The summer house only has the three with moonlight.
	uint16 base = lit ? 0 : 3;
	insertEvent(kCSTimeEventPlaySound, 0xffff, 10150);
	insertEvent(kCSTimeEventAddFeature, 0xffff, base + vars[mirror] - 1);
	if (lit)
		insertEvent(kCSTimeEventSetInsertBeforeChar, kCase5CharGuard, 0xffff);
	insertEvent(kCSTimeEventDisableFeature, 0xffff, base + oldPosition - 1);

	if (first)
		talk(kCase5CharGuard, praise);

	if (!getCurrScene()->getChar(0)->_enabled) {
		insertEvent(kCSTimeEventCharPlayNIS, 0, 1);
		insertEvent(kCSTimeEventCharSetState, 0, 1);
	}

	vars[kCase5MoonIsHere] = isMirrorLit(kCase5SpringMirror + 1) ? 1 : 0;
	// TODO: The music of scenes 1 to 7 changes to 10101, plus 2000 for each
	// mirror that's turned the right way.
}

void CSTimeCase5::refuseMirror(uint16 speech) {
	// 0x41ddc0. The guard steps in front of his mirror.
	_vm->_caseVariable[kCase5MirrorRefused] = 1;

	insertEvent(kCSTimeEventCharPlayNIS, 0, 0);
	insertEvent(kCSTimeEventSetInsertBeforeChar, kCase5CharGuard, 0);
	insertEvent(kCSTimeEventCharSetState, 0, 0);
	talk(kCase5CharGuard, speech);
	insertEvent(kCSTimeEventCharPlayNIS, kCase5CharGuard, 0);
	if (!getCurrScene()->getChar(kCase5CharGuard)->_enabled)
		insertEvent(kCSTimeEventCharPlayNIS, kCase5CharGuard, 1);
	else
		insertEvent(kCSTimeEventCharSetState, kCase5CharGuard, 0);
	insertEvent(kCSTimeEventCharPlayNIS, 0, 1);
	insertEvent(kCSTimeEventSetInsertBeforeChar, kCase5CharGuard, 1);
	insertEvent(kCSTimeEventCharSetState, 0, 1);
}

void CSTimeCase5::putOn(uint16 item) {
	// A jacket or a lining for the Good Guide, who changes once there's one of
	// each. Until then it hangs on the hook.
	uint16 *vars = _vm->_caseVariable;
	bool isJacket = item < kCase5GreenLining;
	uint16 worn = isJacket ? kCase5Jacket : kCase5Lining;
	uint16 other = isJacket ? kCase5Lining : kCase5Jacket;

	if (vars[worn] && !vars[other]) {
		// Two of the same won't do. It goes back on its rack.
		talk(1, 20359);
		if (!isJacket)
			insertEvent(kCSTimeEventWait, 1, 250);
		insertEvent(kCSTimeEventAddFeature, 1, item);
		_vm->addEvent(CSTimeEvent(kCSTimeEventEnableHotspot, 1, item));
		return;
	}

	uint16 oldItem = vars[worn];
	vars[worn] = item;

	if (!vars[kCase5Jacket]) {
		installClothesPalette(item);
		talk(1, 30115);
		insertEvent(kCSTimeEventAddFeature, 1, 16);
		return;
	}
	if (!vars[kCase5Lining]) {
		talk(1, 30114);
		insertEvent(kCSTimeEventAddFeature, 1, item + 10);
		return;
	}

	if (_vm->_rnd->getRandomNumberRng(0, 1))
		talk(0, 20354 + _vm->_rnd->getRandomNumberRng(0, 4));
	insertEvent(kCSTimeEventWait, 0, 250);
	if (oldItem) {
		insertEvent(kCSTimeEventAddFeature, 0, oldItem);
		insertEvent(kCSTimeEventEnableHotspot, 0, oldItem);
	}
	insertEvent(kCSTimeEventAddFeature, 0, 17);
	insertEvent(kCSTimeEventCharPlayNIS, kCase5CharScreen, 0);
	insertEvent(kCSTimeEventCondition, kCase5CharScreen, 10);

	CSTimeScene *scene = getCurrScene();
	if (!scene->getChar(0)->_unknown2) {
		// From now on, here and in Murasaki's room, the Good Guide is the one
		// in the kimono.
		scene->setHelperId(0);
		_scenes[0]->setHelperId(0);
		_scenes[0]->getChar(1)->_unknown2 = 0;
		_scenes[0]->getChar(0)->_unknown2 = 1;
		insertEvent(kCSTimeEventCharSetupRestPos, 0, 10);
		insertEvent(kCSTimeEventRemoveChar, 1, 10);
		insertEvent(kCSTimeEventUnknown26, 1, 10);
		insertEvent(kCSTimeEventUnknown25, 0, 10);
		insertEvent(kCSTimeEventDisableFeature, 0, vars[kCase5Jacket] + 10);
		insertEvent(kCSTimeEventDisableFeature, 0, 16);
	}

	insertEvent(kCSTimeEventCharPlayNIS, kCase5CharScreen, 1);
	insertEvent(kCSTimeEventDisableFeature, kCase5CharScreen, 17);
}

} // End of namespace Mohawk
