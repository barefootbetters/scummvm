#include <cxxtest/TestSuite.h>

#include "gui/guide_goals.h"

// Nothing here is real game data
class GuideGoalsTestSuite : public CxxTest::TestSuite {
	static GUI::GuideSidecar makeSidecar() {
		GUI::GuideSidecar sidecar;
		const char *const rooms[] = { "A", "B" };
		for (uint i = 0; i < 2; i++) {
			GUI::GuideRoom room;
			room.id = rooms[i];
			sidecar.rooms.push_back(room);
			GUI::GuideObject object;
			object.id = Common::String("in-") + rooms[i];
			object.room = rooms[i];
			object.area = Common::Rect(10, 10, 20, 20);
			sidecar.findIt.push_back(object);
		}
		GUI::GuideObject object;
		object.id = "wide";
		object.room = "A";
		object.area = Common::Rect(15, 15, 40, 40);
		sidecar.findItGameWide.push_back(object);
		object.id = "flag";
		object.room = "";
		object.area = Common::Rect();
		sidecar.findItGameWide.push_back(object);
		return sidecar;
	}

	static bool isEarned(GUI::GuideBadge::Rule rule, const GUI::GuideSidecar &sidecar, const GUI::GuideProgress &progress, const GUI::GuideFinish *finish = nullptr) {
		GUI::GuideBadge badge;
		badge.rule = rule;
		return GUI::isGuideBadgeEarned(badge, sidecar, progress, finish);
	}

public:
	void test_clicks_find_objects() {
		const GUI::GuideSidecar sidecar = makeSidecar();
		TS_ASSERT_EQUALS(GUI::getGuideObjectsAt(sidecar, "A", Common::Point(10, 10)).size(), 1u);
		TS_ASSERT_EQUALS(GUI::getGuideObjectsAt(sidecar, "A", Common::Point(10, 10))[0], 0u);
		// Both of the areas there
		TS_ASSERT_EQUALS(GUI::getGuideObjectsAt(sidecar, "A", Common::Point(16, 16)).size(), 2u);
		TS_ASSERT_EQUALS(GUI::getGuideObjectsAt(sidecar, "B", Common::Point(16, 16))[0], 1u);
		TS_ASSERT(GUI::getGuideObjectsAt(sidecar, "A", Common::Point(9, 10)).empty());
		TS_ASSERT(GUI::getGuideObjectsAt(sidecar, "A", Common::Point(40, 40)).empty());
		// In a menu, and what only a flag finds
		TS_ASSERT(GUI::getGuideObjectsAt(sidecar, "", Common::Point(0, 0)).empty());
		TS_ASSERT(GUI::getGuideObjectsAt(sidecar, "", Common::Point(16, 16)).empty());
	}

	void test_stopwatch_counts_only_play() {
		GUI::GuideStopwatch watch;
		watch.tick(100, true);
		TS_ASSERT(!watch.isRunning());
		TS_ASSERT_EQUALS(watch.getTime(), 0u);

		watch.start();
		watch.tick(1000, true);
		watch.tick(1500, true);
		TS_ASSERT_EQUALS(watch.getTime(), 500u);
		watch.tick(1600, false);
		watch.tick(9000, false);
		watch.tick(9100, true);
		TS_ASSERT_EQUALS(watch.getTime(), 600u);

		// The app was away for an hour
		watch.tick(3609100, true);
		TS_ASSERT_EQUALS(watch.getTime(), 5600u);

		watch.stop();
		watch.tick(3610000, true);
		TS_ASSERT_EQUALS(watch.getTime(), 5600u);
		watch.start();
		TS_ASSERT_EQUALS(watch.getTime(), 0u);
	}

	void test_stopwatch_when_the_clock_wraps() {
		GUI::GuideStopwatch watch;
		watch.start();
		watch.tick(0xffffff00u, true);
		watch.tick(0x100u, true);
		TS_ASSERT_EQUALS(watch.getTime(), 0x200u);
	}

	void test_facts_come_one_at_a_time() {
		GUI::GuideSidecar sidecar = makeSidecar();
		const char *const rooms[] = { "A", "B", "A" };
		for (uint i = 0; i < 3; i++) {
			GUI::GuideFact fact;
			fact.room = rooms[i];
			sidecar.facts.push_back(fact);
		}
		GUI::GuideFactFeed feed(sidecar);
		TS_ASSERT_EQUALS(feed.getNext(1000, "A"), -1);
		TS_ASSERT_EQUALS(feed.getNext(4999, "A"), -1);
		TS_ASSERT_EQUALS(feed.getNext(5000, "A"), 0);
		TS_ASSERT_EQUALS(feed.getNext(5001, "A"), -1);
		TS_ASSERT_EQUALS(feed.getNext(35000, "A"), 2);
		TS_ASSERT_EQUALS(feed.getNext(99000, "A"), -1);

		// A menu has none, and a room has each only once
		TS_ASSERT_EQUALS(feed.getNext(100000, ""), -1);
		TS_ASSERT_EQUALS(feed.getNext(110000, ""), -1);
		TS_ASSERT_EQUALS(feed.getNext(110000, "B"), -1);
		TS_ASSERT_EQUALS(feed.getNext(114000, "B"), 1);
		TS_ASSERT_EQUALS(feed.getNext(120000, "A"), -1);
		TS_ASSERT_EQUALS(feed.getNext(190000, "A"), -1);
	}

	void test_badges() {
		GUI::GuideSidecar sidecar = makeSidecar();
		GUI::GuideProgress progress;

		TS_ASSERT(!isEarned(GUI::GuideBadge::kAllRooms, sidecar, progress));
		progress.visit("A");
		progress.visit("ROOM_OF_AN_OLDER_GUIDE");
		TS_ASSERT_EQUALS(GUI::countGuideRoomsVisited(sidecar, progress), 1u);
		TS_ASSERT(!isEarned(GUI::GuideBadge::kAllRooms, sidecar, progress));
		progress.visit("B");
		TS_ASSERT(isEarned(GUI::GuideBadge::kAllRooms, sidecar, progress));

		const char *const objects[] = { "in-A", "in-B", "wide", "flag" };
		for (uint i = 0; i < 4; i++) {
			TS_ASSERT(!isEarned(GUI::GuideBadge::kAllFound, sidecar, progress));
			progress.find(objects[i]);
		}
		TS_ASSERT(isEarned(GUI::GuideBadge::kAllFound, sidecar, progress));

		GUI::GuideFinish finish = { true, false, 0 };
		TS_ASSERT(!isEarned(GUI::GuideBadge::kNoHints, sidecar, progress));
		TS_ASSERT(isEarned(GUI::GuideBadge::kNoHints, sidecar, progress, &finish));
		finish.unaided = false;
		TS_ASSERT(!isEarned(GUI::GuideBadge::kNoHints, sidecar, progress, &finish));

		sidecar.targetTime = 60000;
		TS_ASSERT(!isEarned(GUI::GuideBadge::kBeatTime, sidecar, progress, &finish));
		finish.timed = true;
		finish.time = 60001;
		TS_ASSERT(!isEarned(GUI::GuideBadge::kBeatTime, sidecar, progress, &finish));
		finish.time = 60000;
		TS_ASSERT(isEarned(GUI::GuideBadge::kBeatTime, sidecar, progress, &finish));

		// A guide without rooms or objects gives nothing away
		TS_ASSERT(!isEarned(GUI::GuideBadge::kAllRooms, GUI::GuideSidecar(), progress));
		TS_ASSERT(!isEarned(GUI::GuideBadge::kAllFound, GUI::GuideSidecar(), progress));
	}

	void test_times() {
		TS_ASSERT_EQUALS(GUI::formatGuideTime(0), "0:00");
		TS_ASSERT_EQUALS(GUI::formatGuideTime(65999), "1:05");
		TS_ASSERT_EQUALS(GUI::formatGuideTime(3600000), "1:00:00");

		GUI::GuideProgress progress;
		TS_ASSERT(progress.addTime(500));
		TS_ASSERT(!progress.addTime(500));
		TS_ASSERT(!progress.addTime(900));
		TS_ASSERT(progress.addTime(100));
		for (uint i = 0; i < 9; i++)
			progress.addTime(300);
		TS_ASSERT_EQUALS(progress.getBestTimes().size(), (uint)GUI::GuideProgress::kMaxTimes);
		TS_ASSERT_EQUALS(progress.getBestTimes()[0], 100u);
		TS_ASSERT_EQUALS(progress.getBestTimes()[4], 300u);
	}

	void test_progress_file() {
		GUI::GuideProgress progress;
		progress.visit("ROOM \"A\", b\\c");
		progress.visit("B");
		progress.open("C");
		progress.find("D");
		progress.earn("E");
		progress.setUnaided(true);
		progress.addTime(2000);
		progress.addTime(1000);

		GUI::GuideProgress copy;
		TS_ASSERT(copy.parse(progress.write()));
		TS_ASSERT(copy.hasVisited("ROOM \"A\", b\\c"));
		TS_ASSERT(copy.hasVisited("B"));
		TS_ASSERT(!copy.hasVisited("C"));
		TS_ASSERT(copy.hasOpened("C"));
		TS_ASSERT(copy.hasFound("D"));
		TS_ASSERT(copy.hasEarned("E"));
		TS_ASSERT(copy.isUnaided());
		TS_ASSERT_EQUALS(copy.getBestTimes()[0], 1000u);
		TS_ASSERT_EQUALS(copy.write(), progress.write());

		TS_ASSERT(GUI::GuideProgress().parse(GUI::GuideProgress().write()));

		// A file from before there was anything to find
		GUI::GuideProgress older;
		TS_ASSERT(older.parse("{\"format\":1,\"visited\":[\"A\"],\"opened\":[]}"));
		TS_ASSERT(older.hasVisited("A"));
		TS_ASSERT(!older.isUnaided());

		const char *const bad[] = { "", "{", "[]", "{}", "{\"format\":2}", "{\"format\":1,\"visited\":3}", "{\"format\":1,\"visited\":[3]}",
			"{\"format\":1,\"unaided\":1}", "{\"format\":1,\"bestTimes\":[-1]}", "{\"format\":1,\"bestTimes\":[\"1\"]}", "{\"format\":1,\"bestTimes\":{}}" };
		for (uint i = 0; i < ARRAYSIZE(bad); i++) {
			TS_ASSERT(!copy.parse(bad[i]));
			TS_ASSERT(copy.hasVisited("B"));
		}
	}
};
