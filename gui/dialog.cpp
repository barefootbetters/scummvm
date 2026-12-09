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
#include "common/rect.h"
#include "common/util.h"

#include "gui/gui-manager.h"
#include "gui/dialog.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"
#include "gui/widgets/scrollcontainer.h"

namespace GUI {

Dialog::Dialog(int x, int y, int w, int h, bool scale)
	: GuiObject(x, y, w, h, scale),
	  _mouseWidget(nullptr), _focusedWidget(nullptr), _dragWidget(nullptr), _dragHookWidget(nullptr), _tickleWidget(nullptr),
	  _visible(false), _drawerSounds(true), _backgroundType(GUI::ThemeEngine::kDialogBackgroundDefault), _handlingMouseWheel(false) {
	// Some dialogs like LauncherDialog use internally a fixed size, even though
	// their widgets rely on the layout to be initialized correctly by the theme.
	// Thus we need to catch screen changes here too. If we do not do that, it
	// will for example crash after returning to the launcher when the user
	// started a 640x480 game with a non 1x scaler.
	g_gui.checkScreenChange();

	_result = -1;
}

Dialog::Dialog(const Common::String &name)
	: GuiObject(name),
	  _mouseWidget(nullptr), _focusedWidget(nullptr), _dragWidget(nullptr), _dragHookWidget(nullptr), _tickleWidget(nullptr),
	  _visible(false), _drawerSounds(true), _backgroundType(GUI::ThemeEngine::kDialogBackgroundDefault), _handlingMouseWheel(false) {

	// It may happen that we have 3x scaler in launcher (960xY) and then 640x480
	// game will be forced to 1x. At this stage GUI will not be aware of
	// resolution change, so widgets will be off screen. This forces it to
	// recompute
	//
	// Fixes bug #2892: "HE: When 3x graphics are chosen, F5 crashes game"
	// and bug #2903: "SCUMM: F5 crashes game (640x480)"
	g_gui.checkScreenChange();

	_result = -1;
}

int Dialog::runModal() {
	// Open up
	open();

	// Start processing events
	g_gui.runLoop();

	// Return the result code
	return _result;
}

void Dialog::open() {
	// Only a dialog over another one is a drawer: the launcher (or the
	// in-game menu over a game) opening on its own isn't
	bool overAnother = g_gui.isActive();

	_result = 0;
	_visible = true;
	g_gui.openDialog(this);

	setDefaultFocusedWidget();

	if (overAnother && _drawerSounds)
		g_gui.playUiSound(GuiManager::kUiSoundDrawerOpen);
}

void Dialog::close() {
	_visible = false;

	if (_mouseWidget) {
		_mouseWidget->handleMouseLeft(0);
		_mouseWidget = nullptr;
	}
	releaseFocus();
	g_gui.closeTopDialog();

	// Back to the dialog underneath; nothing when the last one closes
	if (g_gui.isActive() && _drawerSounds)
		g_gui.playUiSound(GuiManager::kUiSoundDrawerClose);
}

void Dialog::reflowLayout() {
	// The screen has changed. That means the screen visual may also have
	// changed, so any cached image may be invalid. The subsequent redraw
	// should be treated as the very first draw.

	if (!_name.empty()) {
		g_gui.xmlEval()->reflowDialogLayout(_name, _firstWidget);
	}

	GuiObject::reflowLayout();

	Widget *w = _firstWidget;
	while (w) {
		w->reflowLayout();
		w = w->_next;
	}
}

void Dialog::lostFocus() {
	if (_dragWidget) {
		if (_dragHookWidget) {
			// We can't eat a cancelDrag
			_dragHookWidget->handleDragHook(_dragWidget, kDragHookStateCancel, 0, 0, 0);
			_dragHookWidget = nullptr;
		}
		_dragWidget->cancelDrag();
		_dragWidget = nullptr;
	}

	if (_tickleWidget) {
		_tickleWidget->cancelTickle();
		_tickleWidget = nullptr;
	}
}

void Dialog::setFocusWidget(Widget *widget, bool fromNavigation) {
	// Remember which widget had the focus, as releaseFocus() clears it and we
	// want to know afterwards whether the focus actually moved.
	Widget *previousWidget = _focusedWidget;

	// The focus will change. Tell the old focused widget (if any)
	// that it lost the focus.
	releaseFocus();

	// Tell the new focused widget (if any) that it just gained the focus.
	if (widget) {
		widget->_focusFromNavigation = fromNavigation;
		widget->receivedFocus();
	}

	// Announce the newly focused widget, so that moving the focus by keyboard
	// is audible. Only do so once the dialog is on screen, to avoid speaking
	// while it is still being built.
	if (widget && widget != previousWidget && isVisible())
		widget->readDescription();

	_focusedWidget = widget;
}

void Dialog::setDefaultFocusedWidget() {
	Widget *w = _firstWidget;
	// Search for the first objects that wantsFocus() (if any) and give it the focus
	while (w && !w->wantsFocus()) {
		w = w->_next;
	}

	// Where the arrow keys are the main way to use the GUI, as with a TV
	// remote, a dialog with nothing a click would focus opens with a control
	// focused, so that it shows where the arrows start. The focus counts as
	// the arrows', so that an edit field doesn't open the virtual keyboard.
	bool dpadFocus = false;
	if (Common::parseBool(ConfMan.get("gui_dpad_focus"), dpadFocus) && dpadFocus) {
		if (!w)
			w = findDefaultNavigationWidget();
		setFocusWidget(w, true);
		return;
	}

	setFocusWidget(w);
}

void Dialog::releaseFocus() {
	if (_focusedWidget) {
		_focusedWidget->lostFocus();
		_focusedWidget = nullptr;
	}
}

void Dialog::collectNavigationTargets(Widget *first, Common::Array<Widget *> &targets) {
	for (Widget *w = first; w; w = w->_next) {
		if (!w->isVisible() || w->getWidth() == 0 || w->getHeight() == 0)
			continue;

		// Containers needn't be enabled themselves (an options container
		// never is), so only the controls' own state counts
		if (w->wantsNavigationFocus() && w->isEnabled())
			targets.push_back(w);
		if (w->hasNavigationChildren())
			collectNavigationTargets(w->_firstWidget, targets);
	}
}

Widget *Dialog::findDefaultNavigationWidget() {
	Common::Array<Widget *> targets;
	collectNavigationTargets(_firstWidget, targets);

	// The button Return presses, as in a message box
	for (Widget *w : targets) {
		if (w->getType() == kButtonWidget && ((ButtonWidget *)w)->_hotkey == Common::ASCII_RETURN)
			return w;
	}

	// Otherwise the first control in reading order
	Widget *best = nullptr;
	Common::Rect bestRect;
	for (Widget *w : targets) {
		const Common::Rect r = w->getNavigationTargetRect();
		if (!best || r.top < bestRect.top || (r.top == bestRect.top && r.left < bestRect.left)) {
			best = w;
			bestRect = r;
		}
	}
	return best;
}

namespace {

/**
 * A rectangle seen along a focus direction: the "along" axis points the way
 * the focus moves, and the "across" axis is perpendicular to it. Flipping
 * the axes this way lets one rule serve all four directions.
 */
struct NavigationSpan {
	int alongStart, alongEnd;
	int acrossStart, acrossEnd;

	NavigationSpan(const Common::Rect &r, Dialog::FocusDirection direction) {
		switch (direction) {
		case Dialog::kFocusRight:
			alongStart = r.left; alongEnd = r.right;
			acrossStart = r.top; acrossEnd = r.bottom;
			break;
		case Dialog::kFocusLeft:
			alongStart = -r.right; alongEnd = -r.left;
			acrossStart = r.top; acrossEnd = r.bottom;
			break;
		case Dialog::kFocusDown:
			alongStart = r.top; alongEnd = r.bottom;
			acrossStart = r.left; acrossEnd = r.right;
			break;
		case Dialog::kFocusUp:
		default:
			alongStart = -r.bottom; alongEnd = -r.top;
			acrossStart = r.left; acrossEnd = r.right;
			break;
		}
	}

	// Twice the centre, which keeps the arithmetic in integers
	int alongCentre2() const { return alongStart + alongEnd; }
	int acrossCentre2() const { return acrossStart + acrossEnd; }
};

/** How a candidate ranks for a press, the lower the better. */
struct NavigationRank {
	int tier;
	int64 score;
	int centreOffset2;
	int major;
	int top, left;

	bool operator<(const NavigationRank &other) const {
		if (tier != other.tier)
			return tier < other.tier;
		if (score != other.score)
			return score < other.score;
		if (centreOffset2 != other.centreOffset2)
			return centreOffset2 < other.centreOffset2;
		if (major != other.major)
			return major < other.major;
		if (top != other.top)
			return top < other.top;
		return left < other.left;
	}
};

/**
 * Rank a candidate for a press in a direction, after the rules of Android's
 * focus search and of directional hotspot navigation, applied to rectangles:
 *
 * - a candidate lies further along the direction than the origin, both its
 *   centre and its far edge;
 * - tier 0 overlaps the origin's span across the direction (its "beam"),
 *   tier 1 lies within 45 degrees of the direction (by centres), tier 2 is
 *   the rest, and a lower tier always wins;
 * - within a tier, the score is major^2 + 4 * minor^2, where major is the gap
 *   between the two along the direction and minor the gap between them
 *   across it (0 in the beam), so that a large widget, such as a list, is as
 *   near as its nearest edge;
 * - ties go to the candidate whose centre is nearest the origin's across the
 *   direction, then the smaller major, then the higher, then the leftmost.
 *
 * @return false if the candidate doesn't lie in that direction.
 */
bool rankNavigationCandidate(const Common::Rect &origin, const Common::Rect &candidate, Dialog::FocusDirection direction, NavigationRank &rank) {
	const NavigationSpan from(origin, direction);
	const NavigationSpan to(candidate, direction);

	if (to.alongCentre2() <= from.alongCentre2() || to.alongEnd <= from.alongEnd)
		return false;

	const int major = MAX(0, to.alongStart - from.alongEnd);
	const int minor = MAX(0, MAX(to.acrossStart - from.acrossEnd, from.acrossStart - to.acrossEnd));
	const int majorCentre2 = to.alongCentre2() - from.alongCentre2();
	// Twice the distance between the centres across the direction
	const int centreOffset2 = ABS(to.acrossCentre2() - from.acrossCentre2());

	if (minor == 0 && to.acrossStart < from.acrossEnd && to.acrossEnd > from.acrossStart)
		rank.tier = 0;
	else if (centreOffset2 <= majorCentre2)
		rank.tier = 1;
	else
		rank.tier = 2;

	rank.score = (int64)major * major + 4 * (int64)minor * minor;
	rank.centreOffset2 = centreOffset2;
	rank.major = major;
	rank.top = candidate.top;
	rank.left = candidate.left;
	return true;
}

} // End of anonymous namespace

bool Dialog::moveFocus(FocusDirection direction) {
	if (!_focusedWidget || !_focusedWidget->isVisible() || !_focusedWidget->isEnabled()) {
		Widget *w = findDefaultNavigationWidget();
		if (!w || w == _focusedWidget)
			return false;
		setFocusWidget(w, true);
		scrollWidgetIntoView(w);
		g_gui.playUiSound(GuiManager::kUiSoundTick);
		return true;
	}

	// The arrow keys move by what the player sees, so in a mirrored layout
	// left and right swap
	if (g_gui.useRTL()) {
		if (direction == kFocusLeft)
			direction = kFocusRight;
		else if (direction == kFocusRight)
			direction = kFocusLeft;
	}

	Common::Array<Widget *> targets;
	collectNavigationTargets(_firstWidget, targets);

	// The arrows first move among the widgets of the innermost group holding
	// the focused one, such as a scroll container (including the widgets
	// scrolled out of view) or a tab, and leave it only from its edge. With
	// nothing that way in the group, they look in the group holding it, and
	// so on out to the whole dialog.
	const Common::Rect origin = _focusedWidget->getNavigationRect();
	Widget *best = nullptr;
	NavigationRank bestRank;
	GuiObject *group = _focusedWidget->_boss;
	while (!best) {
		for (Widget *w : targets) {
			if (w == _focusedWidget || !isInGroup(w, group))
				continue;

			NavigationRank rank;
			if (!rankNavigationCandidate(origin, w->getNavigationTargetRect(), direction, rank))
				continue;
			if (!best || rank < bestRank) {
				best = w;
				bestRank = rank;
			}
		}

		if (!group || group == this)
			break;
		group = ((Widget *)group)->_boss;
	}

	// With no candidate the focus stays: there is no wrap at the edges
	if (!best)
		return false;

	setFocusWidget(best, true);
	scrollWidgetIntoView(best);
	// The same tick as between the grid's tiles
	g_gui.playUiSound(GuiManager::kUiSoundTick);
	return true;
}

bool Dialog::isInGroup(Widget *widget, GuiObject *group) {
	if (group == this)
		return true;
	for (GuiObject *boss = widget->_boss; boss && boss != this; boss = ((Widget *)boss)->_boss) {
		if (boss == group)
			return true;
	}
	return false;
}

void Dialog::scrollWidgetIntoView(Widget *widget) {
	for (GuiObject *boss = widget->_boss; boss && boss != this; boss = ((Widget *)boss)->_boss) {
		Widget *container = (Widget *)boss;
		if (container->getType() == kScrollContainerWidget)
			((ScrollContainerWidget *)container)->scrollWidgetIntoView(widget);
	}
}

void Dialog::markWidgetsAsDirty() {
	Widget *w = _firstWidget;
	while (w) {
		w->markAsDirty();
		w = w->_next;
	}
}

Common::Rect Dialog::getMaxDirtyRect() const {
	int16 x = _x;
	if (g_gui.useRTL()) {
		x = g_system->getOverlayWidth() - _x - _w;
	}
	return g_gui.theme()->getDialogDirtyRect(Common::Rect(x, _y, x + _w, _y + _h), _backgroundType);
}

void Dialog::drawDialog(DrawLayer layerToDraw, bool resetClipping) {

	if (!isVisible())
		return;

	if (resetClipping) {
		g_gui.theme()->disableClipRect();
	}
	g_gui.theme()->_layerToDraw = layerToDraw;
	int16 x = _x;
	if (g_gui.useRTL()) {
		x = g_system->getOverlayWidth() - _x - _w;
	}
	g_gui.theme()->drawDialogBackground(Common::Rect(x, _y, x + _w, _y + _h), _backgroundType);

	markWidgetsAsDirty();

#ifdef LAYOUT_DEBUG_DIALOG
	return;
#endif
	drawWidgets();
}

void Dialog::drawWidgets() {

	if (!isVisible())
		return;

	// Draw all children
	Widget *w = _firstWidget;
	while (w) {
		//if (w->_debugVisible)
		w->draw();
		w = w->_next;
	}
}

void Dialog::handleMouseDown(int x, int y, int button, int clickCount) {
	Widget *w;

	w = findWidget(x, y);

	if (w) {
		_dragWidget = w;

		// Find the next parent willing to hook for drag
		Widget *it = w;
		while (true) {
			if (it->getFlags() & WIDGET_HOOK_DRAG) {
				_dragHookWidget = it;
				break;
			}

			if (it->_boss == this) {
				break;
			}
			it = (Widget *)it->_boss;
		}

		// If the widget hooks itself disable the hook
		// This allows a widget to prevent hooking by its parents
		if (_dragHookWidget == w) {
			_dragHookWidget = nullptr;
		}
	}

	// If the click occurred inside a widget which is not the currently
	// focused one, change the focus to that widget. A widget the arrow keys
	// focused takes it again as a click gives it, which opens an edit
	// field's virtual keyboard.
	if (w && w->wantsFocus() && (w != _focusedWidget || w->_focusFromNavigation)) {
		setFocusWidget(w);
	} else if (_focusedWidget && w != _focusedWidget && !_focusedWidget->wantsFocus()) {
		// A click elsewhere ends a focus that only the arrow keys give, such
		// as a button's, so that it isn't left drawn highlighted
		releaseFocus();
	}

	if (_dragHookWidget) {
		if (_dragHookWidget->handleDragHook(w, kDragHookStateMouseDown,
			x - (_dragHookWidget->getAbsX() - _x),
			y - (_dragHookWidget->getAbsY() - _y),
			button)) {
			// hook widget ate the event and will eat the next ones
			_dragWidget = _dragHookWidget;
			_dragHookWidget = nullptr;
			return;
		}
	}

	if (w)
		w->handleMouseDown(x - (w->getAbsX() - _x), y - (w->getAbsY() - _y), button, clickCount);
}

void Dialog::handleMouseUp(int x, int y, int button, int clickCount) {
	Widget *w;

	if (_dragWidget)
		w = _dragWidget;
	else
		w = findWidget(x, y);

	if (_dragHookWidget) {
		if (_dragHookWidget->handleDragHook(_dragWidget, kDragHookStateMouseUp,
			x - (_dragHookWidget->getAbsX() - _x),
			y - (_dragHookWidget->getAbsY() - _y),
			button)) {
			// hook widget ate the event and no other event will arise
			w = nullptr;
		}
	}

	if (w)
		w->handleMouseUp(x - (w->getAbsX() - _x), y - (w->getAbsY() - _y), button, clickCount);

	if (_dragWidget) {
		_dragWidget = nullptr;
		_dragHookWidget = nullptr;
		// Fake a mouse move to refresh now hovered widget
		handleMouseMoved(x, y, button);
	}
}

void Dialog::handleMouseWheel(int x, int y, int direction) {
	// Guard against recursive call.
	// This can happen as we call handleMouseWheel() on the widget under the mouse,
	// and the default implementation of Widget::handleMouseWheel() is to call it
	// for the widget boss, which can be this dialog.
	if (_handlingMouseWheel)
		return;
	_handlingMouseWheel = true;

	// This may look a bit backwards, but I think it makes more sense for
	// the mouse wheel to primarily affect the widget the mouse is at than
	// the widget that happens to be focused.
	Widget *w = findWidget(x, y);
	if (!w)
		w = _focusedWidget;

	if (w)
		w->handleMouseWheel(x - (w->getAbsX() - _x), y - (w->getAbsY() - _y), direction);

	_handlingMouseWheel = false;
}

void Dialog::handleKeyDown(Common::KeyState state) {
	if (_focusedWidget) {
		if (_focusedWidget->handleKeyDown(state))
			return;
	}

	// The arrow keys the focused widget doesn't use move the focus. With
	// nowhere to go, at an edge, the focus stays and a gentle bonk says so.
	if (!(state.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META | Common::KBD_SHIFT))) {
		bool arrow = true;
		FocusDirection direction = kFocusUp;
		switch (state.keycode) {
		case Common::KEYCODE_UP:
			direction = kFocusUp;
			break;
		case Common::KEYCODE_DOWN:
			direction = kFocusDown;
			break;
		case Common::KEYCODE_LEFT:
			direction = kFocusLeft;
			break;
		case Common::KEYCODE_RIGHT:
			direction = kFocusRight;
			break;
		default:
			arrow = false;
			break;
		}
		if (arrow) {
			if (!moveFocus(direction))
				g_gui.playUiSound(GuiManager::kUiSoundBonk);
			return;
		}
	}

	// Hotkey handling

	// Convert keypad Enter to Return key
	if (state.keycode == Common::KEYCODE_KP_ENTER) {
		state.ascii = Common::ASCII_RETURN;
	}
	if (state.ascii != 0) {
		Widget *w = _firstWidget;
		state.ascii = toupper(state.ascii);
		while (w) {
			if (w->_type == kButtonWidget && state.ascii == toupper(((ButtonWidget *)w)->_hotkey)) {
				// The hotkey for widget w was pressed. We fake a mouse click into the
				// button by invoking the appropriate methods.
				w->handleMouseDown(0, 0, 1, 1);
				w->handleMouseUp(0, 0, 1, 1);
				return;
			}
			w = w->_next;
		}
	}

	// ESC closes all dialogs by default
	if (state.keycode == Common::KEYCODE_ESCAPE) {
		setResult(-1);
		close();
	}

	if (state.keycode == Common::KEYCODE_TAB) {
		// TODO: Maybe add Tab behaviours for all widgets too.
		// searches through widgets on screen for tab widget
		Widget *w = _firstWidget;
		while (w) {
			if (w->_type == kTabWidget)
				if (w->handleKeyDown(state))
					return;

			w = w->_next;
		}
	}
}

void Dialog::handleKeyUp(Common::KeyState state) {
	// Focused widget receives keyup events
	if (_focusedWidget)
		_focusedWidget->handleKeyUp(state);
}

void Dialog::handleMouseMoved(int x, int y, int button) {
	Widget *w;

	// We process mouseEntered/Left events if we don't have any
	// currently active dragged widget or if the currently dragged widget
	// does not want to be informed about the mouse mouse events.
	if (!_dragWidget || !(_dragWidget->getFlags() & WIDGET_TRACK_MOUSE))
		w = findWidget(x, y);
	else
		w = _dragWidget;

	if (_mouseWidget != w) {
		if (_mouseWidget)
			_mouseWidget->handleMouseLeft(button);

		// If we have a widget in drag mode we prevent mouseEntered
		// events from being sent to other widgets.
		if (_dragWidget && w != _dragWidget)
			w = nullptr;

		if (w)
			w->handleMouseEntered(button);
		_mouseWidget = w;
	}

	if (_dragHookWidget) {
		if (_dragHookWidget->handleDragHook(_dragWidget, kDragHookStateMouseMoved,
			x - (_dragHookWidget->getAbsX() - _x),
			y - (_dragHookWidget->getAbsY() - _y),
			button)) {
			// hook widget ate the event and will eat the next ones
			_dragWidget = _dragHookWidget;
			_dragHookWidget = nullptr;
			return;
		}
	}

	// We only sent mouse move events when the widget requests to be informed about them.
	if (w && (w->getFlags() & WIDGET_TRACK_MOUSE))
		w->handleMouseMoved(x - (w->getAbsX() - _x), y - (w->getAbsY() - _y), button);
}

void Dialog::handleTickle() {
	if (_tickleWidget)
		_tickleWidget->handleTickle();

	// Focused widget receives tickle notifications
	if (_focusedWidget &&
	    _focusedWidget != _tickleWidget &&
	    _focusedWidget->getFlags() & WIDGET_WANT_TICKLE)
		_focusedWidget->handleTickle();

	// Drag widget also receives tickle notifications
	if (_dragWidget &&
	    _dragWidget != _tickleWidget &&
	    _dragWidget != _focusedWidget &&
	    _dragWidget->getFlags() & WIDGET_WANT_TICKLE)
		_dragWidget->handleTickle();

}

void Dialog::handleOtherEvent(const Common::Event &evt) {
	if (_focusedWidget)
		_focusedWidget->handleOtherEvent(evt);
}

void Dialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	switch (cmd) {
	case kCloseCmd:
		close();
		break;
	case kCloseWithResultCmd:
		setResult(data);
		close();
		break;
	default:
		break;
	}
}

/*
 * Determine the widget at location (x,y) if any. Assumes the coordinates are
 * in the local coordinate system, i.e. relative to the top left of the dialog.
 */
Widget *Dialog::findWidget(int x, int y) {
	return Widget::findWidgetInChain(_firstWidget, x, y);
}

Widget *Dialog::findWidget(const char *name) {
	return Widget::findWidgetInChain(_firstWidget, name);
}

Widget *Dialog::findWidget(uint32 type) {
	return Widget::findWidgetInChain(_firstWidget, type);
}

void Dialog::removeWidget(Widget *del) {
	if (del == _mouseWidget || del->containsWidget(_mouseWidget))
		_mouseWidget = nullptr;
	if (del == _focusedWidget || del->containsWidget(_focusedWidget))
		_focusedWidget = nullptr;
	if (del == _dragWidget || del->containsWidget(_dragWidget)) {
		_dragWidget = nullptr;
		// As _dragHookWidget is a parent of _dragWidget we don't need a specific check
		_dragHookWidget = nullptr;
	}

	GuiObject::removeWidget(del);
}

void Dialog::registerTickleWidget(Widget *widget) {
	if (_tickleWidget && _tickleWidget != widget) {
		_tickleWidget->cancelTickle();
	}
	_tickleWidget = widget;
}

void Dialog::unregisterTickleWidget(Widget *widget) {
	if (_tickleWidget == widget) {
		_tickleWidget = nullptr;
	}
}

} // End of namespace GUI
