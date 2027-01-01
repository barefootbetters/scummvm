#include <cxxtest/TestSuite.h>

#include "common/file.h"
#include "gui/birthdays.h"
#include "../system/null_osystem.h"

class BirthdaysTestSuite : public CxxTest::TestSuite {
	static Common::U32String name(const char *utf8) { return Common::String(utf8).decode(); }

public:
	void setUp() {
#if NULL_OSYSTEM_IS_AVAILABLE
		Common::install_null_g_system();
#endif
	}

	void tearDown() {
#if NULL_OSYSTEM_IS_AVAILABLE
		Common::uninstall_null_g_system();
#endif
	}

	void test_one_and_several_names() {
		GUI::BirthdayList list;
		TS_ASSERT(list.namesOn(GUI::HolidayDate(2027, 3, 3)).empty());
		list.put(-1, GUI::Birthday(name("Emma"), 3, 3));
		TS_ASSERT_EQUALS(list.namesOn(GUI::HolidayDate(2027, 3, 3)).size(), 1u);
		TS_ASSERT(list.namesOn(GUI::HolidayDate(2027, 3, 4)).empty());
		TS_ASSERT(list.namesOn(GUI::HolidayDate(2027, 4, 3)).empty());
		list.put(-1, GUI::Birthday(name("Adam"), 3, 3));
		const Common::Array<Common::U32String> names = list.namesOn(GUI::HolidayDate(2028, 3, 3));
		TS_ASSERT_EQUALS(names.size(), 2u);
		TS_ASSERT(names[0] == name("Adam"));
		TS_ASSERT(names[1] == name("Emma"));
	}

	void test_leap_day() {
		GUI::BirthdayList list;
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("Leo"), 2, 29)), 0);
		list.put(-1, GUI::Birthday(name("Ann"), 2, 28));
		// Not a leap year
		TS_ASSERT_EQUALS(list.namesOn(GUI::HolidayDate(2027, 2, 28)).size(), 2u);
		TS_ASSERT(list.namesOn(GUI::HolidayDate(2027, 3, 1)).empty());
		// A leap year
		TS_ASSERT_EQUALS(list.namesOn(GUI::HolidayDate(2028, 2, 28)).size(), 1u);
		TS_ASSERT_EQUALS(list.namesOn(GUI::HolidayDate(2028, 2, 29)).size(), 1u);
		// 2100 isn't one
		TS_ASSERT_EQUALS(list.namesOn(GUI::HolidayDate(2100, 2, 28)).size(), 2u);
	}

	void test_put_and_remove() {
		GUI::BirthdayList list;
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("  Dad "), 6, 30)), 0);
		TS_ASSERT(list.getEntries()[0].name == name("Dad"));
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("Mom"), 1, 31)), 0);
		// A change can move it
		TS_ASSERT_EQUALS(list.put(0, GUI::Birthday(name("Mom"), 12, 31)), 1);
		TS_ASSERT_EQUALS(list.getEntries().size(), 2u);
		// Nothing that isn't a name or a day, and the one it would change stays
		TS_ASSERT_EQUALS(list.put(0, GUI::Birthday(name("   "), 6, 30)), -1);
		TS_ASSERT_EQUALS(list.put(0, GUI::Birthday(name("Dad"), 6, 31)), -1);
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("X"), 2, 30)), -1);
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("X"), 0, 1)), -1);
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("X"), 13, 1)), -1);
		TS_ASSERT_EQUALS(list.put(-1, GUI::Birthday(name("X"), 1, 0)), -1);
		TS_ASSERT_EQUALS(list.getEntries().size(), 2u);
		list.remove(0);
		TS_ASSERT_EQUALS(list.getEntries().size(), 1u);
		TS_ASSERT(list.getEntries()[0].name == name("Mom"));
		list.remove(7);
		TS_ASSERT_EQUALS(list.getEntries().size(), 1u);
	}

	void test_json() {
		GUI::BirthdayList list;
		// Accents, another alphabet, an emoji and what JSON has to escape
		const char *const kNames[] = { "Jos\xc3\xa9", "\xd0\x90\xd0\xbd\xd0\xbd\xd0\xb0", "Bo \"B\" \\o/", "Zed \xf0\x9f\x8e\x88" };
		for (int i = 0; i < 4; ++i)
			list.put(-1, GUI::Birthday(name(kNames[i]), i + 1, 5));
		list.greeted = GUI::HolidayDate(2027, 1, 5);

		GUI::BirthdayList other;
		TS_ASSERT(other.parse(list.toJson()));
		TS_ASSERT_EQUALS(other.getEntries().size(), 4u);
		for (uint i = 0; i < other.getEntries().size(); ++i) {
			TS_ASSERT(other.getEntries()[i].name == name(kNames[i]));
			TS_ASSERT_EQUALS(other.getEntries()[i].month, (int)i + 1);
		}
		TS_ASSERT_EQUALS(other.greeted.dayNumber(), list.greeted.dayNumber());
	}

	void test_bad_json() {
		GUI::BirthdayList list;
		TS_ASSERT(!list.parse(""));
		TS_ASSERT(!list.parse("{\"birthdays\":[{"));
		TS_ASSERT(!list.parse("[]"));
		TS_ASSERT(list.parse("{\"birthdays\":[7,{},{\"name\":\"A\"},{\"name\":\"B\",\"month\":\"3\",\"day\":1},{\"name\":\"C\",\"month\":3,\"day\":1}]}"));
		TS_ASSERT_EQUALS(list.getEntries().size(), 1u);
		TS_ASSERT(!list.greeted.isValid());
	}

	void test_file() {
#if NULL_OSYSTEM_IS_AVAILABLE
		const Common::Path file("test/birthdays-test.json");
		remove("test/birthdays-test.json");
		GUI::BirthdayList list;
		TS_ASSERT(list.load(file));
		TS_ASSERT(list.getEntries().empty());
		list.put(-1, GUI::Birthday(name("Emma"), 3, 3));
		TS_ASSERT(list.save(file));
		GUI::BirthdayList restarted;
		TS_ASSERT(restarted.load(file));
		TS_ASSERT_EQUALS(restarted.getEntries().size(), 1u);
		remove("test/birthdays-test.json");
		TS_ASSERT(!list.save(Common::Path("test/no-such-folder/birthdays.json")));
#endif
	}
};
