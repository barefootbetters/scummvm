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

#include "backends/keymapper/action.h"
#include "backends/keymapper/keymap.h"
#include "backends/keymapper/standard-actions.h"

#include "common/config-manager.h"
#include "common/translation.h"
#include "common/util.h"

#include "terraglyph/detection.h"
#include "terraglyph/metaengine.h"
#include "terraglyph/terraglyph.h"

const char *TerraglyphMetaEngine::getName() const {
	return "terraglyph";
}

Common::Error TerraglyphMetaEngine::createInstance(OSystem *syst, Engine **engine, const Terraglyph::TerraglyphGameDescription *desc) const {
	*engine = new Terraglyph::TerraglyphEngine(syst, desc);
	return Common::kNoError;
}

bool TerraglyphMetaEngine::hasFeature(MetaEngineFeature f) const {
	// Saves hold the player profile (engines/terraglyph/profile.cpp), in the
	// extended format with thumbnails, named <target>.NNN as the engine
	// writes them (Engine::getSaveStateName); without kSimpleSavesNames the
	// list would look for <target>.sNN and find none.
	return f == kSupportsListSaves || f == kSupportsDeleteSave || f == kSupportsLoadingDuringStartup ||
	       f == kSavesSupportMetaInfo || f == kSavesSupportThumbnail || f == kSavesSupportCreationDate ||
	       f == kSavesSupportPlayTime || f == kSavesUseExtendedFormat || f == kSimpleSavesNames;
}

namespace Terraglyph {

const char *const kMagnetOkKeymap = "terraglyph-magnet-ok";
const char *const kMagnetDirKeymap = "terraglyph-magnet-dir";

bool isHotspotAssistOn(const char *target) {
	// Gen 1 by its game id: the detection table (detection_tables.h) belongs
	// to the detection plugin, not the engine, so its kGen1 games are named
	// here. Gen 2 and 3 have no Magnet (WP-162).
	const Common::String gameId = ConfMan.get("gameid", target);
	if (gameId != "showdown" && gameId != "phantomknight")
		return false;
	// ConfMan.getBool() is an error on a value that isn't a bool; here that's
	// off, as the TV backend reads the key (scummvm#157).
	bool on = false;
	return ConfMan.hasKey("hotspot_assist", target) && Common::parseBool(ConfMan.get("hotspot_assist", target), on) && on;
}

} // End of namespace Terraglyph

Common::KeymapArray TerraglyphMetaEngine::initKeymaps(const char *target) const {
	using namespace Common;

	const bool magnet = Terraglyph::isHotspotAssistOn(target);

	// The default game keymap's actions, but for two changes. It has no
	// up, down, left or right: the default binds the D-pad to keypad keys
	// the engine never reads, and a game keymap that binds the D-pad keeps
	// it from the backend's virtual mouse, so on a TV remote the pointer
	// couldn't move in a game. And left click is also on the D-pad's
	// centre, a remote's OK button. With Hotspot Assist on, OK and JOY_A are
	// Magnet's OK instead, each in one keymap only (two enabled game keymaps
	// that bind an input both fire), and left click takes JOY_X, so a gamepad
	// can still hold the button and steer with the stick.
	Keymap *keymap = new Keymap(Keymap::kKeymapTypeGame, "terraglyph-default", _("Default game keymappings"));
	keymap->setPartialMatchAllowed(false);

	Action *act;

	act = new Action(kStandardActionLeftClick, _("Left click"));
	act->setLeftClickEvent();
	act->addDefaultInputMapping("MOUSE_LEFT");
	if (magnet) {
		act->addDefaultInputMapping("JOY_X");
	} else {
		act->addDefaultInputMapping("JOY_A");
		act->addDefaultInputMapping("JOY_CENTER");
	}
	keymap->addAction(act);

	act = new Action(kStandardActionMiddleClick, _("Middle click"));
	act->setMiddleClickEvent();
	act->addDefaultInputMapping("MOUSE_MIDDLE");
	keymap->addAction(act);

	act = new Action(kStandardActionRightClick, _("Right click"));
	act->setRightClickEvent();
	act->addDefaultInputMapping("MOUSE_RIGHT");
	act->addDefaultInputMapping("JOY_B");
	keymap->addAction(act);

	act = new Action(kStandardActionPause, _("Pause"));
	act->setKeyEvent(KeyState(KEYCODE_SPACE, ' '));
	act->addDefaultInputMapping("SPACE");
	act->allowKbdRepeats();
	keymap->addAction(act);

	act = new Action(kStandardActionOpenMainMenu, _("Game menu"));
	act->setKeyEvent(KeyState(KEYCODE_F5, ASCII_F5));
	act->addDefaultInputMapping("F5");
	act->addDefaultInputMapping("JOY_LEFT_SHOULDER");
	act->allowKbdRepeats();
	keymap->addAction(act);

	act = new Action(kStandardActionSkip, _("Skip"));
	act->setKeyEvent(KeyState(KEYCODE_ESCAPE, ASCII_ESCAPE));
	act->addDefaultInputMapping("ESCAPE");
	act->addDefaultInputMapping("JOY_Y");
	act->allowKbdRepeats();
	keymap->addAction(act);

	act = new Action("SKLI", _("Skip line"));
	act->setKeyEvent(KeyState(KEYCODE_PERIOD, '.'));
	act->addDefaultInputMapping("PERIOD");
	if (!magnet)
		act->addDefaultInputMapping("JOY_X");
	act->allowKbdRepeats();
	keymap->addAction(act);

	act = new Action("PIND", _("Predictive input dialog"));
	act->setEvent(EVENT_PREDICTIVE_DIALOG);
	act->allowKbdRepeats();
	keymap->addAction(act);

	act = new Action("RETURN", _("Confirm"));
	act->setKeyEvent(KeyState(KEYCODE_RETURN, ASCII_RETURN));
	act->addDefaultInputMapping("RETURN");
	act->allowKbdRepeats();
	keymap->addAction(act);

	// ScummVM's show-all display of the targets (its plan's 6.5), with
	// Hotspot Assist on or off, as other engines add it.
	if (hotspotsEnabled(target))
		keymap->addAction(createHotspotAction());

	if (!magnet)
		return Keymap::arrayOf(keymap);

	// OK, always on: in cursor mode it still clicks at the pointer, which the
	// Virtual Mouse can't. Keypad Enter on Windows, since Sign In reads
	// every ASCII key and Enter starts play.
	Keymap *ok = new Keymap(Keymap::kKeymapTypeGame, Terraglyph::kMagnetOkKeymap, _("Hotspot Assist: OK"));
	ok->setPartialMatchAllowed(false);
	act = new Action("MAGNET_OK", _("Click; hold to switch to the free pointer"));
	act->setCustomEngineActionEvent(Terraglyph::kMagnetActionOk);
	act->addDefaultInputMapping("JOY_CENTER");
	act->addDefaultInputMapping("JOY_A");
	act->addDefaultInputMapping("KP_ENTER");
	ok->addAction(act);

	// The directions, enabled in Magnet mode only: disabled, the D-pad falls
	// through to the Virtual Mouse.
	Keymap *dir = new Keymap(Keymap::kKeymapTypeGame, Terraglyph::kMagnetDirKeymap, _("Hotspot Assist: directions"));
	dir->setPartialMatchAllowed(false);
	static const struct {
		const char *id;
		const char *label;
		int action;
		const char *inputs[3];
	} kDirections[] = {
		{ "MAGNET_UP", _s("Next object up"), Terraglyph::kMagnetActionUp, { "JOY_UP", "JOY_HAT_Y-", "UP" } },
		{ "MAGNET_DOWN", _s("Next object down"), Terraglyph::kMagnetActionDown, { "JOY_DOWN", "JOY_HAT_Y+", "DOWN" } },
		{ "MAGNET_LEFT", _s("Next object left"), Terraglyph::kMagnetActionLeft, { "JOY_LEFT", "JOY_HAT_X-", "LEFT" } },
		{ "MAGNET_RIGHT", _s("Next object right"), Terraglyph::kMagnetActionRight, { "JOY_RIGHT", "JOY_HAT_X+", "RIGHT" } }
	};
	for (uint i = 0; i < ARRAYSIZE(kDirections); i++) {
		act = new Action(kDirections[i].id, _(kDirections[i].label));
		act->setCustomEngineActionEvent(kDirections[i].action);
		for (uint k = 0; k < ARRAYSIZE(kDirections[i].inputs); k++)
			act->addDefaultInputMapping(kDirections[i].inputs[k]);
		dir->addAction(act);
	}

	KeymapArray keymaps;
	keymaps.push_back(keymap);
	keymaps.push_back(ok);
	keymaps.push_back(dir);
	return keymaps;
}

#if PLUGIN_ENABLED_DYNAMIC(TERRAGLYPH)
REGISTER_PLUGIN_DYNAMIC(TERRAGLYPH, PLUGIN_TYPE_ENGINE, TerraglyphMetaEngine);
#else
REGISTER_PLUGIN_STATIC(TERRAGLYPH, PLUGIN_TYPE_ENGINE, TerraglyphMetaEngine);
#endif
