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
#ifndef DETECTIVEBARBIE_STATE_H
#define DETECTIVEBARBIE_STATE_H

#include "common/array.h"
#include "common/random.h"
#include "common/serializer.h"
#include "common/str.h"

namespace DetectiveBarbie {

/** What the player can carry. The numbers are the game's own. */
enum Tool {
	kToolKey = 0,
	kToolGear = 1,
	kToolCrystal = 2,
	kToolFlower = 3,
	kToolLighthouseKey = 4,
	kToolDeskKey = 5,
	kToolSpoke = 6,
	kToolPicture1 = 7,       ///< Torn pictures of where to go next
	kToolPicture2 = 8,
	kToolPicture3 = 9,
	kToolGuideBook = 10,
	kToolPicture4 = 11
};

enum Suspect {
	kLeBeau = 0,
	kZach = 1,
	kProfessor = 2,
	kMolly = 3,
	kHarry = 4
};

/** The library's scenes. Each number is while it plays, and one more is after it. */
enum Scene {
	kSceneCase = 1,
	kScenePortrait = 3,
	kSceneThief = 5
};

/** The postcards that aren't for a place. */
enum Postcard {
	kPostcardPortrait = 4,
	kPostcardRainbow = 7
};

/** What the player has done, and how this game was shuffled. A saved game holds this. */
class GameState {
public:
	enum {
		kSpots = 50,
		kClues = 50,
		kStoryPlaces = 8,
		kHints = 21,
		kSuspects = 5,
		kTune = 6,
		kLastStep = 8,
		kPostcards = 16
	};

	/** Shuffles a new game. */
	void reset(Common::RandomSource &random);
	/** What's behind the study's curtain: the first tools, and on to step 1. */
	void startCase();
	/** Moves the story on, and hides the clues for a new step. Call it between places. */
	void advance(Common::RandomSource &random, int place);
	/** When a chase has been won. The room is the chase's. Only the one the story is about counts. */
	/** Whether the room is where someone runs away just now. */
	bool isChaseOn(int room) const;
	void endChase(Common::RandomSource &random, int room, bool won);
	/** When she looks out from high up. The recording of where to go next, or nothing if she doesn't see it. */
	Common::String lookOut(Common::RandomSource &random, int room);
	void sync(Common::Serializer &s);

	/** Puts another clue at a spot where she hasn't found one. */
	void moveClue(Common::RandomSource &random, int spot);
	bool isToolUsed(int tool) const;
	void addClue(int clue);
	void addSuspect(int recording);
	void addTool(int tool);
	bool hasTool(int tool) const;
	/** For tests: adds a clue, suspect or tool. False if there isn't such a thing. */
	bool give(const Common::String &what, int number);
	void setToolUsed(int tool);

	/** The place that a clue, or a clue at an index in the list, points to. */
	static int cluePlace(int clue);
	/** Whether a found clue points to where the story is now. A later, colder clue cools it. */
	bool isHot(uint index) const;
	int storyPlace() const { return places[step]; }

	int clueAt[kSpots];           ///< The clue hidden at each spot, or a tool at some, or -1
	bool clueFound[kSpots];

	Common::Array<byte> clues;    ///< Found, in order
	Common::Array<byte> suspects; ///< Recorded conversations
	Common::Array<byte> tools;
	Common::Array<byte> toolUsed; ///< One for each tool
	bool news;                    ///< The Crime Computer has something the player hasn't seen
	uint selectedClue, selectedSuspect, selectedTool;

	int step;                     ///< 0 to 8
	int lastLookout = 0;          ///< The room she last looked out in. It isn't saved.
	int places[kStoryPlaces + 1]; ///< Where each step sends the player
	int culprit;                  ///< 0 to 2
	bool hasPostcard(int card) const { return postcards & (1 << card); }
	void addPostcard(int card) { postcards |= 1 << card; }

	bool hints[kHints];
	bool pictureHeard[4];         ///< Which of the torn pictures Barbie has talked about

	byte pictureTiles[25];        ///< The front desk's sliding picture. 2 is the gap, and 3 too until she has its tile
	int pictureNumber;            ///< Which of the ten patterns opens the front desk's drawer
	byte globeCode[5];            ///< The way each turn of the lighthouse's globe goes. 0 is north, then clockwise
	bool gazeboOpen;
	bool liftUpstairs;
	int talks[kSuspects];         ///< How many conversations each suspect has had
	int lastSuspect;              ///< Nobody has two conversations in a row

	bool newGame;                 ///< Becky and Ken haven't sent her off yet
	int scene;                    ///< Of the library's three. Odd while one plays
	byte portraitPieces[4];            ///< The first is 2 once the portrait is whole
	bool secretDoor;              ///< In the library
	bool beckyTalked;
	byte pianoTune[kTune];
	bool pianoSolved;             ///< What it opened is still there
	int balloon;                  ///< 0 hangs, 1 on its way down, 2 ready
	byte hedges;                  ///< In the maze. Bit n is on when hedge n is closed
	bool balloonFlown;            ///< The first flight always shows something
	uint16 postcards;             ///< Bit n is on when she has card n
	bool wonChase;                ///< Its prize is waiting
	enum { kHardestChase = 3, kPracticeChase = 2 };
	int chaseLevel;               ///< One less each time she loses, down to 0
	int gameRoomStage;            ///< How far the game room's story is. 3 is done

	/** The front desk's puzzle. The gap can be anywhere. */
	bool isPictureSolved() const;
	bool slideTile(int column, int row);
	/** Whether the four pieces are all in the library, and which place the whole portrait then has signs of. */
	void checkPortrait();
	int portraitPicture() const;
	/** The tool for a place in the story, the first one there. */
	static int firstTool(int place);

private:
	int pickPlace(Common::RandomSource &random, int first, int count, int before) const;
	int pickClue(Common::RandomSource &random, int place);
	void hideClue(Common::RandomSource &random);
	void clearOldClues();
	void setHints(int chase, int from);
	void shufflePicture(Common::RandomSource &random);
	int findGap() const;
	void closeHedges(Common::RandomSource &random);

	int _hiddenFor;               ///< The step that clues were last hidden for
	int _uses[kClues];            ///< How often each clue was picked, so the next one differs
};

} // End of namespace DetectiveBarbie

#endif
