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

#include "common/translation.h"

#include "terraglyph/metaengine.h"
#include "terraglyph/detection.h"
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

Common::KeymapArray TerraglyphMetaEngine::initKeymaps(const char *target) const {
	using namespace Common;

	// The default game keymap's actions, but for two changes. It has no
	// up, down, left or right: the default binds the D-pad to keypad keys
	// the engine never reads, and a game keymap that binds the D-pad keeps
	// it from the backend's virtual mouse, so on a TV remote the pointer
	// couldn't move in a game. And left click is also on the D-pad's
	// centre, a remote's OK button.
	Keymap *keymap = new Keymap(Keymap::kKeymapTypeGame, "terraglyph-default", _("Default game keymappings"));
	keymap->setPartialMatchAllowed(false);

	Action *act;

	act = new Action(kStandardActionLeftClick, _("Left click"));
	act->setLeftClickEvent();
	act->addDefaultInputMapping("MOUSE_LEFT");
	act->addDefaultInputMapping("JOY_A");
	act->addDefaultInputMapping("JOY_CENTER");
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

	return Keymap::arrayOf(keymap);
}

#if PLUGIN_ENABLED_DYNAMIC(TERRAGLYPH)
REGISTER_PLUGIN_DYNAMIC(TERRAGLYPH, PLUGIN_TYPE_ENGINE, TerraglyphMetaEngine);
#else
REGISTER_PLUGIN_STATIC(TERRAGLYPH, PLUGIN_TYPE_ENGINE, TerraglyphMetaEngine);
#endif
