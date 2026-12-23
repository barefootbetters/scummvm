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

// Hotspot Magnet's TerraGlyph input (WP-162; its plan's 4.2 C-E, 4.5, 6.1,
// 6.2): the keymaps' Magnet actions into the input adapter, and what it asks
// for back. A press moves the cursor to the next target that way, a short OK
// clicks under the cursor as a real press and release would, and a long OK
// switches to the free pointer and back. No selection is kept: the target
// under the cursor is where a press starts and what OK clicks (packet 7
// keeps one).

#include "backends/keymapper/keymap.h"
#include "backends/keymapper/keymapper.h"

#include "common/debug.h"
#include "common/events.h"
#include "common/system.h"

#include "terraglyph/detection.h"
#include "terraglyph/graphics/room.h"
#include "terraglyph/hotspot_magnet/navigation.h"
#include "terraglyph/metaengine.h"
#include "terraglyph/rooms/class.h"
#include "terraglyph/rooms/script.h"
#include "terraglyph/terraglyph.h"

namespace Terraglyph {

namespace {

const char *const kActionNames[HotspotMagnet::kActCount] = { "up", "down", "left", "right", "ok" };

const char *modeName(HotspotMagnet::Mode mode) {
	return mode == HotspotMagnet::kModeMagnet ? "Magnet" : "cursor";
}

} // End of anonymous namespace

bool TerraglyphEngine::magnetAction(HotspotMagnet::Action action, bool start) {
	if (!_magnetOn || action < 0 || action >= HotspotMagnet::kActCount)
		return false;
	const uint32 now = _system->getMillis();
	const bool okHeld = _magnetInput.isOkHeld();
	const HotspotMagnet::Result r = start ? _magnetInput.actionStart(action, now) : _magnetInput.actionEnd(action, now);
	// Every press the adapter ignores is logged, for the TV's counts (6.3).
	if (action == HotspotMagnet::kActOk) {
		if (start && okHeld)
			debugC(1, kDebugInput, "magnet ok start at %u ms ignored: held", now);
		else if (start)
			debugC(1, kDebugInput, "magnet ok start at %u ms", now);
		else if (!okHeld)
			debugC(1, kDebugInput, "magnet ok end at %u ms ignored: no start", now);
		else
			debugC(1, kDebugInput, "magnet ok end at %u ms", now);
	} else if (start && r.kind == HotspotMagnet::Result::kNone) {
		debugC(1, kDebugInput, "magnet %s start at %u ms ignored: held, or within %u ms of its end", kActionNames[action], now,
		       HotspotMagnet::InputAdapter::kDebounceMillis);
	} else if (start) {
		debugC(1, kDebugInput, "magnet %s start at %u ms", kActionNames[action], now);
	}
	return applyMagnetResult(r);
}

bool TerraglyphEngine::applyMagnetResult(const HotspotMagnet::Result &result) {
	switch (result.kind) {
	case HotspotMagnet::Result::kNavigate:
		// In cursor mode the directions' keymap is off; only a verb gets here.
		if (_magnetInput.getMode() != HotspotMagnet::kModeMagnet) {
			debugC(1, kDebugInput, "magnet %s in cursor mode: nothing", kActionNames[result.dir]);
			return false;
		}
		return magnetNavigate(result.dir, result.repeat);
	case HotspotMagnet::Result::kActivate:
		return magnetOk();
	case HotspotMagnet::Result::kEnterCursor:
		setMagnetMode(HotspotMagnet::kModeCursor, "a long OK");
		return false;
	case HotspotMagnet::Result::kEnterMagnet:
		setMagnetMode(HotspotMagnet::kModeMagnet, "a long OK");
		return false;
	default:
		return false;
	}
}

bool TerraglyphEngine::magnetNavigate(HotspotMagnet::Direction dir, bool repeat) {
	// The list now (H8), and where the press starts: the target under the
	// cursor, or the cursor (5.5).
	Common::Array<Graphics::HotspotInfo> targets;
	Common::Array<MagnetTarget> ids;
	listTargets(targets, ids);
	if (targets.empty()) {
		debugC(1, kDebugInput, "magnet %s: no target", kActionNames[dir]);
		return false;
	}
	bool dropped = false;
	const int current = magnetCurrent(targets, ids, nullptr, _mousePos, _magnetWarp, dropped);
	const int next = HotspotMagnet::navigate(targets, current, _mousePos, dir, repeat);
	if (next < 0)
		return false;
	const Common::String from = current >= 0 ? targets[current].name.encode() : Common::String::format("the cursor at %d,%d", _mousePos.x, _mousePos.y);
	debugC(1, kDebugInput, "magnet %s from %s to %s at %d,%d%s", kActionNames[dir], from.c_str(), targets[next].name.encode().c_str(),
	       targets[next].position.x, targets[next].position.y, next == current ? " (stays)" : "");
	moveCursorTo(targets[next].position);
	return true;
}

bool TerraglyphEngine::magnetOk() {
	if (_magnetInput.getMode() == HotspotMagnet::kModeCursor) {
		debugC(1, kDebugInput, "magnet ok in cursor mode: click at %d,%d", _mousePos.x, _mousePos.y);
		return magnetClick(_mousePos);
	}
	// The target under the cursor, by the hit test that hover is, so one that
	// vanished can't be clicked (H8, H17).
	Common::Array<Graphics::HotspotInfo> targets;
	Common::Array<MagnetTarget> ids;
	listTargets(targets, ids);
	bool dropped = false;
	const int current = magnetCurrent(targets, ids, nullptr, _mousePos, _magnetWarp, dropped);
	if (current >= 0) {
		debugC(1, kDebugInput, "magnet ok on %s: click at %d,%d", targets[current].name.encode().c_str(), _mousePos.x, _mousePos.y);
		return magnetClick(_mousePos);
	}
	// With none: a busy class takes the click as its skip, and the corral
	// takes a press anywhere (6.1, H11).
	if (_roomClass && (_roomClass->isBusy() || _roomClass->clicksWithoutTarget())) {
		debugC(1, kDebugInput, "magnet ok with no target: click at %d,%d (%s)", _mousePos.x, _mousePos.y,
		       _roomClass->isBusy() ? "a skip" : "the room clicks without one");
		return magnetClick(_mousePos);
	}
	debugC(1, kDebugInput, "magnet ok with no target at %d,%d: nothing", _mousePos.x, _mousePos.y);
	return false;
}

void TerraglyphEngine::setMagnetMode(HotspotMagnet::Mode mode, const char *why) {
	_magnetInput.setMode(mode);
	// Off in cursor mode, so the D-pad falls through to the Virtual Mouse;
	// OK's keymap stays on (6.2).
	Common::Keymapper *keymapper = _system->getEventManager()->getKeymapper();
	Common::Keymap *dir = keymapper ? keymapper->getKeymap(kMagnetDirKeymap) : nullptr;
	if (dir)
		dir->setEnabled(mode == HotspotMagnet::kModeMagnet);
	debugC(1, kDebugInput, "magnet mode %s (%s)%s", modeName(mode), why, dir ? "" : ", no direction keymap");
}

void TerraglyphEngine::moveCursorTo(const Common::Point &p) {
	if (_magnetReleaseTicks >= 0)
		releaseMagnetClick();
	// Warp first: it purges queued mouse events. Android's warp makes no
	// event, so the pushed one moves the game's cursor, its hover and
	// rollover, and the event manager's position, which the Virtual Mouse
	// starts from (4.5).
	_system->warpMouse(p.x, p.y);
	Common::Event m;
	m.type = Common::EVENT_MOUSEMOVE;
	m.mouse = p;
	_system->getEventManager()->pushEvent(m);
	_magnetWarp = p;
}

bool TerraglyphEngine::magnetClick(const Common::Point &p) {
	if (_magnetReleaseTicks >= 0)
		releaseMagnetClick();
	// The release is pending before the press goes in, so a reset the click
	// itself causes (a room entered at once) makes it (H9).
	_magnetReleaseTicks = 1;
	_magnetReleaseAt = p;
	_mouseDown = true;
	return handleMouse(true, p);
}

bool TerraglyphEngine::releaseMagnetClick() {
	if (_magnetReleaseTicks < 0)
		return false;
	_magnetReleaseTicks = -1;
	_mouseDown = false;
	debugC(1, kDebugInput, "magnet release at %d,%d", _magnetReleaseAt.x, _magnetReleaseAt.y);
	return handleRelease(_magnetReleaseAt);
}

bool TerraglyphEngine::tickMagnet() {
	if (!_magnetOn)
		return false;
	bool changed = applyMagnetResult(_magnetInput.tick(_system->getMillis()));
	// The release once a tick has run with the button down (H9).
	if (_magnetReleaseTicks > 0 && --_magnetReleaseTicks == 0)
		changed = releaseMagnetClick() || changed;
	return changed;
}

void TerraglyphEngine::resetMagnetInput(const char *why) {
	if (!_magnetOn)
		return;
	const bool held = _magnetInput.isOkHeld();
	const bool pending = _magnetReleaseTicks >= 0;
	_magnetInput.reset();
	releaseMagnetClick();
	if (held || pending)
		debugC(1, kDebugInput, "magnet reset (%s):%s%s", why, held ? " OK's hold ended" : "", pending ? " the release made" : "");
}

void TerraglyphEngine::pauseEngineIntern(bool pause) {
	Engine::pauseEngineIntern(pause);
	if (!_magnetOn)
		return;
	// A release that comes while the main menu or a dialog is up reaches the
	// GUI, never the game (6.2): the hold ends now, and once back every
	// button counts as up.
	if (pause)
		resetMagnetInput("a pause");
	else
		_magnetInput.releaseAll();
}

bool TerraglyphEngine::runMagnetVerb(const Common::String &step, bool &known) {
	char verb[16] = { 0 }, word[16] = { 0 };
	int ms = 0;
	known = false;
	if (sscanf(step.c_str(), "%15s", verb) != 1)
		return false;
	const bool nav = !strcmp(verb, "nav"), ok = !strcmp(verb, "ok"), okhold = !strcmp(verb, "okhold");
	const bool okend = !strcmp(verb, "okend"), show = !strcmp(verb, "magnet");
	if (!nav && !ok && !okhold && !okend && !show)
		return false;
	known = true;
	if (!_magnetOn) {
		debugC(1, kDebugInput, "test %s: Hotspot Assist is off", verb);
		return false;
	}
	// The verbs call the adapter itself: a pushed hardware event is never
	// mapped by the Keymapper (12.7, E44).
	if (nav) {
		if (sscanf(step.c_str(), "%*s %15s", word) != 1)
			return false;
		for (int a = HotspotMagnet::kActUp; a <= HotspotMagnet::kActRight; a++) {
			if (!strcmp(word, kActionNames[a])) {
				magnetAction((HotspotMagnet::Action)a, true);
				magnetAction((HotspotMagnet::Action)a, false);
				return true;
			}
		}
		return false;
	}
	if (ok) {
		magnetAction(HotspotMagnet::kActOk, true);
		magnetAction(HotspotMagnet::kActOk, false);
		return true;
	}
	if (okhold) {
		// OK down now, and up after the time given, the game ticking between.
		if (sscanf(step.c_str(), "%*s %d", &ms) != 1 || ms < 0)
			return false;
		magnetAction(HotspotMagnet::kActOk, true);
		_testSteps.insert_at(_testStep, "okend");
		_testNext = _system->getMillis() + ms;
		return true;
	}
	if (okend) {
		magnetAction(HotspotMagnet::kActOk, false);
		return true;
	}
	Common::Array<Graphics::HotspotInfo> targets;
	Common::Array<MagnetTarget> ids;
	listTargets(targets, ids);
	bool dropped = false;
	const int current = magnetCurrent(targets, ids, nullptr, _mousePos, _magnetWarp, dropped);
	debugC(1, kDebugInput, "magnet: %s mode, cursor %d,%d on %s, last moved to %d,%d, %u targets, release %s", modeName(_magnetInput.getMode()),
	       _mousePos.x, _mousePos.y, current >= 0 ? targets[current].name.encode().c_str() : "-", _magnetWarp.x, _magnetWarp.y,
	       targets.size(), _magnetReleaseTicks >= 0 ? "pending" : "none");
	return true;
}

} // End of namespace Terraglyph
