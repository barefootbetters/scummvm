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

#ifndef GUI_HOLIDAY_SETTINGS_H
#define GUI_HOLIDAY_SETTINGS_H

#include "common/array.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/str.h"
#include "common/str-array.h"
#include "common/ustr.h"

#include "gui/holiday_calendar.h"

namespace GUI {

/** Which set of holiday themes the launcher wears. */
enum HolidayStyle {
	kHolidayStyleBasic,
	kHolidayStyleSecular,
	kHolidayStyleFaith
};

/** The style until the player picks one. */
const HolidayStyle kDefaultHolidayStyle = kHolidayStyleFaith;

struct HolidayColor {
	byte r, g, b;

	HolidayColor() : r(0), g(0), b(0) {}
	HolidayColor(byte red, byte green, byte blue) : r(red), g(green), b(blue) {}
	bool operator==(const HolidayColor &other) const { return r == other.r && g == other.g && b == other.b; }
};

/** How well one color reads on another, from 1 to 21, as WCAG counts it. Body text needs 4.5. */
float contrastOf(const HolidayColor &a, const HolidayColor &b);
HolidayColor blendColors(const HolidayColor &under, const HolidayColor &over, float opacity);
/** The text color, or black or white if it can't be read on all of these. */
HolidayColor readableOn(const HolidayColor &text, const Common::Array<HolidayColor> &surfaces);
/**
 * How solid a color has to be so that text on it reads over anything between
 * two colors. At least @p opacity.
 */
float solidEnough(const HolidayColor &color, const HolidayColor &text, const HolidayColor &darkest, const HolidayColor &brightest, float opacity, float contrast = 4.5f);

/** Colors by the part of the launcher they're for, such as "panel". */
typedef Common::HashMap<Common::String, HolidayColor> HolidayColors;

/**
 * A picture that drifts behind the library, in many copies, such as snow.
 * Places and sizes are in parts of the screen's height and width.
 */
struct HolidayEffect {
	Common::String image;
	int count;
	float left, top, right, bottom; ///< Where the copies are, from 0 to 1
	float minSize, maxSize;         ///< The width of a copy, in screen heights
	float speedX, speedY;           ///< In screen widths and heights a second
	float sway, swaySeconds;        ///< How far a copy sways, in screen widths, and how long that takes
	float minOpacity, maxOpacity;
	float fadeSeconds;              ///< From faint to clear and back, or 0 for a steady picture

	/** One copy at a moment. */
	struct Sprite {
		float x, y;  ///< Its centre
		float size;
		float opacity;
	};
	Sprite getSprite(int index, uint32 milliseconds) const;
};

/**
 * Pictures that pass beside the library like two strips of film. The left one
 * climbs and starts with the first picture at its top. The right one comes
 * down and starts with the last picture at its bottom. Both go round.
 */
struct HolidayFilm {
	Common::StringArray images;
	int shown;         ///< How many pictures fit beside the library
	float secondsEach; ///< How long a picture takes to make room for the next

	HolidayFilm() : shown(5), secondsEach(4) {}

	/**
	 * What is at a place on a strip, of count pictures. Places count from
	 * where the strip starts: the left one's top and the right one's bottom.
	 * @param offset  set to where the picture's start is, in pictures: 0 is
	 *                the strip's start, and it's -1 when it has just left
	 */
	int getPicture(bool rightStrip, int place, uint32 milliseconds, int count, float &offset) const;
};

/** One holiday theme in one style. Files are in the holiday folder; "" is none. */
struct HolidayVariant {
	Common::U32String name;
	Common::String thumbnail;
	HolidayColors colors;
	Common::String background;
	Common::String frame;
	Common::String corner;
	Common::String jingle;
	Common::String music;
	Common::Array<HolidayEffect> effects;
	HolidayFilm film;
	Common::String sideArtLeft, sideArtRight; ///< Beside a game that leaves room
};

/**
 * What a birthday adds to any theme. The balloon and the banner are in grays,
 * which the day's theme colors.
 */
struct BirthdayLook {
	Common::String balloon; ///< Also the badge on the home screen
	Common::String banner;  ///< Its left and right quarters are its ends; the middle stretches
	Common::String cake;
	Common::String jingle;
};

struct HolidayTheme {
	Common::String id;
	HolidayAnchor from, to;
	int priority;
	HolidayVariant secular;
	HolidayVariant faith;

	/** Its dates this year, or next year's once they're over. */
	void getNextDates(const HolidayDate &today, HolidayDate &first, HolidayDate &last) const;
};

/** The themes a packaged app ships, from its holiday/themes.json. */
class HolidayThemes {
public:
	/** @return false, with a reason, and no themes if the file is bad. */
	bool parse(const Common::String &json, Common::String &error);

	bool empty() const { return _themes.empty(); }
	const Common::Array<HolidayTheme> &getThemes() const { return _themes; }

	/** The theme whose dates have a day in them, or null. The highest priority wins. */
	const HolidayTheme *findTheme(const HolidayDate &date) const;

	/** The app's usual look: what its skin's colors are, and its jingle. */
	const HolidayVariant &getBasic() const { return _basic; }
	const BirthdayLook &getBirthday() const { return _birthday; }
	/** How solid the library's panel is over a theme's background, from 0 to 1 */
	float getPanelOpacity() const { return _panelOpacity; }

	/** The picture that stands for a style, or "" */
	Common::String getPreview(HolidayStyle style) const;

private:
	Common::Array<HolidayTheme> _themes;
	HolidayVariant _basic;
	BirthdayLook _birthday;
	float _panelOpacity = 1.0f;
	/** The theme whose pictures stand for the other styles */
	Common::String _previewTheme;
};

/** The player's choices, in the application's settings. Setters save at once. */
namespace HolidaySettings {

HolidayStyle getStyle();
void setStyle(HolidayStyle style);

/** Whether the theme also shows in the empty space beside a game. */
bool getSideArt();
void setSideArt(bool on);

bool getBirthdays();
void setBirthdays(bool on);

/** Whether a holiday is switched on, which each is until switched off. */
bool isThemeOn(const Common::String &id);
void setThemeOn(const Common::String &id, bool on);

} // End of namespace HolidaySettings

} // End of namespace GUI

#endif
