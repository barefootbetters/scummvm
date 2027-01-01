#include <cxxtest/TestSuite.h>

#include "graphics/side_art.h"

class SideArtTestSuite : public CxxTest::TestSuite {
	static bool overlaps(const Graphics::SideArtPlace &place, const Common::Rect &game) {
		return !place.screen.isEmpty() && place.screen.intersects(game);
	}

public:
	void test_four_by_three() {
		const Common::Rect game(240, 0, 1680, 1080);
		const Graphics::SideArtPlace left = Graphics::placeSideArt(1920, 1080, game, 0, 360, 1080, false);
		TS_ASSERT_EQUALS(left.screen, Common::Rect(0, 0, 240, 1080));
		// The edge next to the game shows, and a third goes past the window's edge
		TS_ASSERT_DELTA(left.left, 1 / 3.0f, 0.001f);
		TS_ASSERT_DELTA(left.right, 1, 0.001f);
		TS_ASSERT_DELTA(left.top, 0, 0.001f);
		TS_ASSERT_DELTA(left.bottom, 1, 0.001f);

		const Graphics::SideArtPlace right = Graphics::placeSideArt(1920, 1080, game, 0, 360, 1080, true);
		TS_ASSERT_EQUALS(right.screen, Common::Rect(1680, 0, 1920, 1080));
		TS_ASSERT_DELTA(right.left, 0, 0.001f);
		TS_ASSERT_DELTA(right.right, 2 / 3.0f, 0.001f);
	}

	void test_no_room() {
		TS_ASSERT(Graphics::placeSideArt(1920, 1080, Common::Rect(0, 0, 1920, 1080), 0, 360, 1080, false).screen.isEmpty());
		TS_ASSERT(Graphics::placeSideArt(1920, 1080, Common::Rect(0, 60, 1920, 1020), 0, 360, 1080, true).screen.isEmpty());
		// A sliver isn't worth it
		TS_ASSERT(Graphics::placeSideArt(1920, 1080, Common::Rect(80, 0, 1840, 1080), 0, 360, 1080, false).screen.isEmpty());
		// Bad pictures, and no game yet
		TS_ASSERT(Graphics::placeSideArt(1920, 1080, Common::Rect(240, 0, 1680, 1080), 0, 0, 0, false).screen.isEmpty());
		TS_ASSERT(Graphics::placeSideArt(1920, 1080, Common::Rect(), 0, 360, 1080, true).screen.isEmpty());
	}

	void test_wide_space() {
		// A small game: the picture grows until it fills the space, and keeps its shape
		const Graphics::SideArtPlace place = Graphics::placeSideArt(1920, 1080, Common::Rect(640, 300, 1280, 780), 0, 360, 1080, false);
		TS_ASSERT_EQUALS(place.screen, Common::Rect(0, 0, 640, 1080));
		TS_ASSERT_DELTA(place.left, 0, 0.001f);
		TS_ASSERT_DELTA(place.right, 1, 0.001f);
		TS_ASSERT_DELTA(640 / (place.right - place.left) / 360, 1080 / (place.bottom - place.top) / 1080, 0.001f);
		TS_ASSERT_DELTA(place.top + place.bottom, 1, 0.001f);
	}

	void test_shake() {
		const Common::Rect game(240, 0, 1680, 1080);
		for (int shake = -400; shake <= 400; shake += 25) {
			Common::Rect moved(game);
			moved.translate(shake, 0);
			for (int side = 0; side < 2; ++side) {
				const Graphics::SideArtPlace still = Graphics::placeSideArt(1920, 1080, game, 0, 360, 1080, side == 1);
				const Graphics::SideArtPlace place = Graphics::placeSideArt(1920, 1080, game, shake, 360, 1080, side == 1);
				TS_ASSERT(!overlaps(place, moved));
				if (place.screen.isEmpty())
					continue;
				// The art itself doesn't move: a window column always has the same part of it
				const float perPixel = (still.right - still.left) / still.screen.width();
				TS_ASSERT_DELTA(place.left, still.left + (place.screen.left - still.screen.left) * perPixel, 0.001f);
				TS_ASSERT_DELTA(place.right, still.left + (place.screen.right - still.screen.left) * perPixel, 0.001f);
			}
		}
	}
};
