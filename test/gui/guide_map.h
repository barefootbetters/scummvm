#include <cxxtest/TestSuite.h>

#include "common/hash-str.h"
#include "common/hashmap.h"
#include "gui/guide_map.h"
#include "gui/guide_tips.h"

class TestMapSource : public GUI::GuideSource {
public:
	Common::String room;
	Common::HashMap<Common::String, int> values;

	Common::String getRoom() const override { return room; }
	bool getValue(const Common::String &name, int &value) const override {
		if (!values.contains(name))
			return false;
		value = values[name];
		return true;
	}
};

class GuideMapTestSuite : public CxxTest::TestSuite {
	static void addArea(GUI::GuideSidecar &sidecar, const char *room, const char *flag = nullptr) {
		GUI::GuideMapArea area;
		area.room = room;
		if (flag) {
			GUI::GuideCondition condition;
			condition.flag = flag;
			condition.equals = 1;
			area.unlockedWhen.push_back(condition);
		}
		sidecar.mapAreas.push_back(area);
	}

	static Common::Array<Common::Point> makeShape(const int (*corners)[2], uint count) {
		Common::Array<Common::Point> shape;
		for (uint i = 0; i < count; i++)
			shape.push_back(Common::Point(corners[i][0], corners[i][1]));
		return shape;
	}

public:
	void test_marker_follows_the_player() {
		GUI::GuideSidecar sidecar;
		addArea(sidecar, "A");
		addArea(sidecar, "B");
		GUI::GuideMap map(sidecar);
		GUI::GuideProgress progress;
		TestMapSource game;
		TS_ASSERT(!map.getAreas()[0].here);

		game.room = "A";
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(map.getAreas()[0].here);
		TS_ASSERT(!map.getAreas()[1].here);
		TS_ASSERT(!map.update(&game, progress));

		game.room = "B";
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(!map.getAreas()[0].here);
		TS_ASSERT(map.getAreas()[1].here);

		// Nowhere on the map, as in a menu
		game.room = "";
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(!map.getAreas()[1].here);
	}

	void test_visited_rooms_stay_visited() {
		GUI::GuideSidecar sidecar;
		addArea(sidecar, "A", "Open");
		GUI::GuideMap map(sidecar);
		GUI::GuideProgress progress;
		TestMapSource game;
		map.update(&game, progress);
		TS_ASSERT(!map.getAreas()[0].visited);
		TS_ASSERT(progress.visit("A"));
		TS_ASSERT(!progress.visit("A"));
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(map.getAreas()[0].visited);
		TS_ASSERT(map.getAreas()[0].locked);
	}

	void test_lock_comes_off_once() {
		GUI::GuideSidecar sidecar;
		addArea(sidecar, "A", "Open");
		addArea(sidecar, "B");
		GUI::GuideMap map(sidecar);
		GUI::GuideProgress progress;
		TestMapSource game;

		// A flag the game doesn't know keeps the lock on
		map.update(&game, progress);
		TS_ASSERT(map.getAreas()[0].locked);
		TS_ASSERT(!map.getAreas()[1].locked);
		TS_ASSERT(!map.getAreas()[1].opening);

		game.values["Open"] = 1;
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(!map.getAreas()[0].locked);
		TS_ASSERT(map.getAreas()[0].opening);

		TS_ASSERT(progress.open("A"));
		TS_ASSERT(map.update(&game, progress));
		TS_ASSERT(!map.getAreas()[0].opening);

		// An older save puts it back, and it goes without a show
		game.values["Open"] = 0;
		map.update(&game, progress);
		TS_ASSERT(map.getAreas()[0].locked);
		game.values["Open"] = 1;
		map.update(&game, progress);
		TS_ASSERT(!map.getAreas()[0].locked);
		TS_ASSERT(!map.getAreas()[0].opening);
	}

	void test_game_that_cant_be_asked() {
		GUI::GuideSidecar sidecar;
		addArea(sidecar, "A", "Open");
		addArea(sidecar, "");
		GUI::GuideMap map(sidecar);
		TS_ASSERT(map.getAreas()[0].locked);
		TS_ASSERT(!map.getAreas()[1].here);
		TS_ASSERT(!map.update(nullptr, GUI::GuideProgress()));
	}

	void test_progress_file() {
		GUI::GuideProgress progress;
		progress.visit("ROOM \"A\", b\\c");
		progress.visit("B");
		progress.open("C");

		GUI::GuideProgress copy;
		TS_ASSERT(copy.parse(progress.write()));
		TS_ASSERT(copy.hasVisited("ROOM \"A\", b\\c"));
		TS_ASSERT(copy.hasVisited("B"));
		TS_ASSERT(!copy.hasVisited("C"));
		TS_ASSERT(copy.hasOpened("C"));
		TS_ASSERT_EQUALS(copy.write(), progress.write());

		TS_ASSERT(GUI::GuideProgress().parse(GUI::GuideProgress().write()));

		const char *const bad[] = { "", "{", "[]", "{}", "{\"format\":2}", "{\"format\":1,\"visited\":3}", "{\"format\":1,\"visited\":[3]}" };
		for (uint i = 0; i < ARRAYSIZE(bad); i++) {
			TS_ASSERT(!copy.parse(bad[i]));
			TS_ASSERT(copy.hasVisited("B"));
		}
	}

	void test_symbols_go_inside_their_shapes() {
		int distance;
		const int box[][2] = { {0, 0}, {100, 0}, {100, 60}, {0, 60} };
		const Common::Point center = GUI::getGuideShapeCenter(makeShape(box, 4), distance);
		TS_ASSERT_EQUALS(center.x, 50);
		TS_ASSERT_EQUALS(center.y, 30);
		TS_ASSERT_EQUALS(distance, 30);

		// The middle of these is outside them
		const int corner[][2] = { {0, 0}, {100, 0}, {100, 20}, {20, 20}, {20, 100}, {0, 100} };
		const int horseshoe[][2] = { {0, 0}, {100, 0}, {100, 100}, {70, 100}, {70, 30}, {30, 30}, {30, 100}, {0, 100} };
		const Common::Array<Common::Point> bent[] = { makeShape(corner, 6), makeShape(horseshoe, 8) };
		for (uint i = 0; i < ARRAYSIZE(bent); i++) {
			TS_ASSERT(!GUI::isInGuideShape(bent[i], Common::Point(50, 50)));
			TS_ASSERT(GUI::isInGuideShape(bent[i], GUI::getGuideShapeCenter(bent[i], distance)));
			TS_ASSERT(distance >= 8);
		}

		// A shape without an inside
		const int flat[][2] = { {5, 5}, {5, 5}, {5, 5} };
		GUI::getGuideShapeCenter(makeShape(flat, 3), distance);
		TS_ASSERT_EQUALS(distance, 0);
	}
};
