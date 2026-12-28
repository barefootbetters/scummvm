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
#ifndef DETECTIVEBARBIE_SCREENS_SCREEN_H
#define DETECTIVEBARBIE_SCREENS_SCREEN_H

#include "detectivebarbie/detectivebarbie.h"

namespace DetectiveBarbie {

/** A picture that fills the screen, with things to click on. */
class FlatScreen {
public:
	FlatScreen(DetectiveBarbieEngine *vm, const char *background, const char *sprites);
	virtual ~FlatScreen();

protected:
	/** Draws what's on the background, below the pointer. */
	virtual void draw() {}
	virtual void drawOver() {}

	void setBackground(const char *name);
	void show();                       ///< Wipes to this screen
	void hide();
	/** Draws, and handles input. False once this screen has to close. */
	bool frame();
	/** Goes on for some time. False if the screen has to close, or for a click if that ends it. */
	bool wait(uint32 ms, bool clickEnds = false);
	/** Waits until nobody is talking, and stops them for a click. True unless there was one. */
	bool waitForSpeech();
	bool takeClick(Common::Point &at);
	void drawSprite(int table, int x, int y, int scale = 256);
	void drawActor(Actor &a);
	bool closing() const;

	DetectiveBarbieEngine *_vm;
	SpriteFile _sprites;
	GameState &_state;
	Sound &_sound;
	bool _pointer = true;

private:
	void compose();

	Bytes _pixels;
};

/** Where the player picks a name. */
class SignIn : public FlatScreen {
public:
	enum Result {
		kClosed,
		kAccepted,
		kLoadGame
	};

	SignIn(DetectiveBarbieEngine *vm);
	/** Puts the name in the engine's _playerName. */
	Result run();

protected:
	void draw() override;

private:
	enum { kRows = 10 };
	int top() const;
	Common::String picked() const;
	void type(uint16 key);
	void move(int by);

	Common::String _typed;
	int _row = 0, _scroll = 0;
	bool _done = false;
};

/** The detective's badge, with the player's name. */
class Badge : public FlatScreen {
public:
	Badge(DetectiveBarbieEngine *vm);
	void run();

protected:
	void draw() override;

private:
	Common::String _number;
	int _pressed = -1;
};

/** Clues, suspects, tools and saved games. */
class Computer : public FlatScreen {
public:
	enum Result {
		kClosed,
		kLoaded,
		kNewGame,
		kUseTool,
		kQuit
	};

	Computer(DetectiveBarbieEngine *vm, bool fromSignIn);
	Result run();

protected:
	void draw() override;
	void drawOver() override;

private:
	enum Mode {
		kNothing, kClues, kSuspects, kTools, kSave, kLoad
	};
	enum Question {
		kNoQuestion, kAskQuit, kAskNewGame
	};
	enum { kSlots = 5, kNoSlot = 99 };
	struct Slot {
		bool used = false;
		Common::String name, date;
	};

	void readSlots();
	void say(int line);
	void click(const Common::Point &at);
	void clickSlot(const Common::Point &at);
	void clickSignInLoad(const Common::Point &at);
	void answer(bool yes);
	void press(int zone, int ms);
	void close(Result result);
	void ask(Question question);
	void openSave();
	void loadSlot(int slot);
	void play();
	void playSuspect();
	void playTool();
	void playHotClue();
	void credits();
	void drawStatic();

	const bool _fromSignIn;
	Mode _mode = kNothing;
	Mode _before = kNothing;           ///< Where saving and loading go back to. The game clears the view
	Slot _slots[kSlots];
	int _slot = kNoSlot;
	Actor _slotBar, _wave;
	uint32 _slotStep = 0;
	int _pressed = -1;                 ///< An index in the table of zones
	Question _question = kNoQuestion;
	int _answer = -1;
	bool _saved = false;
	bool _items = true;
	bool _playingWave = false;
	bool _friendShown = false;
	int _static = 0;                   ///< Percent
	uint32 _blink = 0, _friendTalk = 0;
	LipSync _friendLips;
	bool _finished = false;
	Result _result = kClosed;
};

} // End of namespace DetectiveBarbie

#endif
