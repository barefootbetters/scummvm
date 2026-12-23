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

#ifndef MOHAWK_CSTIME_SIGNIN_H
#define MOHAWK_CSTIME_SIGNIN_H

#include "common/array.h"
#include "common/keyboard.h"
#include "common/rect.h"
#include "common/str.h"

namespace Common {
class ReadStream;
class WriteStream;
}

namespace Mohawk {

class Archive;
class Feature;
class MohawkEngine_CSTime;

enum {
	kCSTimePlayerNameSize = 24,
	kCSTimePlayerOptions = 6,
	kCSTimeCaseCount = 20
};

// A case's state in a player's record.
enum {
	kCSTimeCaseUnsolved = -1,
	kCSTimeCaseLeftOut = -2, // Not part of the player's custom game
	kCSTimeCaseSolved = 2
};

// The ranks below zero. Zero to six are Time Pilot to Time Sleuth.
enum {
	kCSTimeRankTemplate = -1,
	kCSTimeRankFinished = -2,
	kCSTimeRankCustom = -3
};

/**
 * A player's record: one 86-byte entry of the original's Users file, in the
 * Windows TIME32.EXE's layout (little-endian).
 */
struct CSTimePlayer {
	CSTimePlayer();
	explicit CSTimePlayer(const Common::String &name);

	Common::String getName() const;

	void read(Common::ReadStream *stream);
	void write(Common::WriteStream *stream) const;

	bool isSolved(uint16 caseId) const;
	bool hasSolvedAny() const;
	bool isFinished() const;
	void markSolved(uint16 caseId);

	char name[kCSTimePlayerNameSize];
	// The options menu's settings, kept as the original keeps them.
	int16 options[kCSTimePlayerOptions];
	// Indexed by case; entry 0 isn't a case.
	int16 caseState[kCSTimeCaseCount + 1];
	int16 nextCase;
	int16 rank;
	// The case of the player's saved game, and that game's number.
	int16 savedCase;
	int16 savedGame;
};

/**
 * All the players, sorted by name, as the original's Users file holds them.
 * ScummVM keeps that file in the save path.
 */
class CSTimeRoster {
public:
	CSTimeRoster(MohawkEngine_CSTime *vm, const Common::String &fileName);

	uint size() const { return _players.size(); }
	bool isFull() const { return _players.size() >= kMaxPlayers; }
	const CSTimePlayer &getPlayer(uint index) const { return _players[index]; }

	int findPlayer(const Common::String &name) const;
	uint findClosest(const Common::String &prefix) const;

	int addPlayer(const CSTimePlayer &player);
	void removePlayer(const Common::String &name);
	void updatePlayer(const CSTimePlayer &player);

private:
	static const uint kMaxPlayers = 100;
	static const uint kRecordSize = 86;

	MohawkEngine_CSTime *_vm;
	Common::String _fileName;
	Common::Array<CSTimePlayer> _players;

	void load();
	void save();
};

/**
 * The sign-in screen, where a player is picked or added before the game
 * starts. This is app state 8 in the Windows TIME32.EXE (0x442633), with its
 * mouse (0x443994, 0x4443b6) and key (0x44355b, 0x447684) handlers.
 */
class CSTimeSignIn {
public:
	CSTimeSignIn(MohawkEngine_CSTime *vm);
	~CSTimeSignIn();

	void enter();
	void idle();
	void mouseDown(const Common::Point &pos);
	void mouseUp(const Common::Point &pos);
	void keyDown(const Common::KeyState &kbd);

	// PLAY GAME was pressed: the record is the player's.
	bool isDone() const { return _step == kStepDone; }

	// For the debugger console: sign in as this player, adding them if need
	// be, and play, once the screen is up.
	void signInAs(const Common::String &name) { _signInName = name; }

	void drawText();

private:
	enum Step {
		kStepOpen,
		kStepTitle,
		kStepTitleWait,
		kStepInstall,
		kStepShow,
		kStepIdle,
		kStepLeave,
		kStepDone
	};

	enum {
		kButtonEnter,
		kButtonCaseLog,
		kButtonIntro,
		kButtonOptions,
		kButtonDelete,
		kButtonUp,
		kButtonDown,
		kButtonPlay,
		kButtonCount
	};

	enum ButtonState {
		kButtonHidden,
		kButtonShown,
		kButtonPressed
	};

	struct Button {
		Common::Rect rect;
		uint16 featureIds[3];
		ButtonState state;
		Feature *feature;
	};

	MohawkEngine_CSTime *_vm;
	Archive *_archive;
	Step _step;
	bool _titleShown;

	Button _buttons[kButtonCount];
	Feature *_background;
	Feature *_title;
	Feature *_text;

	Common::String _message;
	Common::String _name;
	bool _caret;
	uint32 _caretTime;
	// The first player in the list, and the one picked, or -1.
	uint _top;
	int _selected;
	bool _deleting;
	Common::String _signInName;

	void runStep();
	void install();
	void uninstall();
	void setPalette(uint16 id);

	void setButton(uint button, ButtonState state);
	bool hitButton(uint button, const Common::Point &pos) const;
	void hidePlayerButtons();
	void showPlayerButtons();
	void playSound(uint16 id);
	void clickSound(uint16 id);

	void scrollTo(int index, bool fromStart);
	void scroll(bool down);
	void select(int index);
	void pick(int index);
	void addPlayer();
	void deletePlayer();
	void typeChar(char c);
	void eraseChar();
	void play();
	void signIn(const Common::String &name);
	void notImplemented(const char *what);
	void setKeyboard(bool on);

	Common::Rect getRowRect(uint row) const;
};

} // End of namespace Mohawk

#endif
