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

#include "gui/guided_play.h"

#ifndef RELEASE_BUILD

#include "backends/keymapper/keymap.h"
#include "backends/keymapper/keymapper.h"

#include "common/config-manager.h"
#include "common/debug.h"
#include "common/events.h"
#include "common/system.h"

#include "graphics/cursorman.h"
#include "graphics/font.h"
#include "graphics/fontman.h"
#include "graphics/paletteman.h"
#include "graphics/side_panel.h"

namespace GUI {

namespace {

const struct {
	int width, height;
	bool correctAspect;
} kSizes[] = {
	{  320, 200, true  },
	{  320, 200, false },
	{  320, 240, false },
	{  640, 400, true  },
	{  640, 400, false },
	{  640, 480, false },
	{  800, 600, false },
	{ 1024, 768, false },
	{ 1280, 720, false }
};

enum {
	kBlack,
	kDark,
	kLight,
	kWhite,
	kGold,
	kGreen,
	kRed
};

const byte kPalette[] = {
	0, 0, 0,
	40, 40, 60,
	90, 90, 130,
	255, 255, 255,
	215, 196, 129,
	148, 166, 10,
	220, 60, 60
};

/** Where the pointer is put: the corners, then the center. */
Common::Point getSpot(int size, int spot) {
	const int right = kSizes[size].width - 1, bottom = kSizes[size].height - 1;
	switch (spot % 5) {
	case 0:
		return Common::Point((right + 1) / 2, (bottom + 1) / 2);
	case 1:
		return Common::Point(0, 0);
	case 2:
		return Common::Point(right, 0);
	case 3:
		return Common::Point(right, bottom);
	default:
		return Common::Point(0, bottom);
	}
}

void drawPattern(int size, bool open) {
	const int width = kSizes[size].width, height = kSizes[size].height;
	Graphics::ManagedSurface screen(width, height, Graphics::PixelFormat::createFormatCLUT8());

	// Squares, or what looks square with tall pixels
	const float tall = kSizes[size].correctAspect ? (width * 3.0f / 4.0f) / height : 1.0f;
	const int cell = width / 16;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++)
			screen.setPixel(x, y, ((x / cell) + (int)(y * tall) / cell) % 2 ? kDark : kLight);
	}

	// One-pixel stripes show at once when some pixels are wider than others
	for (int y = height * 5 / 8; y < height * 6 / 8; y++) {
		for (int x = width / 8; x < width * 7 / 8; x++)
			screen.setPixel(x, y, x < width / 2 ? (x % 2 ? kWhite : kBlack) : (y % 2 ? kWhite : kBlack));
	}

	// A ring that is round when the shape is right
	const float radius = width * 0.15f, thick = MAX(1.5f, width / 200.0f);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const float dx = x - width / 2.0f, dy = (y - height * 5 / 16.0f) * tall;
			const float distance = sqrtf(dx * dx + dy * dy);
			if (ABS(distance - radius) < thick)
				screen.setPixel(x, y, kGold);
		}
	}

	// The edge, one pixel wide all round
	screen.frameRect(Common::Rect(width, height), kRed);

	const Graphics::Font *font = FontMan.getFontByUsage(width < 640 ? Graphics::FontManager::kConsoleFont : Graphics::FontManager::kBigGUIFont);
	const Common::String name = Common::String::format("%dx%d%s", width, height, kSizes[size].correctAspect ? ", tall pixels" : "");
	const Common::String view = Common::String::format("%d of %d, %s", size + 1, (int)ARRAYSIZE(kSizes), open ? "Guided Play" : "Immersive Play");
	const int line = font->getFontHeight() + 2;
	const Common::Rect plate(width / 2 - width / 4, height * 5 / 16 - line, width / 2 + width / 4, height * 5 / 16 + line);
	screen.fillRect(plate, kBlack);
	font->drawString(&screen, name, plate.left, plate.top + 1, plate.width(), kWhite, Graphics::kTextAlignCenter);
	font->drawString(&screen, view, plate.left, plate.top + line, plate.width(), kGreen, Graphics::kTextAlignCenter);

	g_system->copyRectToScreen(screen.getPixels(), screen.pitch, 0, 0, width, height);
}

void setSize(int size) {
	g_system->beginGFXTransaction();
	g_system->initSize(kSizes[size].width, kSizes[size].height);
	g_system->setFeatureState(OSystem::kFeatureAspectRatioCorrection, kSizes[size].correctAspect);
	g_system->endGFXTransaction();
	g_system->getPaletteManager()->setPalette(kPalette, 0, ARRAYSIZE(kPalette) / 3);
}

/** A cross that marks one pixel, which must sit on the spot it is put on. */
void setCursor() {
	const int size = 15;
	byte cursor[size * size];
	for (int i = 0; i < size * size; i++) {
		const int x = i % size, y = i / size;
		cursor[i] = x == size / 2 || y == size / 2 ? kGreen : 0xff;
	}
	CursorMan.replaceCursor(cursor, size, size, size / 2, size / 2, 0xff);
	CursorMan.showMouse(true);
}

void wait(uint32 milliseconds) {
	const uint32 start = g_system->getMillis(true);
	Common::Event event;
	do {
		while (g_system->getEventManager()->pollEvent(event)) {
		}
		g_system->updateScreen();
		g_system->delayMillis(5);
	} while (g_system->getMillis(true) - start < milliseconds);
}

} // End of anonymous namespace

void runGuidedPreview() {
	Graphics::SidePanelHost *host = Graphics::SidePanelHost::current();
	if (!host || host->getSidePanelRect().isEmpty()) {
		warning("Guided Play preview: this backend has no side panel");
		return;
	}

	GuidedPanel panel((GuideTheme()));
	Common::Array<GuidedPanel::Section> sections(2);
	GuidedPanel::Entry entry;
	sections[0].title = Common::U32String("Test");
	entry.heading = Common::U32String("Test panel");
	entry.texts.clear();
	entry.texts.push_back(Common::U32String("The ring must be round. The red line must show on all four sides of the picture."));
	sections[0].entries.push_back(entry);
	entry.heading = Common::U32String("Left and Right");
	entry.texts.clear();
	entry.texts.push_back(Common::U32String("The next size, or the one before."));
	sections[0].entries.push_back(entry);
	entry.heading = Common::U32String("Up or Down");
	entry.texts.clear();
	entry.texts.push_back(Common::U32String("Switch views."));
	sections[0].entries.push_back(entry);
	entry.heading = Common::U32String("OK");
	entry.texts.clear();
	entry.texts.push_back(Common::U32String("Move the cross to the next corner. It must stay there when the view changes."));
	sections[0].entries.push_back(entry);
	sections[1].title = Common::U32String("Sample");
	panel.setSections(sections);
	panel.setFooter(Common::U32String("BACK ends the test"));

	CursorMan.pushCursor(nullptr, 0, 0, 0, 0, 0);
	setCursor();

	int size = 0, spot = 0;
	bool open = false;

	// Pictures of every size in both views, for a run with no one watching
	if (ConfMan.getBool("guided_preview_shots")) {
		for (size = 0; size < ARRAYSIZE(kSizes); size++) {
			setSize(size);
			for (int view = 0; view < 2; view++) {
				open = view == 1;
				drawPattern(size, open);
				panel.update();
				const Common::Point target = getSpot(size, 0);
				if (!open)
					g_system->warpMouse(target.x, target.y);
				host->setSidePanelOpen(open, true);
				wait(400);
				g_system->saveScreenshot();
			}
			host->setSidePanelOpen(false, false);
		}
	} else {
		Common::EventManager *eventMan = g_system->getEventManager();
		eventMan->getKeymapper()->setEnabledKeymapType(Common::Keymap::kKeymapTypeGui);

		bool done = false, changed = true;
		setSize(size);
		while (!done && !eventMan->shouldQuit()) {
			if (changed) {
				drawPattern(size, open);
				changed = false;
			}

			Common::Event event;
			while (!done && eventMan->pollEvent(event)) {
				bool select = event.type == Common::EVENT_CUSTOM_ENGINE_ACTION_START;
				if (event.type == Common::EVENT_LBUTTONDOWN)
					debug("Guided Play preview: click at %d, %d", event.mouse.x, event.mouse.y);
				if (event.type == Common::EVENT_KEYDOWN) {
					switch (event.kbd.keycode) {
					case Common::KEYCODE_LEFT:
					case Common::KEYCODE_RIGHT:
						size = (size + (event.kbd.keycode == Common::KEYCODE_RIGHT ? 1 : ARRAYSIZE(kSizes) - 1)) % ARRAYSIZE(kSizes);
						setSize(size);
						changed = true;
						break;
					case Common::KEYCODE_UP:
					case Common::KEYCODE_DOWN:
						open = !open;
						host->setSidePanelOpen(open, true);
						changed = true;
						break;
					case Common::KEYCODE_RETURN:
						select = true;
						break;
					case Common::KEYCODE_ESCAPE:
						done = true;
						break;
					default:
						break;
					}
				}
				if (select) {
					const Common::Point target = getSpot(size, ++spot);
					g_system->warpMouse(target.x, target.y);
				}
			}
			panel.update();
			g_system->updateScreen();
			g_system->delayMillis(5);
		}
		eventMan->getKeymapper()->setEnabledKeymapType(Common::Keymap::kKeymapTypeGame);
	}

	host->setSidePanelOpen(false, false);
	CursorMan.popCursor();
}

} // End of namespace GUI

#endif
