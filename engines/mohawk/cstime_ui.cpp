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

#include "mohawk/cstime_game.h"
#include "mohawk/cstime_graphics.h"
#include "mohawk/cstime_ui.h"
#include "mohawk/cstime_view.h"
#include "mohawk/resource.h"
#include "common/algorithm.h" // find
#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "graphics/fontman.h"
#include "graphics/paletteman.h"
#include "graphics/surface.h"

namespace Mohawk {

// With the click to pick up option, a drop that misses every place the item
// answers to by this many pixels or less takes the nearest one.
static const uint kNearMissMargin = 24;

// read a null-terminated string from a stream
static Common::String readString(Common::SeekableReadStream *stream) {
	Common::String ret;
	while (!stream->eos()) {
		byte in = stream->readByte();
		if (!in)
			break;
		ret += in;
	}
	return ret;
}

CSTimeInterface::CSTimeInterface(MohawkEngine_CSTime *vm) : _vm(vm) {
	_sceneRect = Common::Rect(0, 0, 640, 340);
	_uiRect = Common::Rect(0, 340, 640, 480);

	_bookRect = Common::Rect(_uiRect.right - 95, _uiRect.top + 32, _uiRect.right - 25, _uiRect.top + 122);
	_noteRect = Common::Rect(_uiRect.left + 27, _uiRect.top + 31, _uiRect.left + 103, _uiRect.top + 131);
	_dialogTextRect = Common::Rect(0 + 125, 340 + 40, 640 - 125, 480 - 20);

	_cursorActive = false;
	_cursorShapes[0] = 0xFFFF;
	_cursorShapes[1] = 0xFFFF;
	_cursorShapes[2] = 0xFFFF;
	_cursorNextTime = 0;

	_help = new CSTimeHelp(_vm);
	_inventoryDisplay = new CSTimeInventoryDisplay(_vm, _dialogTextRect);
	_book = new CSTimeBook(_vm);
	_note = new CSTimeCarmenNote(_vm);
	_options = new CSTimeOptions(_vm);

	// The demo uses hardcoded system fonts
	if (!(_vm->getFeatures() & GF_DEMO)) {
		if (!_normalFont.loadFromFON("EvP14.fon"))
			error("failed to load normal font");
		if (!_dialogFont.loadFromFON("Int1212.fon"))
			error("failed to load dialog font");
		if (!_rolloverFont.loadFromFON("Int1818.fon"))
			error("failed to load rollover font");
	}

	_uiFeature = nullptr;
	_dialogTextFeature = nullptr;
	_rolloverTextFeature = nullptr;
	_bubbleTextFeature = nullptr;

	_draggedItem = 0;

	_forgivingDrop = false;
	_clickCarry = false;
	_clickCarryTime = 0;
	_dragSceneId = 0;
	_dragHotspot = 0xffff;

	_torchLitBackground = nullptr;

	_mouseWasInScene = false;
	_state = kCSTimeInterfaceStateNormal;

	_dialogLines.resize(5);
	_dialogLineColors.resize(5);
}

CSTimeInterface::~CSTimeInterface() {
	delete _help;
	delete _inventoryDisplay;
	delete _book;
	delete _note;
	delete _options;

	stopTorchLight();
}

const Graphics::Font &CSTimeInterface::getNormalFont() const {
	// HACK: Use a ScummVM GUI font in place of a system one for the demo
	if (_vm->getFeatures() & GF_DEMO)
		return *FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);

	return _normalFont;
}

const Graphics::Font &CSTimeInterface::getDialogFont() const {
	// HACK: Use a ScummVM GUI font in place of a system one for the demo
	if (_vm->getFeatures() & GF_DEMO)
		return *FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);

	return _dialogFont;
}

const Graphics::Font &CSTimeInterface::getRolloverFont() const {
	// HACK: Use a ScummVM GUI font in place of a system one for the demo
	if (_vm->getFeatures() & GF_DEMO)
		return *FontMan.getFontByUsage(Graphics::FontManager::kBigGUIFont);

	return _rolloverFont;
}

void CSTimeInterface::cursorInstall() {
	_vm->getView()->loadBitmapCursors(200);

	// The time tunnel and the sign-in screen set the cursor themselves, so
	// the next shape has to be set even if it's the last case's.
	for (uint i = 0; i < ARRAYSIZE(_cursorShapes); i++)
		_cursorShapes[i] = 0xFFFF;
}

void CSTimeInterface::cursorIdle() {
	if (!_cursorActive || _cursorShapes[1] == 0xFFFF)
		return;

	if (_vm->_system->getMillis() <= _cursorNextTime + 250)
		return;

	cursorSetShape(_cursorShapes[1], false);
	_cursorShapes[1] = _cursorShapes[2];
	_cursorShapes[2] = 0xFFFF;
}

void CSTimeInterface::cursorActivate(bool state) {
	_cursorActive = state;
}

void CSTimeInterface::cursorChangeShape(uint16 id) {
	if (_cursorShapes[1] == 0xFFFF)
		_cursorShapes[1] = id;
	else
		_cursorShapes[2] = id;
}

uint16 CSTimeInterface::cursorGetShape() {
	if (_cursorShapes[2] != 0xFFFF)
		return _cursorShapes[2];
	else if (_cursorShapes[1] != 0xFFFF)
		return _cursorShapes[1];
	else
		return _cursorShapes[0];
}

void CSTimeInterface::cursorSetShape(uint16 id, bool reset) {
	if (_cursorShapes[0] != id) {
		_cursorShapes[0] = id;
		_vm->getView()->setBitmapCursor(id);
		_cursorNextTime = _vm->_system->getMillis();
	}
}

void CSTimeInterface::cursorSetWaitCursor() {
	uint16 shape = cursorGetShape();
	switch (shape) {
	case 8:
		cursorChangeShape(9);
		break;
	case 9:
		break;
	case 11:
		cursorChangeShape(12);
		break;
	case 13:
		cursorChangeShape(15);
		break;
	default:
		cursorChangeShape(3);
		break;
	}
}

void CSTimeInterface::openResFile() {
	_vm->loadResourceFile("data/iface");
}

void CSTimeInterface::install() {
	uint16 resourceId = 100; // TODO
	_vm->getView()->installGroup(resourceId, 16, 0, true, 100);

	// TODO: store/reset these

	_dialogTextFeature = _vm->getView()->installViewFeature(0, 0, nullptr);
	_dialogTextFeature->_data.bounds = _dialogTextRect;
	_dialogTextFeature->_data.bitmapIds[0] = 0;
	// We don't set a port.
	_dialogTextFeature->_moveProc = (Module::FeatureProc)&CSTimeModule::dialogTextMoveProc;
	_dialogTextFeature->_drawProc = (Module::FeatureProc)&CSTimeModule::dialogTextDrawProc;
	_dialogTextFeature->_timeProc = nullptr;
	_dialogTextFeature->_flags = kFeatureOldSortForeground; // FIXME: not in original

	_rolloverTextFeature = _vm->getView()->installViewFeature(0, 0, nullptr);
	_rolloverTextFeature->_data.bounds = Common::Rect(0 + 100, 340 + 5, 640 - 100, 480 - 25);
	_rolloverTextFeature->_data.bitmapIds[0] = 0;
	_rolloverTextFeature->_moveProc = (Module::FeatureProc)&CSTimeModule::rolloverTextMoveProc;
	_rolloverTextFeature->_drawProc = (Module::FeatureProc)&CSTimeModule::rolloverTextDrawProc;
	_rolloverTextFeature->_timeProc = nullptr;
	_rolloverTextFeature->_flags = kFeatureOldSortForeground; // FIXME: not in original
}

void CSTimeInterface::uninstall() {
	// The interface's part of the original's case teardown (0x447f57 in the
	// Windows TIME32.EXE): take down what install() and draw() put up.
	stopTorchLight();
	_book->uninstall();
	_note->uninstall();
	_inventoryDisplay->uninstall();

	Feature **features[] = { &_bubbleTextFeature, &_rolloverTextFeature, &_dialogTextFeature, &_uiFeature };
	for (uint i = 0; i < ARRAYSIZE(features); i++) {
		if (!*features[i])
			continue;
		_vm->getView()->removeFeature(*features[i], true);
		*features[i] = nullptr;
	}

	_vm->getView()->removeGroup(100);
	_state = kCSTimeInterfaceStateNormal;
}

void CSTimeInterface::draw() {
	// TODO
	if (!_uiFeature) {
		uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop;
		assert(flags == 0x4800000);
		uint16 resourceId = 100; // TODO
		_uiFeature = _vm->getView()->installViewFeature(resourceId, flags, nullptr);
		// TODO: special-case for case 20
	} else {
		_uiFeature->resetFeatureScript(1, 0);
		// TODO: special-case for case 20
	}

	// TODO: special-case for cases 19 and 20

	_note->drawSmallNote();
	_book->drawSmallBook();
	_inventoryDisplay->draw();
}

void CSTimeInterface::idle() {
	// TODO: inv sound handling

	_vm->getCase()->getCurrScene()->idle();
	_inventoryDisplay->idle();
	cursorIdle();

	_vm->getView()->idleView();
}

void CSTimeInterface::mouseDown(Common::Point pos) {
	_vm->resetTimeout();

	if (_options->getState()) {
		// TODO: _options->mouseDown(pos);
		return;
	}

	// A carried item is dropped when the button comes up, as the original
	// drops a dragged one, so the press itself does nothing.
	if (_clickCarry && _state == kCSTimeInterfaceStateDragging)
		return;

	if (!cursorGetState())
		return;
	if (_vm->getCase()->getCurrScene()->eventIsActive())
		return;

	switch (cursorGetShape()) {
	case 1:
		cursorChangeShape(4);
		break;
	case 2:
		cursorChangeShape(5);
		break;
	case 13:
		cursorChangeShape(14);
		break;
	default:
		break;
	}

	if (_book->getState() == 2) {
		_book->mouseDown(pos);
		return;
	}

	// TODO: if in sailing puzzle, sailing puzzle mouse down, return

	if (_note->getState() > 0) {
		return;
	}

	if (_sceneRect.contains(pos)) {
		_vm->getCase()->getCurrScene()->mouseDown(pos);
		return;
	}

	// TODO: case 20 ui craziness is handled separately..

	CSTimeConversation *conv = _vm->getCase()->getCurrConversation();
	if (_bookRect.contains(pos) || (_noteRect.contains(pos) && _note->havePiece(0xffff))) {
		if (conv->getState() != (uint)~0)
			conv->end(false);
		if (_help->getState() != (uint)~0)
			_help->end();
		return;
	}

	if (_help->getState() != (uint)~0) {
		_help->mouseDown(pos);
		return;
	}

	if (conv->getState() != (uint)~0) {
		conv->mouseDown(pos);
		return;
	}

	// TODO: handle symbols

	if (_inventoryDisplay->_invRect.contains(pos)) {
		// TODO: special handling for case 6

		_inventoryDisplay->mouseDown(pos);
	}
}

void CSTimeInterface::mouseMove(Common::Point pos) {
	if (_options->getState()) {
		// TODO: _options->mouseMove(pos);
		return;
	}

	if (!cursorGetState())
		return;

	if (_mouseWasInScene && _uiRect.contains(pos)) {
		clearTextLine();
		_mouseWasInScene = false;
	}

	if (_book->getState() == 2) {
		_book->mouseMove(pos);
		return;
	}

	if (_note->getState() == 2)
		return;

	// TODO: case 20 ui craziness is handled separately..

	if (_sceneRect.contains(pos) && !_vm->getCase()->getCurrScene()->eventIsActive()) {
		// The original (0x434431 in the Windows TIME32.EXE) hands the move to
		// the scene before it resets the book's and the note's hover below, so
		// a move straight from either into the scene left it set, and mouseDown
		// then ignored scene clicks while the note was hovered. Reset them here.
		if (_state != kCSTimeInterfaceStateDragging && (_book->getState() == 1 || _note->getState() == 1)) {
			clearTextLine();
			if (_book->getState() == 1)
				_book->setState(0);
			if (_note->getState() == 1)
				_note->setState(0);
		}

		_vm->getCase()->getCurrScene()->mouseMove(pos);
		_mouseWasInScene = true;
		return;
	}

	if (cursorGetShape() == 13) {
		cursorSetShape(1);
		return;
	} else if (cursorGetShape() == 14) {
		cursorSetShape(4);
		return;
	}

	bool mouseIsDown = _vm->getEventManager()->getButtonState() & 1;

	if (_book->getState() == 1 && !_bookRect.contains(pos)) {
		if (_state != kCSTimeInterfaceStateDragging) {
			clearTextLine();
			cursorSetShape(mouseIsDown ? 4 : 1);
			_book->setState(0);
		}
		return;
	}

	// TODO: case 20 ui craziness again

	if (_note->getState() == 1 && !_noteRect.contains(pos)) {
		if (_state != kCSTimeInterfaceStateDragging) {
			clearTextLine();
			cursorSetShape(mouseIsDown ? 4 : 1);
			_note->setState(0);
		}
		return;
	}

	// TODO: handle symbols

	if (_bookRect.contains(pos)) {
		if (_state != kCSTimeInterfaceStateDragging) {
			displayTextLine("Open Chronopedia");
			cursorSetShape(mouseIsDown ? 5 : 2);
			_book->setState(1);
		}
		return;
	}

	if (_noteRect.contains(pos)) {
		if (_state != kCSTimeInterfaceStateDragging && _note->havePiece(0xffff) && !_note->getState()) {
			displayTextLine("Look at Note");
			cursorSetShape(mouseIsDown ? 5 : 2);
			_note->setState(1);
		}
		return;
	}

	if (_vm->getCase()->getCurrConversation()->getState() != (uint)~0) {
		_vm->getCase()->getCurrConversation()->mouseMove(pos);
		return;
	}

	if (_help->getState() != (uint)~0) {
		_help->mouseMove(pos);
		return;
	}

	if (_state == kCSTimeInterfaceStateDragging) {
		// FIXME: dragging
		return;
	}

	// FIXME: if case is 20, we're done, return

	if (_inventoryDisplay->_invRect.contains(pos)) {
		_inventoryDisplay->mouseMove(pos);
	}
}

void CSTimeInterface::mouseUp(Common::Point pos) {
	if (_options->getState()) {
		// TODO: options->mouseUp(pos);
		return;
	}

	if (!cursorGetState())
		return;

	if (_state == kCSTimeInterfaceStateDragging) {
		// Some remote controls send each press twice. Don't let the second
		// one drop an item the first one has just picked up.
		if (_clickCarry && _vm->_system->getMillis() - _clickCarryTime < 300)
			return;

		if (_clickCarry && keepClickCarry(pos))
			return;

		stopDragging();
		return;
	}

	if (_state == kCSTimeInterfaceStateDragStart) {
		if (startClickCarry())
			return;

		_state = kCSTimeInterfaceStateNormal;
	}

	switch (cursorGetShape()) {
	case 4:
		cursorChangeShape(1);
		break;
	case 5:
		cursorChangeShape(2);
		break;
	case 14:
		cursorChangeShape(13);
		break;
	default:
		break;
	}

	if (_vm->getCase()->getCurrScene()->eventIsActive()) {
		if (_vm->getCurrentEventType() == kCSTimeEventWaitForClick)
			_vm->mouseClicked();
		return;
	}

	if (_book->getState() == 2) {
		_book->mouseUp(pos);
		if (_book->getState() != 2)
			mouseMove(pos);
		return;
	}

	if (_note->getState() == 2) {
		_note->closeNote();
		mouseMove(pos);
		return;
	}

	// TODO: if in sailing puzzle, sailing puzzle mouse up, return

	// TODO: case 20 ui craziness is handled separately..

	if (_sceneRect.contains(pos)) {
		_vm->getCase()->getCurrScene()->mouseUp(pos);
		return;
	}

	if (_vm->getCase()->getCurrConversation()->getState() != (uint)~0) {
		_vm->getCase()->getCurrConversation()->mouseUp(pos);
		return;
	}

	if (_help->getState() != (uint)~0) {
		_help->mouseUp(pos);
		return;
	}

	// TODO: handle symbols

	if (_bookRect.contains(pos)) {
		// TODO: handle flashing cuffs
		_book->open();
		return;
	}

	if (_noteRect.contains(pos)) {
		// TODO: special-casing for case 19
		if (_note->havePiece(0xffff))
			_note->drawBigNote();
	}

	if (_inventoryDisplay->_invRect.contains(pos)) {
		// TODO: special-casing for case 6
		_inventoryDisplay->mouseUp(pos);
	}
}

bool CSTimeInterface::startClickCarry() {
	// With the click to pick up option, a click on an item picks it up and
	// the next click drops it. The original only drags with the button held
	// (its inventory's and scene's mouse-move handlers); the click it would
	// have run instead happens if the item is dropped straight back.
	if (!ConfMan.getBool("click_to_pick_up"))
		return false;

	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	if (scene->eventIsActive())
		return false;

	if (grabbedFromInventory())
		startDragging(_inventoryDisplay->getLastDisplayedClicked());
	else
		scene->startDraggingFromCurrentHotspot();

	if (_state != kCSTimeInterfaceStateDragging)
		return false;

	_clickCarry = true;
	_clickCarryTime = _vm->_system->getMillis();
	return true;
}

bool CSTimeInterface::keepClickCarry(const Common::Point &pos) {
	// An item carried by a click stays in hand on a click that misses every
	// place it answers to, so it can be aimed again. A click in the inventory,
	// or on the place it was picked up from, lets it go.
	if (_inventoryDisplay->_invRect.contains(pos))
		return false;
	if (findDropHotspot(pos) != 0xffff)
		return false;
	if (isOverDragOrigin(pos))
		return false;

	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	debugDrop(pos, 0xffff, "kept");

	// What the original says to a drop on nothing is still said.
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_draggedItem];
	if (!grabbedFromInventory()) {
		for (uint i = 0; i < invObj->hotspots.size(); i++) {
			if (invObj->hotspots[i].sceneId != scene->getId())
				continue;
			if (invObj->hotspots[i].hotspotId != 0xfffe)
				continue;
			_vm->addEventList(invObj->hotspots[i].events);
		}
	}

	if (_vm->getCase()->getId() == 1 && scene->getId() == 4 && _draggedItem == 1)
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, 16352));

	return true;
}

void CSTimeInterface::cursorOverHotspot() {
	if (!cursorGetState())
		return;
	if (_state == kCSTimeInterfaceStateDragStart || _state == kCSTimeInterfaceStateDragging)
		return;
	if (cursorGetShape() == 3 || cursorGetShape() == 9)
		return;

	bool mouseIsDown = _vm->getEventManager()->getButtonState() & 1;
	if (mouseIsDown)
		cursorSetShape(5);
	else if (cursorGetShape() == 1)
		cursorChangeShape(2);
}

void CSTimeInterface::setCursorForCurrentPoint() {
	uint16 shape = 1;

	Common::Point mousePos = _vm->getEventManager()->getMousePos();
	if (_bookRect.contains(mousePos)) {
		shape = 2;
	} else {
		uint convState = _vm->getCase()->getCurrConversation()->getState();
		uint helpState = _help->getState();
		// TODO: symbols too
		if (convState == (uint)~0 || convState == 0 || helpState == (uint)~0 || helpState == 0) {
			// FIXME: set cursor to 2 if inventory display occupied
		} else if (convState == 1 || helpState == 1) {
			// FIXME: set cursor to 2 if over conversation rect
		}
	}

	cursorSetShape(shape);
}

void CSTimeInterface::clearTextLine() {
	_rolloverText.clear();
}

void CSTimeInterface::displayTextLine(Common::String text) {
	_rolloverText = text;
}

void CSTimeInterface::showTextLine(bool show) {
	// The text may still change while the line is hidden (the original's flag
	// at +0x5e of the interface, which its draw proc reads at 0x432aec in the
	// Windows TIME32.EXE).
	// The view doesn't draw a feature that has no draw proc.
	_rolloverTextFeature->_drawProc = show ? (Module::FeatureProc)&CSTimeModule::rolloverTextDrawProc : nullptr;
}

static void blackOutPalette(uint start, uint end) {
	byte black[256 * 3];
	memset(black, 0, sizeof(black));
	g_system->getPaletteManager()->setPalette(black, start, end - start + 1);
}

void CSTimeInterface::fadeDown() {
	// The original sets these entries at once, without stepping (0x433c98 in
	// the Windows TIME32.EXE). They're the scene's, so the interface stays lit.
	blackOutPalette(0x40, 0xf0);
	if (_vm->getCase() && _vm->getCase()->getId() == 5)
		blackOutPalette(0x34, 0x3f);
}

void CSTimeInterface::fadeToBlack(bool clearScreen) {
	// All but the ten entries at either end, which Windows keeps
	// (0x43541e in the Windows TIME32.EXE).
	blackOutPalette(0x0a, 0xf5);
	if (clearScreen)
		_vm->_system->fillScreen(0);
	_vm->_system->updateScreen();
}

void CSTimeInterface::clearDialogArea() {
	_dialogLines.clear();
	_dialogLines.resize(5);
	// TODO: dirty feature
}

void CSTimeInterface::clearDialogLine(uint line) {
	_dialogLines[line].clear();
	// TODO: dirty feature
}

void CSTimeInterface::displayDialogLine(uint16 id, uint line, byte color) {
	Common::SeekableReadStream *stream = _vm->getResource(ID_STRI, id);
	Common::String text = readString(stream);
	delete stream;

	_dialogLines[line] = text;
	_dialogLineColors[line] = color;
	// TODO: dirty feature
}

void CSTimeInterface::drawTextIdToBubble(uint16 id) {
	Common::SeekableReadStream *stream = _vm->getResource(ID_STRI, id);
	Common::String text = readString(stream);
	delete stream;

	drawTextToBubble(&text);
}

void CSTimeInterface::drawTextToBubble(Common::String *text) {
	if (_bubbleTextFeature)
		error("Attempt to display two text objects");
	if (!text)
		text = &_bubbleText;
	if (text->empty())
		return;

	_currentBubbleText = *text;

	uint bubbleId = _vm->getCase()->getCurrScene()->getBubbleType();
	Common::Rect bounds;
	switch (bubbleId) {
	case 0:
		bounds = Common::Rect(15, 7, 625, 80);
		break;
	case 1:
		bounds = Common::Rect(160, 260, 625, 333);
		break;
	case 2:
		bounds = Common::Rect(356, 3, 639, 90);
		break;
	case 3:
		bounds = Common::Rect(10, 7, 380, 80);
		break;
	case 4:
		bounds = Common::Rect(15, 270, 625, 328);
		break;
	case 5:
		bounds = Common::Rect(15, 7, 550, 70);
		break;
	case 6:
		bounds = Common::Rect(0, 0, 313, 76);
		break;
	case 7:
		bounds = Common::Rect(200, 25, 502, 470);
		break;
	default:
		error("unknown bubble type %d in drawTextToBubble", bubbleId);
	}

	_bubbleTextFeature = _vm->getView()->installViewFeature(0, 0, nullptr);
	_bubbleTextFeature->_data.bounds = bounds;
	_bubbleTextFeature->_data.bitmapIds[0] = 0;
	_bubbleTextFeature->_moveProc = (Module::FeatureProc)&CSTimeModule::bubbleTextMoveProc;
	_bubbleTextFeature->_drawProc = (Module::FeatureProc)&CSTimeModule::bubbleTextDrawProc;
	_bubbleTextFeature->_timeProc = nullptr;
	_bubbleTextFeature->_flags = kFeatureOldSortForeground; // FIXME: not in original
}

void CSTimeInterface::closeBubble() {
	if (_bubbleTextFeature)
		_vm->getView()->removeFeature(_bubbleTextFeature, true);
	_bubbleTextFeature = nullptr;
}

void CSTimeInterface::startDragging(uint16 id) {
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[id];

	cursorSetShape(11);
	_draggedItem = id;
	_forgivingDrop = ConfMan.getBool("click_to_pick_up");
	_clickCarry = false;
	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	_dragSceneId = scene->getId();
	_dragHotspot = grabbedFromInventory() ? 0xffff : scene->getCurrentHotspot();

	if (_draggedItem == TIME_CUFFS_ID) {
		if (_inventoryDisplay->getCuffsShape() == 11) {
			_inventoryDisplay->setCuffsFlashing();
			_vm->getView()->idleView();
		}
	}

	uint32 dragFlags = (grabbedFromInventory() ? 0x800 : 0x600);
	_vm->getView()->dragFeature((NewFeature *)invObj->feature, _grabPoint, 4, dragFlags, nullptr);

	if (_vm->getCase()->getId() == 1 && id == 2) {
		// Hardcoded behavior for the torch in the first case.
		if (_vm->getCase()->getCurrScene()->getId() == 4) {
			// This is the dark tomb: the torch lights the room around it.
			startTorchLight(invObj->feature);
			_vm->_caseVariable[2]++;
		} else {
			invObj->feature->_drawProc = (Module::FeatureProc)&CSTimeModule::defaultDrawProc;
		}
	}

	_state = kCSTimeInterfaceStateDragging;

	if (grabbedFromInventory())
		return;

	// Hide the associated scene feature, if there is one.
	if (invObj->featureId != 0xffff) {
		CSTimeEvent event;
		event.type = kCSTimeEventDisableFeature;
		event.param2 = invObj->featureId;
		_vm->addEvent(event);
	}

	_vm->addEventList(invObj->events);
}

void CSTimeInterface::stopDragging() {
	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_draggedItem];

	Common::Point mousePos = _vm->_system->getEventManager()->getMousePos();
	_state = kCSTimeInterfaceStateNormal;

	// Find the inventory object hotspot which is topmost for this drop, if any.
	uint16 foundInvObjHotspot = findDropHotspot(mousePos);
	debugDrop(mousePos, foundInvObjHotspot, "dropped");

	bool clickCarry = _clickCarry;
	_clickCarry = false;

	if (_sceneRect.contains(mousePos))
		scene->setCursorForCurrentPoint();
	else
		setCursorForCurrentPoint();

	// Work out if we're going to consume (nom-nom) the object after the drop.
	bool consumeObj = false;
	bool runConsumeEvents = false;
	if (foundInvObjHotspot != 0xffff) {
		CSTimeInventoryHotspot &hotspot = invObj->hotspots[foundInvObjHotspot];

		clearTextLine();
		for (uint i = 0; i < invObj->locations.size(); i++) {
			if (invObj->locations[i].sceneId != hotspot.sceneId)
				continue;
			if (invObj->locations[i].hotspotId != hotspot.hotspotId)
				continue;
			consumeObj = true;
			break;
		}

		if (_draggedItem == TIME_CUFFS_ID && !_inventoryDisplay->getCuffsState()) {
			consumeObj = false;
			// Nuh-uh, they're not activated yet.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, _vm->getCase()->getCurrScene()->getHelperId(), 9902));
		} else {
			// FIXME: ding();
			runConsumeEvents = true;
		}
	}

	// Deal with the actual drop.
	if (grabbedFromInventory()) {
		if (!consumeObj) {
			_vm->getView()->dragFeature((NewFeature *)invObj->feature, mousePos, 2, 0x800, nullptr);
			// TODO: playSound(151);
		} else if (_draggedItem != TIME_CUFFS_ID) {
			_vm->getView()->dragFeature((NewFeature *)invObj->feature, mousePos, 2, 0x600, nullptr);
			_vm->_haveInvItem[_draggedItem] = 0;
			invObj->feature = nullptr;
			invObj->featureDisabled = true;
			_inventoryDisplay->removeItem(_draggedItem);
		} else if (!_inventoryDisplay->getCuffsState()) {
			// Inactive cuffs.
			// TODO: We never actually get here? Which would explain why it makes no sense.
			_vm->getView()->dragFeature((NewFeature *)invObj->feature, mousePos, 2, 0x800, nullptr);
			invObj->feature = nullptr;
		} else {
			// Active cuffs.
			_vm->getView()->dragFeature((NewFeature *)invObj->feature, mousePos, 2, 0x600, nullptr);
			_vm->_haveInvItem[_draggedItem] = 0;
			invObj->feature = nullptr;
			invObj->featureDisabled = true;
		}

		if (runConsumeEvents) {
			_vm->addEventList(invObj->hotspots[foundInvObjHotspot].events);
		}

		_inventoryDisplay->draw();
	} else {
		uint32 dragFlags = 0x600;
		_vm->getView()->dragFeature((NewFeature *)invObj->feature, mousePos, 2, dragFlags, nullptr);

		if (_inventoryDisplay->_invRect.contains(mousePos)) {
			// Dropped into the inventory.
			invObj->feature = nullptr;
			if (invObj->canTake) {
				dropItemInInventory(_draggedItem);
				if (invObj->hotspotId)
					_vm->addEvent(CSTimeEvent(kCSTimeEventDisableHotspot, 0xffff, invObj->hotspotId));
			} else {
				if (invObj->featureId)
					_vm->addEvent(CSTimeEvent(kCSTimeEventAddFeature, 0xffff, invObj->featureId));
			}

			for (uint i = 0; i < invObj->hotspots.size(); i++) {
				if (invObj->hotspots[i].sceneId != scene->getId())
					continue;
				if (invObj->hotspots[i].hotspotId != 0xffff)
					continue;
				_vm->addEventList(invObj->hotspots[i].events);
			}
		} else {
			// Dropped into the scene.

			CSTimeEvent event;
			event.param1 = 0xffff;
			if (consumeObj) {
				invObj->feature = nullptr;
				invObj->featureDisabled = true;
				event.type = kCSTimeEventDisableHotspot;
				event.param2 = invObj->hotspotId;
			} else {
				invObj->feature = nullptr;
				event.type = kCSTimeEventAddFeature;
				event.param2 = invObj->featureId;
			}
			_vm->addEvent(event);

			if (runConsumeEvents) {
				_vm->addEventList(invObj->hotspots[foundInvObjHotspot].events);
			} else {
				for (uint i = 0; i < invObj->hotspots.size(); i++) {
					if (invObj->hotspots[i].sceneId != scene->getId())
						continue;
					if (invObj->hotspots[i].hotspotId != 0xfffe)
						continue;
					_vm->addEventList(invObj->hotspots[i].events);
				}
			}
		}
	}

	// An item picked up by a click and dropped straight back where it came
	// from gets the click the original would have run: its description in the
	// inventory, or its hotspot's events in the scene.
	if (clickCarry && foundInvObjHotspot == 0xffff) {
		if (grabbedFromInventory()) {
			if (_inventoryDisplay->_itemRect[_inventoryDisplay->getLastSlotClicked()].contains(mousePos))
				_inventoryDisplay->mouseUp(mousePos);
		} else if (isOverDragOrigin(mousePos)) {
			_vm->addEventList(scene->getHotspot(_dragHotspot).events);
		}
	}

	if (_vm->getCase()->getId() == 1 && _vm->getCase()->getCurrScene()->getId() == 4) {
		// Hardcoded behavior for torches in the dark tomb, in the first case.
		if (_draggedItem == 1 && foundInvObjHotspot == 0xffff) {
			// Trying to drag an unlit torch around?
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, 16352));
		} else if (_draggedItem == 2 && _vm->_caseVariable[2] == 1) {
			// This the first time we tried dragging the lit torch around.
			_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, 0, 16354));
		}
	}

	stopTorchLight();

	// TODO: Is this necessary?
	_draggedItem = 0xffff;
}

uint16 CSTimeInterface::findDropHotspot(const Common::Point &pos) {
	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_draggedItem];

	uint16 found = scene->findDropHotspot(invObj, pos);
	if (!_forgivingDrop || !_sceneRect.contains(pos))
		return found;

	// A drop back on the place the item was picked up from lets it go there.
	if (found == 0xffff && isOverDragOrigin(pos))
		return 0xffff;

	// With the click to pick up option, an item is aimed with its picture as
	// much as with the pointer, which sits in the middle of it, so setting the
	// bottom of the item on a place counts too. The place under the pointer
	// wins, unless it also lies under the bottom: then the place found there,
	// which may lie on top of it, does.
	Common::Point base = getDraggedItemBase(pos);
	if (_sceneRect.contains(base)) {
		bool baseCounts = (found == 0xffff);
		if (!baseCounts) {
			Common::Point point = base;
			baseCounts = scene->getHotspot(invObj->hotspots[found].hotspotId).region.containsPoint(point);
		}
		if (baseCounts) {
			uint16 foundBase = scene->findDropHotspot(invObj, base);
			if (foundBase != 0xffff)
				found = foundBase;
		}
	}
	if (found != 0xffff)
		return found;

	// A remote's arrow keys make near misses, so a near miss takes the nearest
	// of the item's places.
	uint squareDistance, squareDistanceBase;
	found = scene->findNearestDropHotspot(invObj, pos, squareDistance);
	if (_sceneRect.contains(base)) {
		uint16 nearestBase = scene->findNearestDropHotspot(invObj, base, squareDistanceBase);
		if (squareDistanceBase < squareDistance) {
			found = nearestBase;
			squareDistance = squareDistanceBase;
		}
	}
	if (squareDistance > kNearMissMargin * kNearMissMargin)
		return 0xffff;
	return found;
}

Common::Point CSTimeInterface::getDraggedItemBase(const Common::Point &pos) {
	// The middle of the bottom edge of the carried item's picture, placed
	// where it is drawn when the pointer is at pos.
	Feature *feature = _vm->getCase()->_inventoryObjs[_draggedItem]->feature;
	if (!feature)
		return pos;

	CSTimeView *view = _vm->getView();
	uint16 compoundSHAPId = view->getCompoundSHAPId(feature->_data.compoundSHAPIndex);
	Common::Rect picture;
	for (uint i = 0; i < FEATURE_BITMAP_ITEMS && feature->_data.bitmapIds[i]; i++) {
		uint16 width, height;
		view->getGfx()->getSubImageSize(compoundSHAPId, feature->_data.bitmapIds[i] - 1, width, height);
		Common::Rect rect(width, height);
		rect.moveTo(feature->_data.bitmapPos[i]);
		if (picture.isEmpty())
			picture = rect;
		else
			picture.extend(rect);
	}
	if (picture.isEmpty())
		return pos;

	const Common::Point &posDiff = ((NewFeature *)feature)->_posDiff;
	picture.translate(pos.x - posDiff.x - feature->_data.currentPos.x, pos.y - posDiff.y - feature->_data.currentPos.y);
	return Common::Point((picture.left + picture.right) / 2, picture.bottom - 1);
}

bool CSTimeInterface::isOverDragOrigin(const Common::Point &pos) {
	if (grabbedFromInventory() || _dragHotspot == 0xffff)
		return false;
	if (_inventoryDisplay->_invRect.contains(pos))
		return false;

	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	if (_dragSceneId != scene->getId())
		return false;

	const CSTimeHotspot &hotspot = scene->getHotspot(_dragHotspot);
	Common::Point point = pos;
	return hotspot.state == 1 && hotspot.region.containsPoint(point);
}

void CSTimeInterface::debugDrop(const Common::Point &pos, uint16 invHotspot, const char *result) {
	if (gDebugLevel < 1)
		return;

	CSTimeScene *scene = _vm->getCase()->getCurrScene();
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_draggedItem];

	Common::String hit = "nothing";
	if (_inventoryDisplay->_invRect.contains(pos))
		hit = "the inventory";
	else if (invHotspot != 0xffff)
		hit = Common::String::format("hotspot %d", invObj->hotspots[invHotspot].hotspotId);

	// The scene's own topmost hotspot under the point, whether or not the
	// item answers to it.
	Common::String under = "none";
	Common::Point point = pos;
	const Common::Array<CSTimeHotspot> &hotspots = scene->getHotspots();
	for (uint i = 0; i < hotspots.size(); i++) {
		if (hotspots[i].state == 1 && hotspots[i].region.containsPoint(point)) {
			under = Common::String::format("%d", i);
			break;
		}
	}

	uint squareDistance;
	uint16 nearest = scene->findNearestDropHotspot(invObj, pos, squareDistance);
	Common::String nearestText = "none";
	if (nearest != 0xffff)
		nearestText = Common::String::format("hotspot %d at %.1f px", invObj->hotspots[nearest].hotspotId, sqrt((double)squareDistance));

	Common::String baseText;
	if (_forgivingDrop) {
		Common::Point base = getDraggedItemBase(pos);
		baseText = Common::String::format(", its bottom at (%d, %d)", base.x, base.y);
	}

	debug(1, "Item %d %s at (%d, %d)%s in scene %d%s: on %s (scene hotspot %s); nearest of its places: %s",
		_draggedItem, result, pos.x, pos.y, baseText.c_str(), scene->getId(), _clickCarry ? " (click)" : "", hit.c_str(), under.c_str(), nearestText.c_str());
}

void CSTimeInterface::startTorchLight(Feature *feature) {
	stopTorchLight();

	// The lit room, with the second note piece on the floor until it's taken.
	const Graphics::Surface *lit = _vm->_gfx->findImage(16001)->getSurface();
	_torchLitBackground = new Graphics::Surface();
	_torchLitBackground->copyFrom(*lit);
	if (!_note->havePiece(1)) {
		const Graphics::Surface *piece = _vm->_gfx->findImage(16002)->getSurface();
		_torchLitBackground->copyRectToSurfaceWithKey(*piece, 133, 270, Common::Rect(piece->w, piece->h), 0);
	}

	// The light (the size of the mask) starts 110 pixels up and left of the
	// torch's top-left corner, and moves with the torch.
	_torchLightOffset = feature->_data.bitmapPos[0] - feature->_data.currentPos + Common::Point(-110, -110);

	feature->_drawProc = (Module::FeatureProc)&CSTimeModule::torchDrawProc;
}

void CSTimeInterface::stopTorchLight() {
	if (!_torchLitBackground)
		return;

	_torchLitBackground->free();
	delete _torchLitBackground;
	_torchLitBackground = nullptr;
}

void CSTimeInterface::drawTorchLight(Feature *feature) {
	if (!_torchLitBackground || _state != kCSTimeInterfaceStateDragging || _draggedItem != 2)
		return;

	const Graphics::Surface *mask = _vm->_gfx->findImage(9000)->getSurface();
	Common::Rect light(mask->w, mask->h);
	light.moveTo(feature->_data.currentPos + _torchLightOffset);

	// Only the scene is lit. The original copies the interface (and the
	// rollover text) into its light buffer instead, which looks the same.
	Common::Rect drawRect = light.findIntersectingRect(_sceneRect);
	drawRect.clip(Common::Rect(_torchLitBackground->w, _torchLitBackground->h));
	if (drawRect.isEmpty())
		return;

	// Where the mask is set, draw the lit room over the dark one.
	Graphics::Surface *screen = _vm->_system->lockScreen();
	for (int y = drawRect.top; y < drawRect.bottom; y++) {
		const byte *maskRow = (const byte *)mask->getBasePtr(drawRect.left - light.left, y - light.top);
		const byte *litRow = (const byte *)_torchLitBackground->getBasePtr(drawRect.left, y);
		byte *dst = (byte *)screen->getBasePtr(drawRect.left, y);
		for (int x = 0; x < drawRect.width(); x++) {
			if (maskRow[x] && litRow[x])
				dst[x] = litRow[x];
		}
	}
	_vm->_system->unlockScreen();
}

void CSTimeInterface::setGrabPoint() {
	_grabPoint = _vm->_system->getEventManager()->getMousePos();
}

bool CSTimeInterface::grabbedFromInventory() {
	return (_inventoryDisplay->_invRect.contains(_grabPoint));
}

void CSTimeInterface::dropItemInInventory(uint16 id) {
	if (_vm->_haveInvItem[id])
		return;

	_vm->_haveInvItem[id] = 1;
	_vm->getCase()->_inventoryObjs[id]->feature = nullptr;
	// An item that was used up can come back, like the axe in case 4.
	_vm->getCase()->_inventoryObjs[id]->featureDisabled = false;

	_inventoryDisplay->insertItemInDisplay(id);

	// TODO: deal with symbols

	if (_vm->getCase()->getCurrConversation()->getState() == (uint)~0 || _vm->getCase()->getCurrConversation()->getState() == 0) {
		// FIXME: additional check here
		// FIXME: play sound 151?
		_inventoryDisplay->draw();
		return;
	}

	// FIXME: ding();
	clearDialogArea();
	_inventoryDisplay->show();
	_inventoryDisplay->draw();
	_inventoryDisplay->setState(kCSTimeInterfaceDroppedInventory);
}

CSTimeHelp::CSTimeHelp(MohawkEngine_CSTime *vm) : _vm(vm) {
	reset();
}

CSTimeHelp::~CSTimeHelp() {
}

void CSTimeHelp::reset() {
	// The questions asked are the case's (0x431b8c in the Windows TIME32.EXE).
	_state = (uint)~0;
	_currEntry = 0xffff;
	_currHover = 0xffff;
	_nextToProcess = 0xffff;
	_qars.clear();
	_askedAlready.clear();
}

bool CSTimeHelp::getAsked(uint16 text) const {
	return Common::find(_askedAlready.begin(), _askedAlready.end(), text) != _askedAlready.end();
}

void CSTimeHelp::addQaR(uint16 text, uint16 speech) {
	CSTimeHelpQaR qar;
	qar.text = text;
	qar.speech = speech;
	_qars.push_back(qar);
}

void CSTimeHelp::start() {
	if (_vm->getInterface()->getInventoryDisplay()->getState() == 4)
		return;

	_state = 2;

	uint16 speech = 5900 + _vm->_rnd->getRandomNumberRng(0, 2);
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, _vm->getCase()->getCurrScene()->getHelperId(), speech));

	if (noHelperChanges())
		return;

	// Play a NIS, making sure the Good Guide is disabled.
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharSetState, _vm->getCase()->getCurrScene()->getHelperId(), 0));
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharPlayNIS, _vm->getCase()->getCurrScene()->getHelperId(), 0));
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharSetState, _vm->getCase()->getCurrScene()->getHelperId(), 0));
}

void CSTimeHelp::end(bool runEvents) {
	_state = (uint)~0;
	_currHover = 0xffff;

	_vm->getInterface()->clearDialogArea();
	_vm->getInterface()->getInventoryDisplay()->show();

	if (noHelperChanges())
		return;

	_vm->addEvent(CSTimeEvent(kCSTimeEventCharSetState, _vm->getCase()->getCurrScene()->getHelperId(), 1));
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharSomeNIS55, _vm->getCase()->getCurrScene()->getHelperId(), 1));
}

void CSTimeHelp::cleanupAfterFlapping() {
	if (_state == 2) {
		// Startup.
		_vm->getInterface()->getInventoryDisplay()->hide();
		selectStrings();
		display();
		_state = 1;
		return;
	}

	if (_nextToProcess == 0xffff)
		return;

	unhighlightLine(_nextToProcess);
	_nextToProcess = 0xffff;

	// TODO: case 18 hard-coding
}

void CSTimeHelp::mouseDown(Common::Point &pos) {
	for (uint i = 0; i < _qars.size(); i++) {
		Common::Rect thisRect = _vm->getInterface()->_dialogTextRect;
		thisRect.top += 1 + i*15;
		thisRect.bottom = thisRect.top + 15;
		if (!thisRect.contains(pos))
			continue;

		_currEntry = i;
		highlightLine(i);
		_vm->getInterface()->cursorSetShape(5);
	}
}

void CSTimeHelp::mouseMove(Common::Point &pos) {
	bool mouseIsDown = _vm->getEventManager()->getButtonState() & 1;

	for (uint i = 0; i < _qars.size(); i++) {
		Common::Rect thisRect = _vm->getInterface()->_dialogTextRect;
		thisRect.top += 1 + i*15;
		thisRect.bottom = thisRect.top + 15;
		if (!thisRect.contains(pos))
			continue;

		if (mouseIsDown) {
			if (i != _currEntry)
				break;
			highlightLine(i);
		}

		_vm->getInterface()->cursorOverHotspot();
		_currHover = i;
		return;
	}

	if (_currHover != 0xffff) {
		if (_vm->getInterface()->cursorGetShape() != 3) {
			unhighlightLine(_currHover);
			_vm->getInterface()->cursorSetShape(1);
		}
		_currHover = 0xffff;
	}
}

void CSTimeHelp::mouseUp(Common::Point &pos) {
	if (_currEntry == 0xffff || _qars[_currEntry].speech == 0) {
		_vm->getInterface()->cursorSetShape(1);
		end();
		return;
	}

	Common::Rect thisRect = _vm->getInterface()->_dialogTextRect;
	thisRect.top += 1 + _currEntry*15;
	thisRect.bottom = thisRect.top + 15;
	if (!thisRect.contains(pos))
		return;

	_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, _vm->getCase()->getCurrScene()->getHelperId(), 5900 + _qars[_currEntry].speech));
	_nextToProcess = _currEntry;
	_askedAlready.push_back(_qars[_currEntry].text);
}

void CSTimeHelp::display() {
	_vm->getInterface()->clearDialogArea();

	for (uint i = 0; i < _qars.size(); i++) {
		uint16 text = _qars[i].text;
		_vm->getInterface()->displayDialogLine(5900 + text, i, getAsked(text) ? 13 : 32);
	}
}

void CSTimeHelp::highlightLine(uint line) {
	uint16 text = _qars[line].text;
	_vm->getInterface()->displayDialogLine(5900 + text, line, 244);
}

void CSTimeHelp::unhighlightLine(uint line) {
	uint16 text = _qars[line].text;
	_vm->getInterface()->displayDialogLine(5900 + text, line, getAsked(text) ? 13 : 32);
}


void CSTimeHelp::selectStrings() {
	_qars.clear();
	_vm->getCase()->selectHelpStrings();
}

bool CSTimeHelp::noHelperChanges() {
	// These are hardcoded.
	if (_vm->getCase()->getId() == 4 && _vm->getCase()->getCurrScene()->getId() == 5)
		return true;
	if (_vm->getCase()->getId() == 5)
		return true;
	if (_vm->getCase()->getId() == 14 && _vm->getCase()->getCurrScene()->getId() == 4)
		return true;
	if (_vm->getCase()->getId() == 17 && _vm->getCase()->getCurrScene()->getId() == 2)
		return true;

	return false;
}

CSTimeInventoryDisplay::CSTimeInventoryDisplay(MohawkEngine_CSTime *vm, Common::Rect baseRect) : _vm(vm) {
	_state = 0;
	_cuffsState = false;
	_cuffsShape = 10;

	_draggedItem = 0;

	_invRect = baseRect;

	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		_itemRect[i].left = baseRect.left + 15 + i * 92;
		_itemRect[i].top = baseRect.top + 5;
		_itemRect[i].right = _itemRect[i].left + 90;
		_itemRect[i].bottom = _itemRect[i].top + 70;
	}
}

CSTimeInventoryDisplay::~CSTimeInventoryDisplay() {
}

void CSTimeInventoryDisplay::install() {
	uint count = _vm->getCase()->_inventoryObjs.size() - 1;

	// FIXME: some cases have hard-coded counts

	_vm->getView()->installGroup(9000, count, 0, true, 9000);
}

void CSTimeInventoryDisplay::uninstall() {
	Common::Array<CSTimeInventoryObject *> &invObjs = _vm->getCase()->_inventoryObjs;
	for (uint i = 0; i < invObjs.size(); i++) {
		if (!invObjs[i]->feature)
			continue;
		_vm->getView()->removeFeature(invObjs[i]->feature, true);
		invObjs[i]->feature = nullptr;
	}

	_vm->getView()->removeGroup(9000);
}

void CSTimeInventoryDisplay::draw() {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_displayedItems[i]];

		if (invObj->featureDisabled)
			continue;

		if (invObj->feature) {
			invObj->feature->resetFeatureScript(1, 0);
			continue;
		}

		// TODO: 0x2000 is set! help?
		uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop | 0x2000;
		if (i == TIME_CUFFS_ID) {
			// Time Cuffs are handled differently.
			// TODO: Can we not use _cuffsShape here?
			uint16 id = 100 + 10;
			if (_cuffsState) {
				id = 100 + 12;
				flags &= ~kFeatureNewNoLoop;
			}
			invObj->feature = _vm->getView()->installViewFeature(id, flags, nullptr);
		} else {
			Common::Point pos((_itemRect[i].left + _itemRect[i].right) / 2, (_itemRect[i].top + _itemRect[i].bottom) / 2);
			uint16 id = 9000 + (invObj->id - 1);
			invObj->feature = _vm->getView()->installViewFeature(id, flags, &pos);
		}
	}
}

void CSTimeInventoryDisplay::show() {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_displayedItems[i]];
		if (!invObj->feature)
			continue;
		invObj->feature->show();
	}
}

void CSTimeInventoryDisplay::hide() {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_displayedItems[i]];
		if (!invObj->feature)
			continue;
		invObj->feature->hide(true);
	}
}

void CSTimeInventoryDisplay::idle() {
	if (_vm->getInterface()->getCarmenNote()->getState() ||
		_vm->getCase()->getCurrConversation()->getState() != 0xffff ||
		_vm->getInterface()->getHelp()->getState() != 0xffff) {
		if (_state == 4) {
			// FIXME: check timeout!
			hide();
			_vm->getCase()->getCurrConversation()->display();
			_state = 0;
		}
		return;
	}

	if (!_state)
		return;

	// FIXME: deal with actual inventory stuff
}

void CSTimeInventoryDisplay::clearDisplay() {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++)
		_displayedItems[i] = 0xffff;

	// We always start out with the Time Cuffs.
	_vm->_haveInvItem[TIME_CUFFS_ID] = 1;
	insertItemInDisplay(TIME_CUFFS_ID);

	_cuffsState = false;
}

void CSTimeInventoryDisplay::insertItemInDisplay(uint16 id) {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++)
		if (_displayedItems[i] == id)
			return;

	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++)
		if (_displayedItems[i] == 0xffff) {
			_displayedItems[i] = id;
			return;
		}

	error("couldn't insert item into display");
}

void CSTimeInventoryDisplay::removeItem(uint16 id) {
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[id];
	if (invObj->feature) {
		_vm->getView()->removeFeature(invObj->feature, true);
		invObj->feature = nullptr;
	}
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++)
		if (_displayedItems[i] == id)
			_displayedItems[i] = 0xffff;
}

void CSTimeInventoryDisplay::mouseDown(Common::Point &pos) {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		if (!_itemRect[i].contains(pos))
			continue;
		_draggedItem = i;
		_vm->getInterface()->cursorSetShape(8);
		_vm->getInterface()->setGrabPoint();
		_vm->getInterface()->setState(kCSTimeInterfaceStateDragStart);
	}
}

void CSTimeInventoryDisplay::mouseMove(Common::Point &pos) {
	bool mouseIsDown = _vm->getEventManager()->getButtonState() & 1;
	if (mouseIsDown && _vm->getInterface()->cursorGetShape() == 8) {
		Common::Point grabPoint = _vm->getInterface()->getGrabPoint();
		if (mouseIsDown && (abs(grabPoint.x - pos.x) > 2 || abs(grabPoint.y - pos.y) > 2)) {
			if (_vm->getInterface()->grabbedFromInventory()) {
				_vm->getInterface()->startDragging(getLastDisplayedClicked());
			} else {
				// TODO: CSTimeScene::mouseMove does quite a lot more, why not here too?
				_vm->getInterface()->startDragging(_vm->getCase()->getCurrScene()->getInvObjForCurrentHotspot());
			}
		}
	}

	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		if (!_itemRect[i].contains(pos))
			continue;
		CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[_displayedItems[i]];
		Common::String text = "Pick up ";
		// TODO: special-case for case 11, scene 3, inv obj 1 (just use "Read " instead)
		text += _vm->getCase()->getRolloverText(invObj->stringId);
		_vm->getInterface()->displayTextLine(text);
		_vm->getInterface()->cursorOverHotspot();
		// FIXME: there's some trickery here to store the id for the below
		return;
	}

	if (false /* FIXME: if we get here and the stored id mentioned above is set.. */) {
		_vm->getInterface()->clearTextLine();
		if (_vm->getInterface()->getState() != kCSTimeInterfaceStateDragging) {
			if (_vm->getInterface()->cursorGetShape() != 3 && _vm->getInterface()->cursorGetShape() != 9)
				_vm->getInterface()->cursorSetShape(1);
		}
		// FIXME: reset that stored id
	}
}

void CSTimeInventoryDisplay::mouseUp(Common::Point &pos) {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == 0xffff)
			continue;
		if (!_itemRect[i].contains(pos))
			continue;
		// TODO: instead, stupid hack for case 11, scene 3, inv obj 1 (kCSTimeEventShowSailingPuzzle, 0xffff, 0xffff)
		// TODO: instead, stupid hack for case 18, scene not 3, inv obj 4 (kCSTimeEventCondition, 1, 29)
		CSTimeEvent event;
		event.param1 = _vm->getCase()->getCurrScene()->getHelperId();
		if (event.param1 == 0xffff)
			event.type = kCSTimeEventSpeech;
		else
			event.type = kCSTimeEventCharStartFlapping;
		if (i == TIME_CUFFS_ID) {
			if (_cuffsState)
				event.param2 = 9903;
			else
				event.param2 = 9902;
		} else {
			event.param2 = 9905 + _displayedItems[i];
		}
		_vm->addEvent(event);
	}
}

void CSTimeInventoryDisplay::activateCuffs(bool active) {
	_cuffsState = active;
	if (!_cuffsState)
		return;

	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[TIME_CUFFS_ID];
	_cuffsShape = 11;
	if (invObj->feature)
		_vm->getView()->removeFeature(invObj->feature, true);
	uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop;
	invObj->feature = _vm->getView()->installViewFeature(100 + _cuffsShape, flags, nullptr);
	invObj->featureDisabled = false;
}

void CSTimeInventoryDisplay::setCuffsFlashing() {
	CSTimeInventoryObject *invObj = _vm->getCase()->_inventoryObjs[TIME_CUFFS_ID];
	_cuffsShape = 12;
	if (invObj->feature)
		_vm->getView()->removeFeature(invObj->feature, true);
	uint32 flags = kFeatureSortStatic | 0x2000;
	invObj->feature = _vm->getView()->installViewFeature(100 + _cuffsShape, flags, nullptr);
	invObj->featureDisabled = false;
}

bool CSTimeInventoryDisplay::isItemDisplayed(uint16 id) {
	for (uint i = 0; i < MAX_DISPLAYED_ITEMS; i++) {
		if (_displayedItems[i] == id)
			return true;
	}

	return false;
}

// Rects are left, top, right, bottom, in screen coordinates.

// The open Chronopedia.
static const int16 kBookRect[4] = { 25, 6, 610, 442 };
// Clicking the left or right half of the book turns the page, except in the tab strip.
static const int16 kBookPrevRect[4] = { 25, 6, 305, 442 };
static const int16 kBookNextRect[4] = { 345, 6, 610, 442 };
static const int16 kBookTabStripRect[4] = { 80, 380, 565, 442 };

// The tabs for cases 1 to 20. There is no case 2, so its tab shares case 1's.
static const int16 kBookTabRects[NUM_BOOK_TABS][4] = {
	{  87, 393, 132, 403 }, {  87, 393, 132, 403 }, { 113, 405, 148, 425 }, { 144, 393, 169, 403 },
	{ 167, 415, 193, 425 }, { 191, 393, 216, 403 }, { 214, 415, 239, 425 }, { 238, 393, 262, 403 },
	{ 262, 415, 288, 425 }, { 285, 393, 310, 403 }, { 309, 415, 335, 425 }, { 332, 393, 357, 403 },
	{ 356, 415, 381, 425 }, { 379, 393, 404, 403 }, { 403, 415, 428, 425 }, { 426, 393, 451, 403 },
	{ 452, 415, 477, 425 }, { 472, 393, 498, 403 }, { 499, 415, 524, 425 }, { 509, 393, 557, 403 }
};

// Where each case's marker goes on the map.
static const int16 kBookMapMarkerPos[NUM_BOOK_TABS][2] = {
	{ 405, 238 }, { 405, 238 }, { 395, 226 }, { 350, 218 }, { 474, 232 },
	{ 384, 216 }, { 469, 216 }, { 380, 250 }, { 389, 222 }, { 339, 272 },
	{ 381, 230 }, { 393, 226 }, { 322, 247 }, { 384, 215 }, { 334, 230 },
	{ 310, 224 }, { 397, 222 }, { 339, 225 }, { 411, 215 }, { 308, 230 }
};

static bool bookRectContains(const int16 rect[4], const Common::Point &pos) {
	return Common::Rect(rect[0], rect[1], rect[2], rect[3]).contains(pos);
}

// The text of both pages is laid out on two 230x345 pages, side by side.
#define BOOK_TEXT_LEFT 75
#define BOOK_TEXT_TOP 25
#define BOOK_RIGHT_PAGE_LEFT 345
#define BOOK_PAGE_WIDTH 230
#define BOOK_PAGE_HEIGHT 345
// The first page leaves room for the case picture; the others for the page number.
#define BOOK_FIRST_PAGE_TOP 130
#define BOOK_PAGE_TOP 20
// A new section doesn't start on a page with less room than this left.
#define BOOK_MIN_SECTION_SPACE 32
#define BOOK_TEXT_COLOR 241

#define BOOK_NUM_STRINGS 9
#define BOOK_PAGE_BREAK '\x11'

enum {
	kBookControlNone = -1,
	kBookControlPrev = -2,
	kBookControlNext = -3
	// Values from 0 are tabs.
};

CSTimeBook::CSTimeBook(MohawkEngine_CSTime *vm) : _vm(vm) {
	_state = 0;
	_smallBookFeature = nullptr;

	_resourcesLoaded = false;
	_baseId = 300;
	_currCase = 1;
	_maxCase = 1;
	_currPage = 0;
	_picturePage = 0;
	_mapPage = 0;
	_pageCount = 0;
	_textChanged = false;
	_overControl = false;

	_bookFeature = nullptr;
	_textFeature = nullptr;
	_extraFeature = nullptr;
	for (uint i = 0; i < NUM_BOOK_TABS; i++)
		_tabFeatures[i] = nullptr;
	_pictureFeatures[0] = _pictureFeatures[1] = nullptr;
	_mapFeature = nullptr;
	_markerFeature = nullptr;
}

CSTimeBook::~CSTimeBook() {
}

void CSTimeBook::drawSmallBook() {
	if (!_smallBookFeature) {
		_smallBookFeature = _vm->getView()->installViewFeature(101, kFeatureSortStatic | kFeatureNewNoLoop, nullptr);
	} else {
		_smallBookFeature->resetFeature(false, nullptr, 0);
	}
}

void CSTimeBook::uninstall() {
	if (_state)
		close();
	removeFeature(_smallBookFeature);
}

void CSTimeBook::loadResources() {
	if (_resourcesLoaded)
		return;

	_vm->loadResourceFile("data/history");

	// The demo uses hardcoded system fonts
	if (!(_vm->getFeatures() & GF_DEMO)) {
		if (!_quoteFont.loadFromFON("Int1010.fon"))
			error("failed to load Chronopedia quote font");
		if (!_headingFont.loadFromFON("IntBld12.fon"))
			error("failed to load Chronopedia heading font");
	}

	_resourcesLoaded = true;
}

const Graphics::Font &CSTimeBook::getFont(CSTimeBookTextStyle style) const {
	if (style == kCSTimeBookTextBody)
		return _vm->getInterface()->getDialogFont();

	// HACK: Use a ScummVM GUI font in place of a system one for the demo
	if (_vm->getFeatures() & GF_DEMO)
		return *FontMan.getFontByUsage(Graphics::FontManager::kGUIFont);

	if (style == kCSTimeBookTextQuote)
		return _quoteFont;
	return _headingFont;
}

void CSTimeBook::open() {
	CSTimeConversation *conv = _vm->getCase()->getCurrConversation();
	if (conv->getState() != (uint)~0)
		conv->end(false);
	CSTimeHelp *help = _vm->getInterface()->getHelp();
	if (help->getState() != (uint)~0)
		help->end();
	// TODO: kill symbols too

	_vm->getInterface()->cursorSetShape(3);

	loadResources();

	// Without saved progress, the current case is the furthest the player has got.
	_currCase = _vm->getCase()->getId();
	_maxCase = _currCase;
	_baseId = (_currCase == 20) ? 600 : 300;
	_vm->getView()->installGroup(_baseId, 88, 0, true, _baseId);

	if (_smallBookFeature) {
		_vm->getView()->removeFeature(_smallBookFeature, true);
		_smallBookFeature = nullptr;
	}

	uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop;
	_bookFeature = _vm->getView()->installViewFeature(_baseId, flags, nullptr);

	_textFeature = _vm->getView()->installViewFeature(0, 0, nullptr);
	_textFeature->_data.bounds = Common::Rect(BOOK_TEXT_LEFT, BOOK_TEXT_TOP, BOOK_RIGHT_PAGE_LEFT + BOOK_PAGE_WIDTH, BOOK_TEXT_TOP + BOOK_PAGE_HEIGHT);
	_textFeature->_data.bitmapIds[0] = 0;
	_textFeature->_moveProc = (Module::FeatureProc)&CSTimeModule::bookTextMoveProc;
	_textFeature->_drawProc = (Module::FeatureProc)&CSTimeModule::bookTextDrawProc;
	_textFeature->_timeProc = nullptr;
	_textFeature->_flags = kFeatureOldSortForeground; // FIXME: not in original

	_extraFeature = _vm->getView()->installViewFeature(_baseId + 5, flags, nullptr);

	setupCase();
	_state = 2;

	// Replace the wait cursor with the one for where the mouse is.
	_overControl = true;
	Common::Point pos = _vm->getEventManager()->getMousePos();
	mouseMove(pos);
}

void CSTimeBook::close() {
	removeCaseFeatures();
	removeFeature(_extraFeature);
	removeFeature(_textFeature);
	removeFeature(_bookFeature);
	_pages.clear();

	_vm->getView()->removeGroup(_baseId);
	drawSmallBook();
	_state = 0;
}

void CSTimeBook::removeFeature(Feature *&feature) {
	if (!feature)
		return;
	_vm->getView()->removeFeature(feature, true);
	feature = nullptr;
}

void CSTimeBook::removeCaseFeatures() {
	for (uint i = 0; i < NUM_BOOK_TABS; i++)
		removeFeature(_tabFeatures[i]);
	removeFeature(_pictureFeatures[0]);
	removeFeature(_pictureFeatures[1]);
	removeFeature(_mapFeature);
	removeFeature(_markerFeature);
}

void CSTimeBook::setupCase() {
	removeCaseFeatures();

	layoutText();
	_currPage = 0;

	uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop;
	for (uint i = 0; i < NUM_BOOK_TABS; i++) {
		if (i >= _maxCase || i == (uint)_currCase - 1)
			continue;
		_tabFeatures[i] = _vm->getView()->installViewFeature(_baseId + 6 + i, flags, nullptr);
	}
	_tabFeatures[_currCase - 1] = _vm->getView()->installViewFeature(_baseId + 25 + _currCase, flags, nullptr);

	updatePageFeatures();
	_textChanged = true;
}

void CSTimeBook::layoutText() {
	_pages.clear();
	_pages.resize(1);

	uint page = 0;
	uint y = BOOK_FIRST_PAGE_TOP;

	for (uint i = 0; i < BOOK_NUM_STRINGS; i++) {
		CSTimeBookTextStyle style;
		if (i == 0)
			style = kCSTimeBookTextQuote;
		else if (i % 2)
			style = kCSTimeBookTextHeading;
		else
			style = kCSTimeBookTextBody;
		const Graphics::Font &font = getFont(style);
		uint height = font.getFontHeight();

		Common::SeekableReadStream *stream = _vm->getResource(ID_STRI, 1000 + _currCase * 100 + i);
		Common::String text = readString(stream);
		delete stream;

		// A page break ends the section's page.
		bool pageBreak = false;
		size_t breakPos = text.findFirstOf(BOOK_PAGE_BREAK);
		if (breakPos != Common::String::npos) {
			text = Common::String(text.c_str(), breakPos);
			pageBreak = true;
		}

		// Each line break ends a line, and a final one doesn't start another.
		Common::Array<Common::String> lines;
		Common::String paragraph;
		for (uint j = 0; j <= text.size(); j++) {
			if (j < text.size() && text[j] == '\r')
				continue;
			if (j < text.size() && text[j] != '\n') {
				paragraph += text[j];
				continue;
			}
			if (j == text.size() && paragraph.empty())
				break;
			if (paragraph.empty())
				lines.push_back(paragraph);
			else
				font.wordWrapText(paragraph, BOOK_PAGE_WIDTH, lines);
			paragraph.clear();
		}

		for (uint j = 0; j < lines.size(); j++) {
			if (y + height > BOOK_PAGE_HEIGHT) {
				page++;
				_pages.resize(page + 1);
				y = BOOK_PAGE_TOP;
			}
			CSTimeBookLine line;
			line.text = lines[j];
			line.y = y;
			line.style = style;
			_pages[page].push_back(line);
			y += height;
		}

		if (pageBreak)
			y = BOOK_PAGE_HEIGHT;
		if (i + 1 < BOOK_NUM_STRINGS && BOOK_PAGE_HEIGHT - y < BOOK_MIN_SECTION_SPACE) {
			page++;
			_pages.resize(page + 1);
			y = BOOK_PAGE_TOP;
		}
	}

	// Drop a page started for text that never came.
	if (_pages.size() > 1 && _pages.back().empty())
		_pages.pop_back();

	// The second picture takes the left page of the next spread, and the map its right page.
	uint lastTextPage = _pages.size() - 1;
	_picturePage = ((lastTextPage + 2) / 2) * 2;
	_mapPage = _picturePage + 1;
	_pageCount = _mapPage + 1;
}

void CSTimeBook::updatePageFeatures() {
	uint32 flags = kFeatureSortStatic | kFeatureNewNoLoop;

	if (_currPage == 0) {
		if (!_pictureFeatures[0])
			_pictureFeatures[0] = _vm->getView()->installViewFeature(_baseId + 44 + _currCase * 2, flags, nullptr);
	} else {
		removeFeature(_pictureFeatures[0]);
	}

	if (_currPage == _picturePage && _currCase != 20) {
		if (!_pictureFeatures[1])
			_pictureFeatures[1] = _vm->getView()->installViewFeature(_baseId + 45 + _currCase * 2, flags, nullptr);
	} else {
		removeFeature(_pictureFeatures[1]);
	}

	if (_currPage + 1 == _mapPage) {
		if (!_mapFeature)
			_mapFeature = _vm->getView()->installViewFeature(_baseId + 86, flags, nullptr);
		if (!_markerFeature) {
			Common::Point pos(kBookMapMarkerPos[_currCase - 1][0], kBookMapMarkerPos[_currCase - 1][1]);
			_markerFeature = _vm->getView()->installViewFeature(_baseId + 87, flags, &pos);
		}
	} else {
		removeFeature(_mapFeature);
		removeFeature(_markerFeature);
	}
}

void CSTimeBook::turnToPage(uint page) {
	_currPage = page;
	updatePageFeatures();
	_bookFeature->resetFeature(false, nullptr, 0);
	_textChanged = true;
}

int CSTimeBook::getControlAt(const Common::Point &pos) {
	bool inTabStrip = bookRectContains(kBookTabStripRect, pos);
	if (bookRectContains(kBookPrevRect, pos) && !inTabStrip) {
		if (_currPage != 0)
			return kBookControlPrev;
	} else if (bookRectContains(kBookNextRect, pos) && !inTabStrip) {
		if (_currPage + 2 < _pageCount)
			return kBookControlNext;
	} else {
		for (uint i = 0; i < NUM_BOOK_TABS; i++)
			if (bookRectContains(kBookTabRects[i], pos) && i + 1 <= _maxCase)
				return i;
	}

	return kBookControlNone;
}

void CSTimeBook::mouseDown(Common::Point &pos) {
	_vm->getInterface()->cursorSetShape(getControlAt(pos) != kBookControlNone ? 5 : 4);
}

void CSTimeBook::mouseMove(Common::Point &pos) {
	bool overControl = getControlAt(pos) != kBookControlNone;
	bool mouseIsDown = _vm->getEventManager()->getButtonState() & 1;

	if (_overControl && !overControl) {
		_vm->getInterface()->cursorSetShape(mouseIsDown ? 4 : 1);
		_overControl = false;
	}

	if (overControl) {
		_vm->getInterface()->cursorSetShape(mouseIsDown ? 5 : 2);
		_overControl = true;
	}
}

void CSTimeBook::mouseUp(Common::Point &pos) {
	_vm->getInterface()->cursorChangeShape(1);

	if (!bookRectContains(kBookRect, pos)) {
		close();
		return;
	}

	int control = getControlAt(pos);
	if (control == kBookControlPrev) {
		turnToPage(_currPage - 2);
	} else if (control == kBookControlNext) {
		turnToPage(_currPage + 2);
	} else if (control >= 0) {
		_currCase = control + 1;
		setupCase();
		_bookFeature->resetFeature(false, nullptr, 0);
	}

	mouseMove(pos);
}

bool CSTimeBook::checkTextChanged() {
	bool changed = _textChanged;
	_textChanged = false;
	return changed;
}

void CSTimeBook::drawText() {
	Graphics::Surface *screen = _vm->_system->lockScreen();

	for (uint side = 0; side < 2; side++) {
		uint page = _currPage + side;
		if (page >= _pages.size())
			continue;

		int x = side ? BOOK_RIGHT_PAGE_LEFT : BOOK_TEXT_LEFT;
		for (uint i = 0; i < _pages[page].size(); i++) {
			const CSTimeBookLine &line = _pages[page][i];
			Graphics::TextAlign align = (line.style == kCSTimeBookTextBody) ? Graphics::kTextAlignLeft : Graphics::kTextAlignCenter;
			getFont(line.style).drawString(screen, line.text, x, BOOK_TEXT_TOP + line.y, BOOK_PAGE_WIDTH, BOOK_TEXT_COLOR, align);
		}
	}

	// Page numbers, at the top of both pages (except the first).
	const Graphics::Font &font = getFont(kCSTimeBookTextQuote);
	int width = BOOK_RIGHT_PAGE_LEFT + BOOK_PAGE_WIDTH - BOOK_TEXT_LEFT;
	if (_currPage != 0) {
		Common::String text = Common::String::format("%d of %d", _currPage + 1, _pageCount);
		font.drawString(screen, text, BOOK_TEXT_LEFT, BOOK_TEXT_TOP, width, BOOK_TEXT_COLOR, Graphics::kTextAlignLeft);
	}
	Common::String text = Common::String::format("%d of %d", _currPage + 2, _pageCount);
	font.drawString(screen, text, BOOK_TEXT_LEFT, BOOK_TEXT_TOP, width, BOOK_TEXT_COLOR, Graphics::kTextAlignRight);

	_vm->_system->unlockScreen();
}

CSTimeCarmenNote::CSTimeCarmenNote(MohawkEngine_CSTime *vm) : _vm(vm) {
	_state = 0;
	_feature = nullptr;
	clearPieces();
}

CSTimeCarmenNote::~CSTimeCarmenNote() {
}

void CSTimeCarmenNote::clearPieces() {
	for (uint i = 0; i < NUM_NOTE_PIECES; i++)
		_pieces[i] = 0xffff;
}

bool CSTimeCarmenNote::havePiece(uint16 piece) {
	for (uint i = 0; i < NUM_NOTE_PIECES; i++) {
		if (piece == 0xffff) {
			if (_pieces[i] != 0xffff)
				return true;
		} else if (_pieces[i] == piece)
			return true;
	}

	return false;
}

void CSTimeCarmenNote::addPiece(uint16 piece, uint16 speech) {
	uint i;
	for (i = 0; i < NUM_NOTE_PIECES; i++) {
		if (_pieces[i] == 0xffff) {
			_pieces[i] = piece;
			break;
		}
	}
	if (i == NUM_NOTE_PIECES)
		error("addPiece couldn't add piece to carmen note");

	// Get the Good Guide to say something.
	if (i == 2)
		speech = 9900; // Found the third piece.
	if (speech != 0xffff) {
		// In case 5's winter house, the Good Guide stays behind the guard, who
		// gives us the note (0x437f62 in the Windows TIME32.EXE).
		if (_vm->getCase()->getId() == 5 && _vm->getCase()->getCurrScene()->getId() == 4)
			_vm->addEvent(CSTimeEvent(kCSTimeEventSetInsertBeforeChar, 1, 0xffff));
		_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, _vm->getCase()->getCurrScene()->getHelperId(), speech));
	}

	// Remove the note feature, if any.
	uint16 noteFeatureId = _vm->getCase()->getNoteFeatureId(piece);
	if (noteFeatureId != 0xffff)
		_vm->addEvent(CSTimeEvent(kCSTimeEventDisableFeature, 0xffff, noteFeatureId));

	_vm->addEvent(CSTimeEvent(kCSTimeEventShowBigNote, 0xffff, 0xffff));

	if (i != 2)
		return;

	_vm->addEvent(CSTimeEvent(kCSTimeEventCharPlayNIS, _vm->getCase()->getCurrScene()->getHelperId(), 3));
	_vm->addEvent(CSTimeEvent(kCSTimeEventCharStartFlapping, _vm->getCase()->getCurrScene()->getHelperId(), 9901));
	_vm->addEvent(CSTimeEvent(kCSTimeEventActivateCuffs, 0xffff, 0xffff));
}

void CSTimeCarmenNote::drawSmallNote() {
	if (!havePiece(0xffff))
		return;

	uint16 id = 100;
	if (_pieces[2] != 0xffff)
		id += 5;
	else if (_pieces[1] != 0xffff)
		id += 4;
	else
		id += 2;

	if (_feature)
		_vm->getView()->removeFeature(_feature, true);
	_feature = _vm->getView()->installViewFeature(id, kFeatureSortStatic | kFeatureNewNoLoop, nullptr);
}

void CSTimeCarmenNote::drawBigNote() {
	if (_vm->getCase()->getCurrConversation()->getState() != (uint)~0) {
		_vm->getCase()->getCurrConversation()->end(false);
	} else if (_vm->getInterface()->getHelp()->getState() != (uint)~0) {
		_vm->getInterface()->getHelp()->end();
	}
	// TODO: kill symbols too

	uint16 id = 100;
	if (_pieces[2] != 0xffff)
		id += 9;
	else if (_pieces[1] != 0xffff)
		id += 8;
	else
		id += 6;

	if (_feature)
		_vm->getView()->removeFeature(_feature, true);
	_feature = _vm->getView()->installViewFeature(id, kFeatureSortStatic | kFeatureNewNoLoop, nullptr);
	_feature->_drawProc = (Module::FeatureProc)&CSTimeModule::noteTextDrawProc;
	_state = 2;
}

// Where each slot's text goes on the big note (0x4cfa70 in TIME32.EXE).
static const Common::Rect kNoteTextRects[NUM_NOTE_PIECES] = {
	Common::Rect(215, 20, 457, 98),
	Common::Rect(220, 157, 457, 271),
	Common::Rect(215, 314, 457, 394)
};

#define NOTE_TEXT_COLOR 241

void CSTimeCarmenNote::drawBigNoteText() {
	const Graphics::Font &font = _vm->getInterface()->getNormalFont();
	int height = font.getFontHeight();

	Graphics::Surface *screen = _vm->_system->lockScreen();

	for (uint i = 0; i < NUM_NOTE_PIECES; i++) {
		if (_pieces[i] == 0xffff)
			continue;

		// The text goes by slot, not by piece, as the art does: the note
		// fills from the top in the order the pieces were found (as in the
		// original's draw proc, 0x437e10 in TIME32.EXE). Case 19 has only
		// the first string.
		uint16 id = 8000 + i;
		if (!_vm->hasResource(ID_STRI, id))
			continue;
		Common::SeekableReadStream *stream = _vm->getResource(ID_STRI, id);
		Common::String text = readString(stream);
		delete stream;

		const Common::Rect &rect = kNoteTextRects[i];
		Common::Array<Common::String> lines;
		font.wordWrapText(text, rect.width(), lines);

		// Centred both ways in the slot's rect, and clipped to it.
		Graphics::Surface area = screen->getSubArea(rect);
		int y = rect.height() / 2 - (int)lines.size() * height / 2;
		for (uint j = 0; j < lines.size(); j++)
			font.drawString(&area, lines[j], 0, y + j * height, rect.width(), NOTE_TEXT_COLOR, Graphics::kTextAlignCenter);
	}

	_vm->_system->unlockScreen();
}

void CSTimeCarmenNote::closeNote() {
	_state = 0;
	drawSmallNote();
}

void CSTimeCarmenNote::uninstall() {
	_state = 0;
	if (!_feature)
		return;
	_vm->getView()->removeFeature(_feature, true);
	_feature = nullptr;
}

CSTimeOptions::CSTimeOptions(MohawkEngine_CSTime *vm) : _vm(vm) {
	_state = 0;
}

CSTimeOptions::~CSTimeOptions() {
}

} // End of namespace Mohawk
