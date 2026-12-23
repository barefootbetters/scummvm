#include <cxxtest/TestSuite.h>

#include "common/hashmap.h"
#include "common/hash-str.h"
#include "gui/guide_tips.h"

/** A game that says what the test tells it to. */
class TestGuideSource : public GUI::GuideSource {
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

class GuideTipsTestSuite : public CxxTest::TestSuite {
	static void addTip(GUI::GuideSidecar &sidecar, const char *room, uint steps, const char *flag = nullptr, int equals = 0) {
		GUI::GuideTip tip;
		tip.room = room;
		for (uint i = 0; i < steps; i++)
			tip.steps.push_back(Common::U32String("PLACEHOLDER"));
		if (flag) {
			GUI::GuideCondition condition;
			condition.flag = flag;
			condition.equals = equals;
			tip.showWhen.push_back(condition);
		}
		sidecar.tips.push_back(tip);
	}

public:
	void test_tips_follow_the_room() {
		GUI::GuideSidecar sidecar;
		addTip(sidecar, "A", 1);
		addTip(sidecar, "B", 1);
		addTip(sidecar, "A", 1);
		GUI::GuideTips tips(sidecar);
		TestGuideSource game;

		game.room = "A";
		TS_ASSERT(tips.update(&game));
		TS_ASSERT_EQUALS(tips.getVisible().size(), 2u);
		TS_ASSERT_EQUALS(tips.getVisible()[0], 0u);
		TS_ASSERT_EQUALS(tips.getVisible()[1], 2u);
		TS_ASSERT(!tips.update(&game));

		game.room = "B";
		TS_ASSERT(tips.update(&game));
		TS_ASSERT_EQUALS(tips.getVisible().size(), 1u);
		TS_ASSERT_EQUALS(tips.getVisible()[0], 1u);

		// A room without tips, and a menu, are news too
		game.room = "C";
		TS_ASSERT(tips.update(&game));
		TS_ASSERT(tips.getVisible().empty());
		game.room = "";
		TS_ASSERT(tips.update(&game));
		TS_ASSERT(tips.isRoomKnown());
		TS_ASSERT(tips.getVisible().empty());
	}

	void test_solved_puzzle_and_older_save() {
		GUI::GuideSidecar sidecar;
		addTip(sidecar, "A", 3, "Solved", 0);
		GUI::GuideTips tips(sidecar);
		TestGuideSource game;
		game.room = "A";
		game.values["Solved"] = 0;
		tips.update(&game);
		TS_ASSERT_EQUALS(tips.getVisible().size(), 1u);

		game.values["Solved"] = 1;
		TS_ASSERT(tips.update(&game));
		TS_ASSERT(tips.getVisible().empty());

		game.values["Solved"] = 0;
		TS_ASSERT(tips.update(&game));
		TS_ASSERT_EQUALS(tips.getVisible().size(), 1u);
	}

	void test_all_conditions_must_hold() {
		GUI::GuideSidecar sidecar;
		addTip(sidecar, "A", 1, "One", 1);
		GUI::GuideCondition second;
		second.flag = "Two";
		second.equals = 5;
		sidecar.tips[0].showWhen.push_back(second);
		GUI::GuideTips tips(sidecar);
		TestGuideSource game;
		game.room = "A";

		// Flags the game doesn't know
		tips.update(&game);
		TS_ASSERT(tips.getVisible().empty());
		game.values["One"] = 1;
		tips.update(&game);
		TS_ASSERT(tips.getVisible().empty());
		game.values["Two"] = 4;
		tips.update(&game);
		TS_ASSERT(tips.getVisible().empty());
		game.values["Two"] = 5;
		tips.update(&game);
		TS_ASSERT_EQUALS(tips.getVisible().size(), 1u);
	}

	void test_steps_wait_for_the_player() {
		GUI::GuideSidecar sidecar;
		addTip(sidecar, "A", 3);
		addTip(sidecar, "A", 1);
		GUI::GuideTips tips(sidecar);
		TS_ASSERT_EQUALS(tips.getShownSteps(0), 0u);
		TS_ASSERT(tips.hasMoreSteps(0));
		for (uint i = 1; i <= 3; i++) {
			TS_ASSERT(tips.showNextStep(0));
			TS_ASSERT_EQUALS(tips.getShownSteps(0), i);
		}
		TS_ASSERT(!tips.hasMoreSteps(0));
		TS_ASSERT(!tips.showNextStep(0));
		TS_ASSERT_EQUALS(tips.getShownSteps(0), 3u);
		TS_ASSERT_EQUALS(tips.getShownSteps(1), 0u);

		// Leaving the room and coming back keeps what was shown
		TestGuideSource game;
		game.room = "B";
		tips.update(&game);
		game.room = "A";
		tips.update(&game);
		TS_ASSERT_EQUALS(tips.getShownSteps(0), 3u);
	}

	void test_game_that_cant_be_asked() {
		GUI::GuideSidecar sidecar;
		addTip(sidecar, "A", 1);
		addTip(sidecar, "B", 1, "Solved", 0);
		GUI::GuideTips tips(sidecar);
		TS_ASSERT(!tips.isRoomKnown());
		TS_ASSERT_EQUALS(tips.getVisible().size(), 2u);
		TS_ASSERT(!tips.update(nullptr));
	}
};
