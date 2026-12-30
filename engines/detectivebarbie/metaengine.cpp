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
#include "engines/advancedDetector.h"
#include "detectivebarbie/detectivebarbie.h"

class DetectiveBarbieMetaEngine : public AdvancedMetaEngine<ADGameDescription> {
public:
	const char *getName() const override {
		return "detectivebarbie";
	}

	Common::Error createInstance(OSystem *syst, Engine **engine, const ADGameDescription *desc) const override {
		*engine = new DetectiveBarbie::DetectiveBarbieEngine(syst, desc);
		return Common::kNoError;
	}

	bool hasFeature(MetaEngineFeature f) const override {
		return checkExtendedSaves(f) || f == kSupportsLoadingDuringStartup;
	}

	Common::KeymapArray initKeymaps(const char *target) const override {
		Common::Keymap *keymap = new Common::Keymap(Common::Keymap::kKeymapTypeGame, "detectivebarbie", "Detective Barbie");
		Common::Action *act = new Common::Action(Common::kStandardActionLeftClick, _("Left click"));
		act->setLeftClickEvent();
		act->addDefaultInputMapping("MOUSE_LEFT");
		act->addDefaultInputMapping("JOY_A");
		act->addDefaultInputMapping("JOY_CENTER"); // A TV remote's OK
		keymap->addAction(act);

		act = new Common::Action(Common::kStandardActionRightClick, _("Leave practice"));
		act->setRightClickEvent();
		act->addDefaultInputMapping("MOUSE_RIGHT");
		act->addDefaultInputMapping("JOY_B");
		act->addDefaultInputMapping("AC_BACK"); // A TV remote's BACK
		keymap->addAction(act);
		return Common::Keymap::arrayOf(keymap);
	}

	void getSavegameThumbnail(Graphics::Surface &thumb) override {
		((DetectiveBarbie::DetectiveBarbieEngine *)g_engine)->makeThumbnail(thumb);
	}
};

#if PLUGIN_ENABLED_DYNAMIC(DETECTIVEBARBIE)
REGISTER_PLUGIN_DYNAMIC(DETECTIVEBARBIE, PLUGIN_TYPE_ENGINE, DetectiveBarbieMetaEngine);
#else
REGISTER_PLUGIN_STATIC(DETECTIVEBARBIE, PLUGIN_TYPE_ENGINE, DetectiveBarbieMetaEngine);
#endif
