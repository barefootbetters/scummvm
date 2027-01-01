#include <cxxtest/TestSuite.h>

#include "gui/holiday_settings.h"

class HolidayCalendarTestSuite : public CxxTest::TestSuite {
	typedef GUI::HolidayDate Date;

	static void check(const Date &date, int year, int month, int day) {
		TS_ASSERT_EQUALS(date.year, year);
		TS_ASSERT_EQUALS(date.month, month);
		TS_ASSERT_EQUALS(date.day, day);
	}

	static Common::String entry(const char *id, const char *from, const char *to, int priority) {
		return Common::String::format("{\"id\":\"%s\",\"from\":\"%s\",\"to\":\"%s\",\"priority\":%d,"
			"\"secular\":{\"name\":\"S\"},\"faith\":{\"name\":\"F\"}}", id, from, to, priority);
	}

	/** The whole year, as the app ships it. */
	static void loadYear(GUI::HolidayThemes &themes) {
		const Common::String json = "{\"themes\":[" +
			entry("winter", "01-01", "01-31", 1) + "," +
			entry("presidents", "02-01", "02-29", 1) + "," +
			entry("spring", "03-01", "04-30", 1) + "," +
			entry("easter", "easter-28", "easter+7", 10) + "," +
			entry("mothers_day", "05-01", "05-31", 1) + "," +
			entry("october", "10-01", "10-31", 1) + "," +
			entry("thanksgiving", "11-01", "thanksgiving", 1) + "," +
			entry("christmas", "thanksgiving+1", "12-31", 5) + "]}";
		Common::String error;
		TS_ASSERT(themes.parse(json, error));
		TS_ASSERT_EQUALS(error, "");
	}

	static Common::String find(const GUI::HolidayThemes &themes, int year, int month, int day) {
		const GUI::HolidayTheme *theme = themes.findTheme(Date(year, month, day));
		return theme ? theme->id : Common::String("none");
	}

public:
	void test_day_numbers() {
		TS_ASSERT_EQUALS(Date(1970, 1, 1).dayNumber(), 0);
		TS_ASSERT_EQUALS(Date(2000, 3, 1).dayNumber(), 11017);
		TS_ASSERT_EQUALS(Date(2028, 3, 1).dayNumber() - Date(2028, 2, 28).dayNumber(), 2);
		TS_ASSERT_EQUALS(Date(2027, 3, 1).dayNumber() - Date(2027, 2, 28).dayNumber(), 1);
		TS_ASSERT_EQUALS(Date(2028, 1, 1).dayNumber() - Date(2027, 12, 31).dayNumber(), 1);
	}

	void test_from_day_number() {
		check(Date::fromDayNumber(0), 1970, 1, 1);
		// Every day of a stretch with leap years, and with 2100, which isn't one
		for (int year = 2026; year <= 2101; year += year == 2030 ? 69 : 1) {
			for (int day = Date(year, 1, 1).dayNumber(); day < Date(year + 1, 1, 1).dayNumber(); ++day) {
				const Date date = Date::fromDayNumber(day);
				TS_ASSERT(date.isValid());
				TS_ASSERT_EQUALS(date.year, year);
				TS_ASSERT_EQUALS(date.dayNumber(), day);
			}
		}
	}

	void test_next_dates() {
		GUI::HolidayThemes themes;
		loadYear(themes);
		Date first, last;
		const GUI::HolidayTheme &easter = themes.getThemes()[3];
		easter.getNextDates(Date(2027, 1, 1), first, last);
		check(first, 2027, 2, 28);
		check(last, 2027, 4, 4);
		// Still this year's on its last day, and next year's the day after
		easter.getNextDates(Date(2027, 4, 4), first, last);
		check(last, 2027, 4, 4);
		easter.getNextDates(Date(2027, 4, 5), first, last);
		check(first, 2028, 3, 19);
		check(last, 2028, 4, 23);
		themes.getThemes()[1].getNextDates(Date(2027, 12, 31), first, last);
		check(last, 2028, 2, 29);
	}

	void test_parse_date() {
		check(Date::parse("2026-12-25"), 2026, 12, 25);
		TS_ASSERT(Date::parse("2028-02-29").isValid());
		TS_ASSERT(!Date::parse("2027-02-29").isValid());
		TS_ASSERT(!Date::parse("2027-13-01").isValid());
		TS_ASSERT(!Date::parse("2027-1-1").isValid());
		TS_ASSERT(!Date::parse("").isValid());
	}

	void test_easter() {
		check(GUI::easterSunday(2027), 2027, 3, 28);
		check(GUI::easterSunday(2028), 2028, 4, 16);
		check(GUI::easterSunday(2030), 2030, 4, 21);
		// The earliest and the latest there can be
		check(GUI::easterSunday(1818), 1818, 3, 22);
		check(GUI::easterSunday(2038), 2038, 4, 25);
	}

	void test_thanksgiving() {
		check(GUI::thanksgivingDay(2026), 2026, 11, 26);
		check(GUI::thanksgivingDay(2027), 2027, 11, 25);
		// November starts on a Thursday, and on a Friday
		check(GUI::thanksgivingDay(2029), 2029, 11, 22);
		check(GUI::thanksgivingDay(2030), 2030, 11, 28);
	}

	void test_anchors() {
		GUI::HolidayAnchor anchor;
		TS_ASSERT(anchor.parse("easter-28"));
		TS_ASSERT_EQUALS(anchor.dayNumber(2027), Date(2027, 2, 28).dayNumber());
		TS_ASSERT(anchor.parse("thanksgiving"));
		TS_ASSERT_EQUALS(anchor.dayNumber(2027), Date(2027, 11, 25).dayNumber());
		static const char *const bad[] = { "", "13-01", "02-30", "2-3", "easter28", "easter+", "easter+100", "easter+x", "christmas" };
		for (uint i = 0; i < ARRAYSIZE(bad); ++i)
			TS_ASSERT(!anchor.parse(bad[i]));
	}

	void test_year() {
		GUI::HolidayThemes themes;
		loadYear(themes);
		TS_ASSERT_EQUALS(find(themes, 2027, 11, 25), "thanksgiving");
		TS_ASSERT_EQUALS(find(themes, 2027, 11, 26), "christmas");
		TS_ASSERT_EQUALS(find(themes, 2026, 12, 31), "christmas");
		TS_ASSERT_EQUALS(find(themes, 2027, 1, 1), "winter");
		TS_ASSERT_EQUALS(find(themes, 2028, 2, 29), "presidents");
		TS_ASSERT_EQUALS(find(themes, 2027, 6, 1), "none");

		TS_ASSERT_EQUALS(find(themes, 2029, 2, 28), "presidents");
		TS_ASSERT_EQUALS(find(themes, 2028, 3, 1), "spring");

		// Easter wins over spring, and over February and May
		TS_ASSERT_EQUALS(find(themes, 2027, 2, 27), "presidents");
		TS_ASSERT_EQUALS(find(themes, 2027, 2, 28), "easter");
		TS_ASSERT_EQUALS(find(themes, 2027, 4, 4), "easter");
		TS_ASSERT_EQUALS(find(themes, 2027, 4, 5), "spring");
		TS_ASSERT_EQUALS(find(themes, 2038, 5, 2), "easter");
		TS_ASSERT_EQUALS(find(themes, 2038, 5, 3), "mothers_day");
	}

	void test_look() {
		GUI::HolidayThemes themes;
		Common::String error;
		TS_ASSERT(themes.parse("{\"panelOpacity\":0.1,\"basic\":{\"colors\":{\"text\":\"#FAFAFA\"},\"jingle\":\"b.wav\"},\"themes\":[{\"id\":\"a\",\"from\":\"01-01\",\"to\":\"12-31\","
			"\"secular\":{\"name\":\"S\"},\"faith\":{\"name\":\"F\",\"background\":\"../secret.png\",\"jingle\":\"f.ogg\","
			"\"colors\":{\"text\":\"#0102ff\",\"panel\":\"red\",\"accent\":7},"
			"\"effects\":[{\"image\":\"snow.png\",\"count\":5000,\"fadeSeconds\":0.1},{\"count\":3},4]}}]}", error));
		const GUI::HolidayVariant &faith = themes.getThemes()[0].faith;
		TS_ASSERT_EQUALS(faith.background, "");
		TS_ASSERT_EQUALS(faith.jingle, "f.ogg");
		TS_ASSERT_EQUALS(faith.colors.size(), 1u);
		TS_ASSERT(faith.colors["text"] == GUI::HolidayColor(1, 2, 255));
		TS_ASSERT_EQUALS(faith.effects.size(), 1u);
		TS_ASSERT_EQUALS(faith.effects[0].count, 80);
		// Never fast enough to flash
		TS_ASSERT(faith.effects[0].fadeSeconds >= 1.5f);
		TS_ASSERT_EQUALS(themes.getPanelOpacity(), 0.5f);
		TS_ASSERT_EQUALS(themes.getBasic().jingle, "b.wav");
		TS_ASSERT(themes.getThemes()[0].secular.background.empty());
	}

	void test_contrast() {
		const GUI::HolidayColor black(0, 0, 0), white(255, 255, 255), tan(215, 196, 129), red(150, 30, 30);
		TS_ASSERT_DELTA(GUI::contrastOf(black, white), 21, 0.01);
		TS_ASSERT_DELTA(GUI::contrastOf(tan, tan), 1, 0.01);

		Common::Array<GUI::HolidayColor> surfaces;
		surfaces.push_back(red);
		TS_ASSERT(GUI::readableOn(red, surfaces) == white);
		TS_ASSERT(GUI::readableOn(white, surfaces) == white);
		surfaces[0] = tan;
		TS_ASSERT(GUI::readableOn(white, surfaces) == black);

		// Black titles on the tan panel read over any picture
		const float opacity = GUI::solidEnough(tan, black, black, white, 0.5f);
		TS_ASSERT(opacity >= 0.5f && opacity < 0.7f);
		TS_ASSERT(GUI::contrastOf(black, GUI::blendColors(black, tan, opacity)) >= 4.5f);
		TS_ASSERT_EQUALS(GUI::solidEnough(tan, black, black, white, 0.8f), 0.8f);
		// Text that can't be read even on the color itself
		TS_ASSERT_EQUALS(GUI::solidEnough(tan, tan, black, white, 0.5f), 1.0f);
	}

	void test_sprites() {
		GUI::HolidayThemes themes;
		Common::String error;
		TS_ASSERT(themes.parse("{\"themes\":[{\"id\":\"a\",\"from\":\"01-01\",\"to\":\"12-31\",\"secular\":{\"name\":\"S\"},"
			"\"faith\":{\"name\":\"F\",\"effects\":[{\"image\":\"a.png\",\"count\":40,\"minSize\":0.01,\"maxSize\":0.03,\"speedY\":0.05,"
			"\"minOpacity\":0.2,\"maxOpacity\":0.9,\"fadeSeconds\":4}]}}]}", error));
		const GUI::HolidayEffect &effect = themes.getThemes()[0].faith.effects[0];
		for (int i = 0; i < effect.count; ++i) {
			// A whole day, as a TV can stay on
			for (uint32 time = 0; time < 86400000; time += 7654321) {
				const GUI::HolidayEffect::Sprite now = effect.getSprite(i, time), next = effect.getSprite(i, time + 33);
				TS_ASSERT(now.x >= 0 && now.x <= 1);
				TS_ASSERT(now.y >= -0.016f && now.y <= 1.016f);
				TS_ASSERT(now.size >= 0.01f && now.size <= 0.0301f);
				TS_ASSERT(now.opacity >= 0.19f && now.opacity <= 0.91f);
				TS_ASSERT(ABS(now.opacity - next.opacity) < 0.05f);
			}
		}
	}
};
