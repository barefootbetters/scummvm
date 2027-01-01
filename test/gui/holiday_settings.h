#include <cxxtest/TestSuite.h>

#include "common/config-manager.h"
#include "common/file.h"
#include "gui/holiday_settings.h"
#include "../system/null_osystem.h"

class HolidaySettingsTestSuite : public CxxTest::TestSuite {
	static const char *goodFile() {
		return "{\"basic\":{\"thumbnail\":\"basic.png\"},\"preview\":\"christmas\",\"themes\":["
			"{\"id\":\"october\",\"from\":\"10-01\",\"to\":\"10-31\",\"secular\":{\"name\":\"Halloween\"},\"faith\":{\"name\":\"Harvest\"}},"
			"{\"id\":\"christmas\",\"from\":\"thanksgiving+1\",\"to\":\"12-31\",\"secular\":{\"name\":\"Christmas\",\"thumbnail\":\"s.png\"},\"faith\":{\"name\":\"No\\u00ebl\",\"thumbnail\":\"f.png\"}}]}";
	}

	static const char *settingsFile() { return "test/holiday-settings-test.ini"; }

	/** Read the settings back from the file, as a restart does. */
	static void restart() {
		TS_ASSERT(ConfMan.loadConfigFile(settingsFile(), Common::Path()));
	}

public:
	void setUp() {
#if NULL_OSYSTEM_IS_AVAILABLE
		Common::install_null_g_system();
		// A file of the test's own, so that a setter's save goes there
		Common::DumpFile file;
		TS_ASSERT(file.open(settingsFile()));
		file.writeString("[scummvm]\n");
		file.close();
		restart();
#endif
	}

	void tearDown() {
#if NULL_OSYSTEM_IS_AVAILABLE
		remove(settingsFile());
		Common::uninstall_null_g_system();
#endif
	}

	void test_themes() {
		GUI::HolidayThemes themes;
		Common::String error;
		TS_ASSERT(themes.parse(goodFile(), error));
		TS_ASSERT(error.empty());
		TS_ASSERT_EQUALS(themes.getThemes().size(), 2u);
		TS_ASSERT_EQUALS(themes.getThemes()[0].id, "october");
		TS_ASSERT(themes.getThemes()[0].secular.name == Common::U32String("Halloween"));
		TS_ASSERT(themes.getThemes()[0].faith.name == Common::U32String("Harvest"));
		TS_ASSERT_EQUALS(themes.getPreview(GUI::kHolidayStyleBasic), "basic.png");
		TS_ASSERT_EQUALS(themes.getPreview(GUI::kHolidayStyleSecular), "s.png");
		TS_ASSERT_EQUALS(themes.getPreview(GUI::kHolidayStyleFaith), "f.png");
	}

	void test_film() {
		GUI::HolidayThemes themes;
		Common::String error;
		TS_ASSERT(themes.parse("{\"themes\":[{\"id\":\"a\",\"from\":\"02-01\",\"to\":\"02-29\","
			"\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\","
			"\"film\":{\"images\":[\"1.png\",\"../2.png\",3,\"2.png\",\"3.png\"],\"shown\":2,\"secondsEach\":0}}}]}", error));
		const GUI::HolidayFilm &film = themes.getThemes()[0].faith.film;
		TS_ASSERT_EQUALS(film.images.size(), 3u);
		TS_ASSERT_EQUALS(film.images[1], "2.png");
		TS_ASSERT_EQUALS(film.secondsEach, 2);
		TS_ASSERT_EQUALS(themes.getThemes()[0].secular.film.images.size(), 0u);

		// The left strip starts with the first picture, the right one with the last
		float offset;
		TS_ASSERT_EQUALS(film.getPicture(false, 0, 0, 3, offset), 0);
		TS_ASSERT_EQUALS(offset, 0);
		TS_ASSERT_EQUALS(film.getPicture(false, 1, 0, 3, offset), 1);
		TS_ASSERT_EQUALS(film.getPicture(true, 0, 0, 3, offset), 2);
		TS_ASSERT_EQUALS(film.getPicture(true, 1, 0, 3, offset), 1);
		// Half of the first picture has gone
		TS_ASSERT_EQUALS(film.getPicture(false, 0, 1000, 3, offset), 0);
		TS_ASSERT_DELTA(offset, -0.5f, 0.001f);
		// The next one, and round again
		TS_ASSERT_EQUALS(film.getPicture(false, 0, 2000, 3, offset), 1);
		TS_ASSERT_EQUALS(film.getPicture(true, 0, 2000, 3, offset), 1);
		TS_ASSERT_EQUALS(film.getPicture(false, 2, 4000, 3, offset), 1);
		TS_ASSERT_EQUALS(film.getPicture(true, 0, 6000, 3, offset), 2);
	}

	void test_side_art_files() {
		GUI::HolidayThemes themes;
		Common::String error;
		TS_ASSERT(themes.parse("{\"themes\":[{\"id\":\"a\",\"from\":\"02-01\",\"to\":\"02-29\","
			"\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\","
			"\"sideArt\":{\"left\":\"1.png\",\"right\":\"../2.png\"}}}]}", error));
		TS_ASSERT_EQUALS(themes.getThemes()[0].faith.sideArtLeft, "1.png");
		TS_ASSERT_EQUALS(themes.getThemes()[0].faith.sideArtRight, "");
		TS_ASSERT_EQUALS(themes.getThemes()[0].secular.sideArtLeft, "");
	}

	void test_bad_themes() {
		static const char *const bad[] = {
			"", "nonsense", "[]", "{}", "{\"themes\":[]}", "{\"themes\":[3]}",
			"{\"themes\":[{\"id\":\"a\",\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\"}}]}",
			"{\"themes\":[{\"id\":\"a,b\",\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\"}}]}",
			"{\"themes\":[{\"id\":\"a\",\"from\":\"01-01\",\"to\":\"01-31\",\"secular\":{\"name\":\"A\"}}]}",
			"{\"themes\":[{\"id\":\"a\",\"from\":\"01-01\",\"to\":\"01-31\",\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\"}},"
				"{\"id\":\"a\",\"from\":\"01-01\",\"to\":\"01-31\",\"secular\":{\"name\":\"A\"},\"faith\":{\"name\":\"A\"}}]}"
		};
		for (uint i = 0; i < ARRAYSIZE(bad); ++i) {
			GUI::HolidayThemes themes;
			Common::String error;
			TS_ASSERT(themes.parse(goodFile(), error));
			TS_ASSERT(!themes.parse(bad[i], error));
			TS_ASSERT(!error.empty());
			TS_ASSERT(themes.empty());
			TS_ASSERT_EQUALS(themes.getPreview(GUI::kHolidayStyleFaith), "");
		}
	}

#if NULL_OSYSTEM_IS_AVAILABLE
	void test_style() {
		TS_ASSERT_EQUALS(GUI::HolidaySettings::getStyle(), GUI::kDefaultHolidayStyle);
		TS_ASSERT_EQUALS(GUI::kDefaultHolidayStyle, GUI::kHolidayStyleFaith);
		static const char *const values[] = { "basic", "secular", "faith" };
		for (int i = 0; i < 3; ++i) {
			GUI::HolidaySettings::setStyle((GUI::HolidayStyle)i);
			restart();
			TS_ASSERT_EQUALS(ConfMan.get("holiday_style"), values[i]);
			TS_ASSERT_EQUALS((int)GUI::HolidaySettings::getStyle(), i);
		}
		ConfMan.set("holiday_style", "unknown", Common::ConfigManager::kApplicationDomain);
		TS_ASSERT_EQUALS(GUI::HolidaySettings::getStyle(), GUI::kDefaultHolidayStyle);
	}

	void test_side_art() {
		// On until it's switched off
		TS_ASSERT(GUI::HolidaySettings::getSideArt());
		GUI::HolidaySettings::setSideArt(false);
		restart();
		TS_ASSERT(!GUI::HolidaySettings::getSideArt());
		GUI::HolidaySettings::setSideArt(true);
		restart();
		TS_ASSERT(GUI::HolidaySettings::getSideArt());
	}

	void test_birthdays() {
		TS_ASSERT(!GUI::HolidaySettings::getBirthdays());
		GUI::HolidaySettings::setBirthdays(true);
		restart();
		TS_ASSERT(GUI::HolidaySettings::getBirthdays());
		// Independent of the style
		GUI::HolidaySettings::setStyle(GUI::kHolidayStyleBasic);
		TS_ASSERT(GUI::HolidaySettings::getBirthdays());
		GUI::HolidaySettings::setBirthdays(false);
		TS_ASSERT(!GUI::HolidaySettings::getBirthdays());
	}

	void test_switches() {
		TS_ASSERT(GUI::HolidaySettings::isThemeOn("easter"));
		GUI::HolidaySettings::setThemeOn("easter", false);
		GUI::HolidaySettings::setThemeOn("october", false);
		GUI::HolidaySettings::setThemeOn("october", false);
		restart();
		TS_ASSERT_EQUALS(ConfMan.get("holiday_off"), "easter,october");
		TS_ASSERT(!GUI::HolidaySettings::isThemeOn("easter"));
		TS_ASSERT(GUI::HolidaySettings::isThemeOn("christmas"));
		GUI::HolidaySettings::setThemeOn("easter", true);
		TS_ASSERT(GUI::HolidaySettings::isThemeOn("easter"));
		TS_ASSERT(!GUI::HolidaySettings::isThemeOn("october"));
		GUI::HolidaySettings::setThemeOn("october", true);
		TS_ASSERT_EQUALS(ConfMan.get("holiday_off"), "");
	}
#endif
};
