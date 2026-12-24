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

#include "gui/share_idea.h"

#include "common/config-manager.h"
#include "common/events.h"
#include "common/formats/json.h"
#include "common/fs.h"
#include "common/memstream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/translation.h"

#include "graphics/paletteman.h"

#include "gui/gui-manager.h"
#include "gui/message.h"
#include "gui/ThemeEval.h"
#include "gui/widget.h"

#include "image/png.h"

namespace GUI {

namespace {

enum {
	kChoiceCmd = 'IDE0',
	kCancelCmd = 'IDCN'
};

/** The choices, as the ones who read the ideas know them */
const char *const kKinds[] = { "stuck", "tip", "cool" };

const uint kThanksTime = 2500;

Common::ScopedPtr<IdeaKeeper> s_keeper;

#ifndef RELEASE_BUILD
/** Stands in for a server in a test: writes each idea to a folder. */
class TestIdeaKeeper : public IdeaKeeper {
public:
	bool isReady() const override { return ConfMan.hasKey("share_idea_folder"); }

	bool keep(const Common::String &json, const byte *png, uint32 size) override {
		const Common::FSNode folder(ConfMan.getPath("share_idea_folder"));
		uint number = 1;
		while (folder.getChild(Common::String::format("%u.json", number)).exists())
			number++;
		return write(folder.getChild(Common::String::format("%u.png", number)), png, size) &&
			write(folder.getChild(Common::String::format("%u.json", number)), (const byte *)json.c_str(), json.size());
	}

private:
	static bool write(const Common::FSNode &node, const byte *data, uint32 size) {
		if (!data)
			return true;
		Common::ScopedPtr<Common::SeekableWriteStream> stream(node.createWriteStream());
		return stream && stream->write(data, size) == size && stream->flush();
	}
};
#endif

IdeaKeeper *getKeeper() {
#ifndef RELEASE_BUILD
	if (!s_keeper)
		s_keeper.reset(new TestIdeaKeeper());
#endif
	return s_keeper.get();
}

} // End of anonymous namespace

void setIdeaKeeper(IdeaKeeper *keeper) {
	s_keeper.reset(keeper);
}

bool canShareIdea() {
	return getKeeper() && getKeeper()->isReady();
}

ShareIdeaDialog::ShareIdeaDialog(const Common::Point &pointer)
	: Dialog(0, 0, 1, 1), _pointer(pointer), _palette() {
	takePicture();

	_title = new StaticTextWidget(this, 0, 0, 0, 0, _("What would you like to share?"), Graphics::kTextAlignCenter);
	_preview = _picture.getPixels() ? new GraphicsWidget(this, 0, 0, 0, 0) : nullptr;

	const Common::U32String labels[kChoices] = { _("I'm stuck"), _("I know a tip"), _("I found something cool") };
	for (uint i = 0; i < kChoices; i++)
		_choices[i] = new ButtonWidget(this, 0, 0, 0, 0, labels[i], Common::U32String(), kChoiceCmd + i);
	_cancel = new ButtonWidget(this, 0, 0, 0, 0, _("Never mind"), Common::U32String(), kCancelCmd);
}

ShareIdeaDialog::~ShareIdeaDialog() {
	_picture.free();
}

Common::Point ShareIdeaDialog::findPointer() {
	// Not only when CursorMan shows one: some games draw a pointer themselves
	return g_system->getEventManager()->getMousePos();
}

void ShareIdeaDialog::takePicture() {
	// The menu is drawn on the overlay, so this is the game without it
	Graphics::Surface *screen = g_system->lockScreen();
	if (!screen)
		return;

	if (screen->getPixels() && screen->w > 0 && screen->h > 0) {
		_picture.copyFrom(*screen);
		_screenSize = Common::Point(screen->w, screen->h);
		if (_picture.format.isCLUT8())
			g_system->getPaletteManager()->grabPalette(_palette, 0, 256);
	}
	g_system->unlockScreen();
}

void ShareIdeaDialog::reflowLayout() {
	int16 screenW, screenH;
	const Common::Rect safeArea = g_system->getSafeOverlayArea(&screenW, &screenH);

	const int lineHeight = g_gui.xmlEval()->getVar("Globals.Line.Height", 0);
	const int buttonHeight = g_gui.xmlEval()->getVar("Globals.Button.Height", 0);
	const int gap = lineHeight / 2;

	int buttonWidth = MAX<int>(g_gui.xmlEval()->getVar("Globals.Button.Width", 0), _title->getLabel().empty() ? 0 : g_gui.getStringWidth(_title->getLabel()));
	for (uint i = 0; i < kChoices; i++)
		buttonWidth = MAX<int>(buttonWidth, g_gui.getStringWidth(_choices[i]->getLabel()) + 2 * lineHeight);

	// The picture gets what the rest leaves it
	const int others = lineHeight + (kChoices + 1) * (buttonHeight + gap) + 4 * gap;
	int pictureW = 0, pictureH = 0;
	if (_preview) {
		// Games of these sizes were drawn for pixels taller than they are wide
		const bool tall = _screenSize.x * 5 == _screenSize.y * 8;
		const int shapeW = tall ? 4 : _screenSize.x, shapeH = tall ? 3 : _screenSize.y;
		pictureH = MIN<int>(safeArea.height() - others - 4 * gap, safeArea.height() / 2);
		pictureW = pictureH * shapeW / shapeH;
		const int most = safeArea.width() - 6 * gap;
		if (pictureW > most) {
			pictureW = most;
			pictureH = pictureW * shapeH / shapeW;
		}
		// Too small to tell what it shows
		if (pictureH < 2 * lineHeight)
			pictureW = pictureH = 0;
	}

	_w = MIN<int>(MAX(pictureW, buttonWidth) + 4 * gap, safeArea.width());
	_h = others + (pictureH ? pictureH + gap : 0);
	_x = (screenW - _w) / 2;
	_y = (screenH - _h) / 2;
	safeArea.constrain(_x, _y, _w, _h);

	int y = 2 * gap;
	_title->setPos(gap, y);
	_title->setSize(_w - 2 * gap, lineHeight);
	y += lineHeight + gap;

	if (_preview) {
		_preview->setVisible(pictureH > 0);
		if (pictureH) {
			Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> colored(
				_picture.convertTo(g_gui.theme()->getPixelFormat(), _palette));
			Common::ScopedPtr<Graphics::Surface, Graphics::SurfaceDeleter> scaled(colored->scale(pictureW, pictureH, true));
			_preview->setPos((_w - pictureW) / 2, y);
			_preview->setGfx(scaled.get());
			y += pictureH + gap;
		}
	}

	for (uint i = 0; i <= kChoices; i++) {
		ButtonWidget *button = i < kChoices ? _choices[i] : _cancel;
		button->setPos((_w - buttonWidth) / 2, y);
		button->setSize(buttonWidth, buttonHeight);
		y += buttonHeight + gap;
	}

	Dialog::reflowLayout();
}

bool ShareIdeaDialog::share(uint choice) {
	Common::JSONObject idea;
	idea.setVal("kind", new Common::JSONValue(kKinds[choice]));
	idea.setVal("engine", new Common::JSONValue(ConfMan.get("engineid")));
	idea.setVal("game", new Common::JSONValue(ConfMan.get("gameid")));
	idea.setVal("title", new Common::JSONValue(ConfMan.get("description")));
	idea.setVal("width", new Common::JSONValue((long long int)_screenSize.x));
	idea.setVal("height", new Common::JSONValue((long long int)_screenSize.y));
	idea.setVal("x", new Common::JSONValue((long long int)_pointer.x));
	idea.setVal("y", new Common::JSONValue((long long int)_pointer.y));
	const Common::JSONValue value(idea);

	Common::MemoryWriteStreamDynamic png(DisposeAfterUse::YES);
	const bool pictured = _picture.getPixels() && Image::writePNG(png, _picture, _palette);
	if (_picture.getPixels() && !pictured)
		warning("Share an Idea: the picture couldn't be made, so it's left out");

	return getKeeper() && getKeeper()->keep(value.stringify(), pictured ? png.getData() : nullptr, pictured ? png.size() : 0);
}

void ShareIdeaDialog::handleCommand(CommandSender *sender, uint32 cmd, uint32 data) {
	if (cmd >= kChoiceCmd && cmd < kChoiceCmd + kChoices) {
		if (share(cmd - kChoiceCmd)) {
			TimedMessageDialog(_("Thank you! Your idea is on its way."), kThanksTime).runModal();
			setResult(1);
		} else {
			MessageDialog(_("Your idea couldn't be saved. Please try again later.")).runModal();
		}
		close();
	} else if (cmd == kCancelCmd) {
		close();
	} else {
		Dialog::handleCommand(sender, cmd, data);
	}
}

} // End of namespace GUI
