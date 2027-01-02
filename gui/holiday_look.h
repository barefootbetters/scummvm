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

#ifndef GUI_HOLIDAY_LOOK_H
#define GUI_HOLIDAY_LOOK_H

#include "audio/mixer.h"
#include "common/array.h"
#include "common/ptr.h"

#include "graphics/surface.h"

#include "gui/ThemeEngine.h"
#include "gui/birthdays.h"
#include "gui/holiday_settings.h"

namespace Common {
class SeekableReadStream;
}

namespace Graphics {
class BackdropHost;
}

namespace GUI {

class MenuMusicStream;

/** Open one of the app's holiday files, named from its holiday folder. Null if it isn't there. */
Common::SeekableReadStream *openHolidayFile(const Common::String &name);
bool loadHolidayThemes(HolidayThemes &themes);

/**
 * Gives the GUI the look and sound of the day's holiday theme. What a theme
 * leaves out, or whose file can't be read, stays as the app's usual look.
 * Without a themes.json it does nothing.
 */
class HolidayLook : public ThemeDecorator {
public:
	HolidayLook();
	~HolidayLook() override;

	/** The GUI comes on screen, and goes. */
	void enter();
	void leave();
	/** Once per pass of the GUI's loop: the effects, the music, and a new day. */
	void tick();
	/** Pick the theme again, as the day or the settings may have changed. */
	void refresh();
	/**
	 * Show a theme whatever the day and the settings, until stopPreview().
	 * Nothing is saved.
	 */
	void preview(const Common::String &id, HolidayStyle style);
	void stopPreview();
	HolidayDate getDate() const;
	/** Give a newly loaded skin the theme's colors. */
	void dressTheme();

	// Beside a game

	/**
	 * A game starts: put the day's pictures beside it. They stay until it
	 * ends, whatever day that is.
	 */
	void startGame();
	void endGame();
	/** Often while a game runs: a game may have brought a new graphics backend. */
	static void pollGame();

	// Birthdays

	BirthdayList &birthdays() { return _birthdays; }
	/** Whose birthday is celebrated today: nobody's with birthdays switched off. */
	Common::Array<Common::U32String> birthdayNames() const;
	/**
	 * Whether to greet them now: once a day, when the player has just come to
	 * the home screen. Saying yes counts as the day's greeting.
	 */
	bool takeBirthdayGreeting();
	/** The birthday jingle, unless this day has had it since the app started. */
	void playBirthdayJingle();
	/** The player pressed something. */
	void noteInput();

	// For screens that draw themselves

	typedef Common::SharedPtr<Graphics::Surface> Picture;
	/** One of the theme's pictures, or the Basic look's if it can't be read, or null. */
	Picture loadPicture(const Common::String &name, const Common::String &basicName = Common::String()) const;
	/** The day's color for a part of the launcher, such as "panel". */
	HolidayColor getColor(const char *role) const;
	const BirthdayLook &getBirthdayLook() const { return _themes.getBirthday(); }
	/** What is shown: a theme's id and style, or "" for Basic. */
	const Common::String &getKey() const { return _key; }

	/** How much of each side of a library this tall the film strips need, or 0. */
	int filmMargin(int libraryHeight) const;

	void drawMain(Graphics::ManagedSurface &surface, const Common::Rect &area, bool library) override;
	void drawPanel(Graphics::ManagedSurface &surface, const Common::Rect &panel) override;
	void drawTileFrame(Graphics::ManagedSurface &surface, const Common::Rect &card, int thickness, const Common::Rect &clip) override;
	bool showsBehindOverlay() const override;

private:
	const HolidayVariant *pickVariant(Common::String &key) const;
	void sendBackdrop();
	void clearBackdrop();
	void sendSideArt();
	void moveSprites(uint32 now);
	void playJingle();
	void updateMusic();
	/** How much of the background color text needs over a part of the picture. */
	float washFor(const Common::Rect &area, int width, int height, bool sprites, bool logo = false) const;
	HolidayColor textColor(TextColor id) const;

	HolidayThemes _themes;
	bool _offered;
	bool _entered;

	Common::String _key;
	HolidayVariant _look;
	Common::String _previewId; ///< The theme being previewed, or ""
	HolidayStyle _previewStyle;

	Picture _background, _frame, _corner;
	Common::Array<Picture> _effectPictures;
	Common::Array<Picture> _filmPictures;
	/** The background at 1/20 of its size, to see how light its parts are. */
	Picture _sample;
	/** The background at the overlay's size, for a screen that can't show it behind. */
	Picture _scaled;
	Picture _frameScaled;

	Graphics::BackdropHost *_host; ///< The one that has our backdrop
	bool _libraryShown;
	float _bandTop, _bandBottom;   ///< The header's end and the footer's start, in screen heights
	float _filmLeft, _filmRight, _filmSize; ///< The strips' centres, and their width in screen heights, or 0
	uint32 _lastCheck, _lastSprites, _spritesStart, _lastMusic;

	Picture _sideArt[2];
	static HolidayLook *_besideGame; ///< This, while it has pictures beside a game
	Graphics::BackdropHost *_sideArtHost;

	BirthdayList _birthdays;
	bool _arrived;        ///< The player has just opened the app, or come back to it
	bool _newDay;         ///< The day changed while the app was open
	int _day;             ///< The day last looked at
	uint32 _lastTick;
	int _birthdayJingleDay;

	bool _jinglePlayed;
	Audio::SoundHandle _jingleHandle, _musicHandle;
	MenuMusicStream *_music;
	Common::String _musicName;
};

} // End of namespace GUI

#endif
