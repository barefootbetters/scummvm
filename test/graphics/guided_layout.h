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

#include <cxxtest/TestSuite.h>

#include "backends/graphics/windowed.h"
#include "graphics/guided_layout.h"

namespace {

struct LayoutRow {
	int width, height;
	bool correctAspect;
	// At 1920x1080
	int immersiveWidth, immersiveHeight;
	int guidedWidth, guidedHeight;
	bool guidedWhole;
};

const LayoutRow kRows[] = {
	{  320,  200, true,  1440, 1080, 1280, 960, false },
	{  320,  200, false, 1728, 1080, 1280, 800, true  },
	{  320,  240, false, 1440, 1080, 1280, 960, true  },
	{  640,  400, true,  1440, 1080, 1280, 960, false },
	{  640,  400, false, 1728, 1080, 1280, 800, true  },
	{  640,  480, false, 1440, 1080, 1280, 960, true  },
	{  800,  600, false, 1440, 1080, 1280, 960, false },
	{ 1024,  768, false, 1440, 1080, 1280, 960, false },
	{ 1280,  720, false, 1920, 1080, 1280, 720, true  },
	// Not in the design's table: "any other size" fits the slot
	{ 1280,  960, false, 1440, 1080, 1280, 960, true  },
	{  640,  350, true,  1440, 1080, 1280, 960, false },
	{  400,  600, false,  720, 1080,  640, 960, false }
};

const int kOutputs[][2] = { { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } };

/**
 * The real windowed graphics manager, with nothing behind it, to test the
 * code that turns the pointer's place in the window into one in the game.
 */
class TestGraphicsManager : public WindowedGraphicsManager {
public:
	TestGraphicsManager(const LayoutRow &row, int outputWidth, int outputHeight, float position)
		: _row(row), _position(position) {
		_windowWidth = outputWidth;
		_windowHeight = outputHeight;
		recalculateDisplayAreas();
	}

	const Common::Rect &gameRect() const { return _gameDrawRect; }
	Common::Point toWindow(int x, int y) const { return convertVirtualToWindow(x, y); }
	Common::Point toGame(int x, int y) const { return convertWindowToVirtual(x, y); }

	bool hasFeature(OSystem::Feature f) const override { return false; }
	void setFeatureState(OSystem::Feature f, bool enable) override {}
	bool getFeatureState(OSystem::Feature f) const override { return false; }
	int getStretchMode() const override { return STRETCH_FIT; }
#ifdef USE_RGB_COLOR
	Graphics::PixelFormat getScreenFormat() const override { return Graphics::PixelFormat::createFormatCLUT8(); }
	Common::List<Graphics::PixelFormat> getSupportedFormats() const override { return Common::List<Graphics::PixelFormat>(); }
#endif
	void initSize(uint width, uint height, const Graphics::PixelFormat *format) override {}
	int getScreenChangeID() const override { return 0; }
	void beginGFXTransaction() override {}
	OSystem::TransactionError endGFXTransaction() override { return OSystem::kTransactionSuccess; }
	int16 getHeight() const override { return _row.height; }
	int16 getWidth() const override { return _row.width; }
	void setPalette(const byte *colors, uint start, uint num) override {}
	void grabPalette(byte *colors, uint start, uint num) const override {}
	void copyRectToScreen(const void *buf, int pitch, int x, int y, int w, int h) override {}
	Graphics::Surface *lockScreen() override { return nullptr; }
	void unlockScreen() override {}
	void fillScreen(uint32 col) override {}
	void fillScreen(const Common::Rect &r, uint32 col) override {}
	void updateScreen() override {}
	void setFocusRectangle(const Common::Rect &rect) override {}
	void clearFocusRectangle() override {}
	Graphics::PixelFormat getOverlayFormat() const override { return Graphics::PixelFormat::createFormatCLUT8(); }
	void clearOverlay() override {}
	void grabOverlay(Graphics::Surface &surface) const override {}
	void copyRectToOverlay(const void *buf, int pitch, int x, int y, int w, int h) override {}
	int16 getOverlayHeight() const override { return _windowHeight; }
	int16 getOverlayWidth() const override { return _windowWidth; }
	void setMouseCursor(const void *buf, uint w, uint h, int hotspotX, int hotspotY, uint32 keycolor, const Graphics::PixelFormat *format, const byte *mask, frac_t scaleX, frac_t scaleY) override {}
	void setCursorPalette(const byte *colors, uint start, uint num) override {}

protected:
	bool gameNeedsAspectRatioCorrection() const override { return _row.correctAspect; }
	void handleResizeImpl(const int width, const int height) override {}
	void setSystemMousePosition(const int x, const int y) override {}
	void placeGame(Common::Rect &drawRect) const override {
		const Common::Rect guided = Graphics::computeGuidedLayout(_row.width, _row.height, _row.correctAspect,
			_windowWidth, _windowHeight, Graphics::kGuidedViewGuided).game;
		drawRect = Graphics::interpolateRect(drawRect, guided, _position);
	}

private:
	const LayoutRow &_row;
	const float _position;
};

} // End of anonymous namespace

class GuidedLayoutTestSuite : public CxxTest::TestSuite {
	static Graphics::GuidedLayout layoutOf(const LayoutRow &row, const int *output, Graphics::GuidedViewMode mode) {
		return Graphics::computeGuidedLayout(row.width, row.height, row.correctAspect, output[0], output[1], mode);
	}

	static double aspectOf(const LayoutRow &row) {
		return row.correctAspect ? 4.0 / 3.0 : (double)row.width / row.height;
	}

	static void expectNear(const Common::Point &point, int x, int y, int slack) {
		TS_ASSERT_DELTA(point.x, x, slack);
		TS_ASSERT_DELTA(point.y, y, slack);
	}

public:
	void test_table_at_1080p() {
		for (uint i = 0; i < ARRAYSIZE(kRows); i++) {
			const LayoutRow &row = kRows[i];
			const Graphics::GuidedLayout immersive = layoutOf(row, kOutputs[1], Graphics::kGuidedViewImmersive);
			TS_ASSERT_EQUALS(immersive.game.width(), row.immersiveWidth);
			TS_ASSERT_EQUALS(immersive.game.height(), row.immersiveHeight);
			TS_ASSERT_EQUALS(immersive.game.left, (1920 - row.immersiveWidth) / 2);
			TS_ASSERT_EQUALS(immersive.game.top, 0);
			TS_ASSERT(immersive.panel.isEmpty());

			const Graphics::GuidedLayout guided = layoutOf(row, kOutputs[1], Graphics::kGuidedViewGuided);
			TS_ASSERT_EQUALS(guided.game.width(), row.guidedWidth);
			TS_ASSERT_EQUALS(guided.game.height(), row.guidedHeight);
			TS_ASSERT_EQUALS(guided.game.left, 96 + (1280 - row.guidedWidth) / 2);
			TS_ASSERT_EQUALS(guided.game.top, (1080 - row.guidedHeight) / 2);
			TS_ASSERT_EQUALS(guided.panel, Common::Rect(1408, 60, 1824, 1020));
			TS_ASSERT_EQUALS(guided.wholeScale, row.guidedWhole);
		}
	}

	void test_every_output() {
		for (uint i = 0; i < ARRAYSIZE(kRows); i++) {
			for (uint o = 0; o < ARRAYSIZE(kOutputs); o++) {
				const LayoutRow &row = kRows[i];
				const Common::Rect screen(kOutputs[o][0], kOutputs[o][1]);
				const Graphics::GuidedLayout guided = layoutOf(row, kOutputs[o], Graphics::kGuidedViewGuided);
				const Graphics::GuidedLayout immersive = layoutOf(row, kOutputs[o], Graphics::kGuidedViewImmersive);

				// Nothing overlaps or leaves the safe area
				TS_ASSERT(!guided.game.intersects(guided.panel));
				const Common::Rect safe(screen.right / 20, screen.bottom / 20, screen.right * 19 / 20, screen.bottom * 19 / 20);
				TS_ASSERT(safe.contains(guided.game));
				TS_ASSERT(safe.contains(guided.panel));
				TS_ASSERT(screen.contains(immersive.game));

				// The shapes are right, to one pixel
				TS_ASSERT_DELTA(guided.game.width(), guided.game.height() * aspectOf(row), 1.0 + aspectOf(row));
				TS_ASSERT_DELTA(immersive.game.width(), immersive.game.height() * aspectOf(row), 1.0 + aspectOf(row));

				// They are the 1080p layout, larger or smaller
				const double scale = kOutputs[o][1] / 1080.0;
				TS_ASSERT_DELTA(guided.game.width(), row.guidedWidth * scale, 1.0);
				TS_ASSERT_DELTA(guided.game.height(), row.guidedHeight * scale, 1.0);
				TS_ASSERT_DELTA(immersive.game.width(), row.immersiveWidth * scale, 1.0);
				TS_ASSERT_DELTA(guided.panel.left, 1408 * scale, 0.5);
				TS_ASSERT_DELTA(guided.panel.right, 1824 * scale, 0.5);
				TS_ASSERT_DELTA(guided.panel.top, 60 * scale, 0.5);
				TS_ASSERT_DELTA(guided.panel.bottom, 1020 * scale, 0.5);
			}
		}
	}

	void test_other_window_shapes() {
		const int outputs[][2] = { { 1024, 768 }, { 2560, 1080 }, { 1600, 1200 }, { 200, 100 } };
		for (uint o = 0; o < ARRAYSIZE(outputs); o++) {
			const Graphics::GuidedLayout layout = layoutOf(kRows[5], outputs[o], Graphics::kGuidedViewGuided);
			const Common::Rect screen(outputs[o][0], outputs[o][1]);
			TS_ASSERT(screen.contains(layout.game) && screen.contains(layout.panel));
			TS_ASSERT(!layout.game.intersects(layout.panel));
			TS_ASSERT(!layout.game.isEmpty() && !layout.panel.isEmpty());
		}
	}

	void test_bad_sizes_give_nothing() {
		TS_ASSERT(Graphics::computeGuidedLayout(0, 200, false, 1920, 1080, Graphics::kGuidedViewGuided).game.isEmpty());
		TS_ASSERT(Graphics::computeGuidedLayout(320, 200, false, 0, 0, Graphics::kGuidedViewGuided).panel.isEmpty());
	}

	void test_immersive_matches_the_stretch_mode() {
		// Immersive Play is drawn by the code that was always there, whose
		// fixed-point math can lose a pixel. The layout must describe it.
		for (uint i = 0; i < ARRAYSIZE(kRows); i++) {
			for (uint o = 0; o < ARRAYSIZE(kOutputs); o++) {
				const TestGraphicsManager manager(kRows[i], kOutputs[o][0], kOutputs[o][1], 0.0f);
				const Common::Rect layout = layoutOf(kRows[i], kOutputs[o], Graphics::kGuidedViewImmersive).game;
				TS_ASSERT_DELTA(manager.gameRect().left, layout.left, 1);
				TS_ASSERT_DELTA(manager.gameRect().top, layout.top, 1);
				TS_ASSERT_DELTA(manager.gameRect().right, layout.right, 1);
				TS_ASSERT_DELTA(manager.gameRect().bottom, layout.bottom, 1);
			}
		}
	}

	void test_clicks_in_both_views() {
		const float positions[] = { 0.0f, 0.5f, 1.0f };
		for (uint i = 0; i < ARRAYSIZE(kRows); i++) {
			for (uint o = 0; o < ARRAYSIZE(kOutputs); o++) {
				for (uint p = 0; p < ARRAYSIZE(positions); p++) {
					const LayoutRow &row = kRows[i];
					const TestGraphicsManager manager(row, kOutputs[o][0], kOutputs[o][1], positions[p]);
					const Common::Rect &rect = manager.gameRect();

					// The picture's corners are the game's corners. A game
					// shrunk to fit has fewer screen pixels than its own, so
					// its last ones can only be reached to within one
					const int slack = rect.width() >= row.width && rect.height() >= row.height ? 0 : 1;
					expectNear(manager.toGame(rect.left, rect.top), 0, 0, 0);
					expectNear(manager.toGame(rect.right - 1, rect.top), row.width - 1, 0, slack);
					expectNear(manager.toGame(rect.left, rect.bottom - 1), 0, row.height - 1, slack);
					expectNear(manager.toGame(rect.right - 1, rect.bottom - 1), row.width - 1, row.height - 1, slack);

					const Common::Point center = manager.toGame((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
					TS_ASSERT_DELTA(center.x, row.width / 2, 1);
					TS_ASSERT_DELTA(center.y, row.height / 2, 1);

					// A click on the panel or the bars stays in the game
					expectNear(manager.toGame(kOutputs[o][0] - 1, kOutputs[o][1] - 1), row.width - 1, row.height - 1, slack);
				}
			}
		}
	}

	void test_pointer_keeps_its_spot() {
		// The pointer goes to the window and back. Where a game's pixel is at
		// least one of the screen's, it must be the same spot in the game
		for (uint i = 0; i < ARRAYSIZE(kRows); i++) {
			for (uint o = 0; o < ARRAYSIZE(kOutputs); o++) {
				const LayoutRow &row = kRows[i];
				const TestGraphicsManager manager(row, kOutputs[o][0], kOutputs[o][1], 1.0f);
				const int tolerance = manager.gameRect().width() >= row.width && manager.gameRect().height() >= row.height ? 0 : 1;
				for (int x = 0; x < row.width; x += 7) {
					const int y = x * row.height / row.width;
					const Common::Point window = manager.toWindow(x, y);
					const Common::Point game = manager.toGame(window.x, window.y);
					TS_ASSERT_DELTA(game.x, x, tolerance);
					TS_ASSERT_DELTA(game.y, y, tolerance);
				}
			}
		}
	}

	void test_slide() {
		const Common::Rect from(240, 0, 1680, 1080), to(96, 60, 1376, 1020);
		TS_ASSERT_EQUALS(Graphics::interpolateRect(from, to, 0.0f), from);
		TS_ASSERT_EQUALS(Graphics::interpolateRect(from, to, 1.0f), to);
		TS_ASSERT_EQUALS(Graphics::interpolateRect(from, to, 0.5f), Common::Rect(168, 30, 1528, 1050));
	}
};
